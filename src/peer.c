#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200112L
#endif
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
typedef SOCKET Handle;
typedef int AddressLen;
#define BAD_SOCKET INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Handle;
typedef socklen_t AddressLen;
#define BAD_SOCKET  (-1)
#define closesocket close
#endif
#include "peer.h"
#include "cartridge.h"
#include "version.h"
#include "monocypher/monocypher.h"
#include <SDL3/SDL.h>
#include <zlib.h>

/* Two peers run the same simulation. Each sends a sliding window of inputs
 * for recovery from packet loss. Neither can advance past a missing input.
 * The lead covers roughly 66 ms at the native frame rate. */
enum { PORT = 29296, DELAY = 4, HISTORY = 16, SLOTS = 32, HEADER = 28, PACKET_SIZE = HEADER + HISTORY };
/* UDP relay envelope. Only routing information and the random XChaCha20
 * nonce leave the clients in clear. Authenticate the room and role too. */
enum { RELAY_PORT = 29297, ROUTE = 21, NONCE = 24, TAG = 16, SEALED = ROUTE + NONCE + TAG + PACKET_SIZE };
struct Peer {
    bool relay;
    u8 key[32], room[16], prefix[16];
    uint64_t counter;
    Handle fd;
    struct sockaddr_in remote;
    bool host, paired, sampled, failed;
    u32 tick, session, other, config, fileHash;
    u8 edition, otherEdition;
    u8 local[SLOTS], remoteInput[SLOTS];
    bool received[SLOTS];
    u32 digests[SLOTS];
    uint64_t lastRecv, lastSent;
    const char *status;
    bool finding;
    u8 request[SEALED], privateKey[32];
    char waiting[40];
};
static void put32(u8 *out, u32 v) {
    for (int i = 0; i < 4; i++)
        out[i] = (u8)(v >> (i * 8));
}
static bool random_bytes(u8 *out, size_t n) {
#ifdef _WIN32
    return BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return false;
    bool ok = fread(out, 1, n, f) == n;
    fclose(f);
    return ok;
#endif
}

static const char hex[] = "0123456789abcdef";

static bool usable_ip(struct in_addr ip) {
    u32 a = ntohl(ip.s_addr);
    return (a >> 24) && (a >> 24) < 224 && (a & 255) != 255;
}

static bool ipv4(const char *text) {
    struct in_addr ip;
    return inet_pton(AF_INET, text, &ip) == 1 && usable_ip(ip);
}

/* No DNS while typing, saving preferences or pasting an invite. Accept
 * ASCII host labels (including punycode) and dotted IPv4 addresses. */
bool peer_valid_server(const char *server) {
    if (ipv4(server)) return true;
    size_t n = strlen(server);
    if (n && server[n - 1] == '.') n--;
    if (!n || n > 253) return false;
    int label = 0;
    bool letter = false;
    for (size_t i = 0; i < n; i++) {
        char c = server[i];
        if (c == '.') {
            if (!label || server[i - 1] == '-') return false;
            label = 0;
            letter = false;
            continue;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) letter = true;
        else if (!(c >= '0' && c <= '9') && !(label && c == '-')) return false;
        if (++label > 63) return false;
    }
    return letter && server[n - 1] != '-';
}

static bool parse_invite(const char *text, char server[RELAY_HOST_CAP]) {
    const char *sep = strchr(text, '#');
    if (!sep || sep - text >= RELAY_HOST_CAP || strlen(sep + 1) != 32 || strspn(sep + 1, hex) != 32)
        return false;
    memcpy(server, text, sep - text);
    server[sep - text] = 0;
    return peer_valid_server(server);
}

bool peer_valid_address(const char *text, bool relay) {
    char server[RELAY_HOST_CAP];
    return relay ? parse_invite(text, server) : ipv4(text);
}

/* The relay listens on IPv4. Resolve only the server portion and only
 * once per connection, so a DNS change takes effect on the next game. */
static bool resolve_server(const char *server, struct in_addr *ip) {
    if (inet_pton(AF_INET, server, ip) == 1) return usable_ip(*ip);
    struct addrinfo hints = {0}, *result = NULL;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(server, NULL, &hints, &result)) return false;
    bool found = false;
    for (struct addrinfo *a = result; a; a = a->ai_next) {
        struct in_addr target = ((struct sockaddr_in *)a->ai_addr)->sin_addr;
        if (usable_ip(target)) {
            *ip = target;
            found = true;
            break;
        }
    }
    freeaddrinfo(result);
    return found;
}

bool peer_invite(char out[INVITE_CAP], const char *address) {
    u8 secret[16];
    if (!peer_valid_server(address) || !random_bytes(secret, sizeof secret)) return false;
    SDL_strlcpy(out, address, INVITE_CAP);
    char *p = out + strlen(out);
    *p++ = '#';
    for (size_t i = 0; i < sizeof secret; i++) {
        *p++ = hex[secret[i] >> 4];
        *p++ = hex[secret[i] & 15];
    }
    *p = 0;
    crypto_wipe(secret, sizeof secret);
    return true;
}

static bool relay_init(Peer *p, const char *secret) {
    /* Independent routing ID and encryption key derived from the invite.
     * A fresh random nonce prefix per client also protects repeated invites. */
    u8 material[48];
    crypto_blake2b(material, sizeof material, (const u8 *)secret, 32);
    memcpy(p->room, material, 16);
    memcpy(p->key, material + 16, 32);
    crypto_wipe(material, sizeof material);
    return random_bytes(p->prefix, sizeof p->prefix);
}

static void seal(Peer *p, u8 packet[SEALED], const u8 msg[PACKET_SIZE]) {
    memcpy(packet, "AOR1", 4);
    packet[4] = p->host;
    memcpy(packet + 5, p->room, 16);
    u8 *nonce = packet + ROUTE, *mac = nonce + NONCE;
    memcpy(nonce, p->prefix, 16);
    put32(nonce + 16, (u32)p->counter);
    put32(nonce + 20, (u32)(p->counter >> 32));
    p->counter++;
    crypto_aead_lock(mac + TAG, mac, p->key, nonce, packet, ROUTE, msg, PACKET_SIZE);
}

static bool unseal(Peer *p, const u8 packet[SEALED], u8 msg[PACKET_SIZE]) {
    const u8 *nonce = packet + ROUTE, *mac = nonce + NONCE;
    if (memcmp(packet, "AOR1", 4) || packet[4] != !p->host || memcmp(packet + 5, p->room, 16)) return false;
    return !crypto_aead_unlock(msg, mac, p->key, nonce, packet, ROUTE, mac + TAG, PACKET_SIZE);
}

u32 peer_digest(const World *w) {
    /* Stable fields only, never pointers, padding or host byte order. */
    u32 hash = 2166136261u;
#define MIX(x) hash = (hash ^ (u32)(x)) * 16777619u
    MIX(w->game.level);
    MIX(w->levelTick);
    MIX(w->timer);
    MIX(w->game.objective);
    MIX(w->game.nextLevel);
    MIX(w->camX);
    MIX(w->camY);
    for (int i = 0; i < 2; i++) {
        const Player *p = i ? &w->ast : &w->player;
        MIX(p->x);
        MIX(p->y);
        MIX(p->state);
        MIX(p->health);
        MIX(p->lives);
        MIX(p->score);
    }
    for (int i = 0; i < ENT_SLOTS; i++) {
        const Entity *e = &w->sim.e[i];
        MIX(e->type);
        if (e->type != -1) {
            MIX(e->x);
            MIX(e->y);
            MIX(e->state);
        }
    }
#undef MIX
    return hash;
}
/* Discovery is by release. Peers negotiate the rules inside the room,
 * so the relay never needs to know either edition. */
static u32 lobby_code(void) {
    return crc32(0, (const u8 *)AO_VERSION, sizeof AO_VERSION);
}

static void configure(Peer *p, const World *w) {
    const Assets *a = w->assets;
    const EntityTables *tables = w->ent;
    p->edition = !a->rom ? 1 : rom_only(a) ? 2 : 3;
    u8 settings[] = {(u8)w->lv.exeIndex, (u8)w->difficulty, (u8)w->game.character,
                     (u8)w->fbW, (u8)(w->fbW >> 8), (u8)w->fbH, (u8)(w->fbH >> 8)};
    p->config = crc32(lobby_code(), settings, sizeof settings);
    u32 sum = 0;
    if (a->rom) sum = crc32(sum, a->rom, CARTRIDGE_SIZE);
    if (a->haveEpf) sum = crc32(sum, a->epf.data, (uInt)a->epf.size);
    if (tables->exeData) sum = crc32(sum, tables->exeData, (uInt)tables->exeDataSize);
    p->fileHash = sum;
}
static void send_control(Peer *p, const u8 *msg) {
    sendto(p->fd, (const char *)msg, SEALED, 0, (const struct sockaddr *)&p->remote, sizeof p->remote);
}
void peer_close(Peer *p) {
    if (!p) return;
    if (p->finding && p->host) {
        p->request[4] = 'C';
        send_control(p, p->request);
    }
    if (p->fd != BAD_SOCKET) closesocket(p->fd);
#ifdef _WIN32
    WSACleanup();
#endif
    crypto_wipe(p, sizeof *p);
    free(p);
}
static Peer *open_socket(const char *server, bool host, bool relay) {
    SDL_ClearError();
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data)) return NULL;
#endif
    Peer *p = xcalloc(1, sizeof *p);
    p->fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (p->fd == BAD_SOCKET) goto fail;
    struct sockaddr_in target = {0};
    target.sin_family = AF_INET;
    p->relay = relay;
    target.sin_port = htons(p->relay ? RELAY_PORT : PORT);
    if (p->relay) {
        if (!peer_valid_server(server) || !resolve_server(server, &target.sin_addr)) {
            SDL_SetError("Cannot resolve the relay. Check its hostname and IPv4 DNS record.");
            goto fail;
        }
    } else if (inet_pton(AF_INET, server, &target.sin_addr) != 1 || !usable_ip(target.sin_addr)) goto fail;
#ifdef _WIN32
    u_long flag = 1;
    if (ioctlsocket(p->fd, FIONBIO, &flag) != 0) goto fail;
#else
    if (fcntl(p->fd, F_SETFL, O_NONBLOCK) < 0) goto fail;
#endif
    if (host && !p->relay) {
        if (bind(p->fd, (const struct sockaddr *)&target, sizeof target) != 0) goto fail;
    } else
        p->remote = target;
    p->host = host;
    if (!random_bytes((u8 *)&p->session, sizeof p->session)) goto fail;
    if (!p->session) p->session = 1;
    p->lastRecv = SDL_GetTicks();
    p->status = host ? "Waiting for player 2" : "Connecting to player 1";
    return p;
fail:
    peer_close(p);
    return NULL;
}

Peer *peer_open(const char *addr, bool host, const World *w) {
    const char *secret = strchr(addr, '#');
    char server[RELAY_HOST_CAP];
    if (secret && !parse_invite(addr, server)) {
        SDL_SetError("Check the invitation.");
        return NULL;
    }
    Peer *p = open_socket(secret ? server : addr, host, secret != NULL);
    if (!p) return NULL;
    if (secret && !relay_init(p, secret + 1)) {
        peer_close(p);
        return NULL;
    }
    configure(p, w);
    return p;
}
/* AOL1 and AOR1 share the port and fixed packet size. Directory replies
 * are only accepted from the chosen relay, for the current request. */
static bool receive_control(Peer *p, const u8 *request, u8 *reply, int match) {
    for (int i = 0; i < 16; i++) {
        struct sockaddr_in src = {0};
        AddressLen n = sizeof src;
        int got = (int)recvfrom(p->fd, (char *)reply, SEALED + 1, 0, (struct sockaddr *)&src, &n);
        if (got < 0) break;
        if (got == SEALED && src.sin_port == p->remote.sin_port &&
            src.sin_addr.s_addr == p->remote.sin_addr.s_addr && !memcmp(reply, "AOL1", 4) &&
            !memcmp(reply + 5, request + 5, match - 5))
            return true;
    }
    return false;
}

struct LobbyBrowser {
    LobbyPage results;
    Peer *link;
    char server[RELAY_HOST_CAP];
    SDL_AtomicInt state;
    u8 request[SEALED];
    uint64_t next, started;
    bool pending;
};

static void free_browser(LobbyBrowser *b) {
    peer_close(b->link);
    free(b);
}

/* Resolve away from the render thread. A detached resolver owns cleanup
 * if the user left before the result arrived. */
enum { RESOLVING, RESOLVED, ABANDONED };
static int SDLCALL resolve_browser(void *data) {
    LobbyBrowser *b = data;
    b->link = open_socket(b->server, false, true);
    if (!SDL_CompareAndSwapAtomicInt(&b->state, RESOLVING, RESOLVED)) free_browser(b);
    return 0;
}
void lobby_close(LobbyBrowser *b) {
    if (b && !SDL_CompareAndSwapAtomicInt(&b->state, RESOLVING, ABANDONED)) free_browser(b);
}

LobbyBrowser *lobby_find(const char *server) {
    if (!peer_valid_server(server)) return NULL;
    LobbyBrowser *b = xcalloc(1, sizeof *b);
    SDL_strlcpy(b->server, server, sizeof b->server);
    memcpy(b->request, "AOL1?", 5);
    put32(b->request + 5, lobby_code());
    b->results.status = "Looking for games...";
    SDL_Thread *thread = SDL_CreateThread(resolve_browser, "Relay lookup", b);
    if (!thread) {
        free(b);
        return NULL;
    }
    SDL_DetachThread(thread);
    return b;
}

void lobby_refresh(LobbyBrowser *b, int page) {
    if (!b) return;
    if (page != b->results.page) {
        b->results.count = 0;
        b->results.status = "Looking for games...";
    }
    b->results.page = page;
    b->next = 0;
    b->pending = false;
}

const LobbyPage *lobby_poll(LobbyBrowser *b) {
    LobbyPage *out = &b->results;
    if (SDL_GetAtomicInt(&b->state) != RESOLVED) return out;
    if (!b->link) {
        out->status = "Cannot reach relay. Check the hostname in Online host.";
        return out;
    }
    uint64_t now = SDL_GetTicks();
    if (now >= b->next) {
        if (!b->pending) {
            if (!random_bytes(b->request + 9, 8)) {
                out->status = "Could not start search.";
                out->count = 0;
                return out;
            }
            b->request[17] = (u8)out->page;
            b->started = now;
            b->pending = true;
        }
        send_control(b->link, b->request);
        b->next = now + 800;
    }
    u8 msg[SEALED + 1];
    if (b->pending && receive_control(b->link, b->request, msg, 17) && msg[4] == 'L' &&
        msg[17] < msg[18] && msg[19] <= LOBBY_ROWS) {
        out->page = msg[17];
        out->pages = msg[18];
        out->count = msg[19];
        for (int i = 0; i < out->count; i++) {
            memcpy(out->row[i].id, msg + 20 + i * 10, LOBBY_ID);
            out->row[i].seconds = rd16le(msg + 28 + i * 10);
        }
        out->status = out->count ? NULL : "No matching games yet. Open a lobby to play as Obelix.";
        b->pending = false;
        b->next = now + 2500;
    }
    if (b->pending && now - b->started > 4000) {
        out->count = out->pages = 0;
        out->status = "No response. Check UDP 29297 or update the relay.";
    }
    return out;
}

Peer *peer_public(const char *server, const u8 *joinId, const World *w) {
    Peer *p = open_socket(server, !joinId, true);
    if (!p) return NULL;
    configure(p, w);
    memcpy(p->request, joinId ? "AOL1J" : "AOL1H", 5);
    put32(p->request + 5, lobby_code());
    if (joinId) memcpy(p->request + 9, joinId, LOBBY_ID);
    if ((!joinId && !random_bytes(p->request + 9, LOBBY_ID)) ||
        !random_bytes(p->privateKey, 32) || !random_bytes(p->prefix, 16)) {
        peer_close(p);
        return NULL;
    }
    crypto_x25519_public_key(p->request + 17, p->privateKey);
    if (!joinId)
        SDL_snprintf(p->waiting, sizeof p->waiting, "Lobby %02X%02X%02X / Waiting for Asterix",
                     p->request[9], p->request[10], p->request[11]);
    p->finding = true;
    p->status = joinId ? "Joining public lobby..." : "Opening public lobby...";
    return p;
}

static bool public_keys(Peer *p, const u8 *other) {
    /* Bind the shared secret to both ephemeral keys in host/guest order.
     * The directory introduces strangers. It does not authenticate identities. */
    u8 context[96], material[48], zero[32] = {0};
    const u8 *mine = p->request + 17;
    if (!crypto_verify32(mine, other)) return false;
    crypto_x25519(context, p->privateKey, other);
    crypto_wipe(p->privateKey, 32);
    if (!crypto_verify32(context, zero)) return false;
    memcpy(context + 32, p->host ? mine : other, 32);
    memcpy(context + 64, p->host ? other : mine, 32);
    crypto_blake2b(material, sizeof material, context, sizeof context);
    memcpy(p->room, material, 16);
    memcpy(p->key, material + 16, 32);
    crypto_wipe(context, sizeof context);
    crypto_wipe(material, sizeof material);
    return true;
}

static int match_public(Peer *p, uint64_t now) {
    if (!p->lastSent || now - p->lastSent >= 600) {
        send_control(p, p->request);
        p->lastSent = now;
    }
    u8 msg[SEALED + 1];
    if (receive_control(p, p->request, msg, 49)) {
        if (msg[4] == 'W' && p->host) {
            p->status = p->waiting;
            p->lastRecv = now;
        } else if (msg[4] == 'P' && public_keys(p, msg + 49)) {
            p->finding = false;
            p->lastRecv = now;
            p->lastSent = 0;
            p->status = "Player found. Connecting...";
            return 1;
        } else {
            p->status = msg[4] == 'F' ? "Lobby limit reached. Try later." : "Lobby no longer available.";
            return -1;
        }
    }
    if (now - p->lastRecv > 6000) {
        p->status = "No public lobby response. Check UDP 29297 or update the relay.";
        return -1;
    }
    return 0;
}

static void transmit(Peer *p, uint64_t now) {
    if (!p->remote.sin_port) return;
    u8 msg[PACKET_SIZE] = {0};
    memcpy(msg, "AOC1", 4);
    put32(msg + 4, p->session);
    put32(msg + 8, p->other);
    put32(msg + 12, p->config);
    put32(msg + 16, p->tick);
    put32(msg + 20, p->digests[p->tick % SLOTS]);
    msg[24] = p->host;
    msg[25] = p->edition;
    for (int k = 0; k < HISTORY; k++)
        msg[HEADER + k] = p->local[(p->tick + DELAY - k) % SLOTS];
    u8 packet[SEALED];
    if (p->relay) seal(p, packet, msg);
    sendto(p->fd, (const char *)(p->relay ? packet : msg), p->relay ? SEALED : PACKET_SIZE, 0,
           (const struct sockaddr *)&p->remote, sizeof p->remote);
    p->lastSent = now;
}
static void receive(Peer *p, World *w, uint64_t now) {
    for (int i = 0; i < 32; i++) {
        u8 packet[SEALED + 1], plain[PACKET_SIZE];
        struct sockaddr_in src = {0};
        AddressLen n = sizeof src;
        int got = (int)recvfrom(p->fd, (char *)packet, sizeof packet, 0, (struct sockaddr *)&src, &n);
        if (got < 0) break;
        if (got != (p->relay ? SEALED : PACKET_SIZE)) continue;
        if (p->remote.sin_port &&
            (src.sin_port != p->remote.sin_port || src.sin_addr.s_addr != p->remote.sin_addr.s_addr))
            continue;
        if (p->relay && !unseal(p, packet, plain)) continue;
        const u8 *msg = p->relay ? plain : packet;
        if (memcmp(msg, "AOC1", 4) || msg[24] != (u8)!p->host) continue;
        u32 sender = rd32le(msg + 4), echo = rd32le(msg + 8), frame = rd32le(msg + 16);
        if (!sender || (p->other && p->other != sender) || (echo && echo != p->session)) continue;
        if (frame > p->tick + DELAY + 1 || p->tick > frame + DELAY + 1) continue;
        if (rd32le(msg + 12) != p->config) {
            p->status = "Version or game settings mismatch";
            p->failed = true;
            return;
        }
        /* Delayed datagrams from a previous pairing cannot refresh the
         * timeout or overwrite inputs that have already been consumed. */
        if (p->paired && (!echo || frame + DELAY < p->tick)) continue;
        if (!msg[25] || msg[25] > 3 || (p->other && msg[25] != p->otherEdition)) continue;
        if (!p->other) {
            p->otherEdition = msg[25];
            if (p->otherEdition != p->edition) {
                if (!world_crossplay(w)) {
                    p->status = "Could not load shared co-op rules";
                    p->failed = true;
                    return;
                }
                /* Both clients rebuild frame zero before acknowledging
                 * the other session. Ignore unacknowledged digests. */
                p->fileHash = 0;
                p->digests[0] = peer_digest(w);
                SDL_Log("Co-op: mixed editions, shared SNES rules");
            }
            p->other = sender;
            p->remote = src;
            p->lastSent = 0;
        }
        if (!echo) continue;
        if (frame <= p->tick && p->digests[frame % SLOTS] != rd32le(msg + 20)) {
            p->status = "Simulation diverged";
            p->failed = true;
            return;
        }
        if (!p->paired) {
            p->paired = true;
            p->lastSent = 0;
        }
        p->lastRecv = now;
        for (int k = 0; k < HISTORY; k++) {
            u32 tick = frame + DELAY - k;
            if (tick < p->tick || tick > p->tick + 2 * DELAY + 1) continue;
            p->remoteInput[tick % SLOTS] = msg[HEADER + k] & 127;
            p->received[tick % SLOTS] = true;
        }
    }
}
const char *peer_status(const Peer *p) {
    return p->status;
}
int peer_step(Peer *p, World *w, u16 local, u16 *first, u16 *second) {
    uint64_t now = SDL_GetTicks();
    if (p->finding) {
        int status = match_public(p, now);
        if (status <= 0) return status;
    }
    u32 i = p->tick % SLOTS;
    if (!p->sampled) {
        p->digests[i] = peer_digest(w) ^ p->fileHash;
        p->local[(p->tick + DELAY) % SLOTS] = local & 127;
        p->sampled = true;
        p->lastSent = 0;
    }
    receive(p, w, now);
    if (!p->lastSent || now - p->lastSent >= (p->paired ? 12 : 150)) transmit(p, now);
    if (p->failed) return -1;
    if (now - p->lastRecv > (p->paired || p->request[0] ? 10000 : 60000)) {
        p->status = "Connection timed out";
        return -1;
    }
    if (!p->paired || !p->received[i]) {
        if (p->paired && now - p->lastRecv > 300) p->status = "Waiting for peer";
        return 0;
    }
    *first = p->host ? p->local[i] : p->remoteInput[i];
    *second = p->host ? p->remoteInput[i] : p->local[i];
    p->received[i] = false;
    p->tick++;
    p->sampled = false;
    p->status = NULL;
    return 1;
}

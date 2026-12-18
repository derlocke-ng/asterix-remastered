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
    u32 tick, session, other, config;
    u8 local[SLOTS], remoteInput[SLOTS];
    bool received[SLOTS];
    u32 digests[SLOTS];
    uint64_t lastRecv, lastSent;
    const char *status;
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
static u32 fingerprint(const World *w) {
    const Assets *a = w->assets;
    u32 sum = crc32(0, (const u8 *)AO_VERSION, sizeof AO_VERSION);
    if (a->rom) sum = crc32(sum, a->rom, CARTRIDGE_SIZE);
    if (a->haveEpf) sum = crc32(sum, a->epf.data, (uInt)a->epf.size);
    if (w->ent->exeData) sum = crc32(sum, w->ent->exeData, (uInt)w->ent->exeDataSize);
    return sum ^ peer_digest(w);
}
void peer_close(Peer *p) {
    if (!p) return;
    if (p->fd != BAD_SOCKET) closesocket(p->fd);
#ifdef _WIN32
    WSACleanup();
#endif
    crypto_wipe(p, sizeof *p);
    free(p);
}
Peer *peer_open(const char *addr, bool host, const World *w) {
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
    const char *secret = strchr(addr, '#');
    p->relay = secret != NULL;
    target.sin_port = htons(p->relay ? RELAY_PORT : PORT);
    if (p->relay) {
        char server[RELAY_HOST_CAP];
        if (!parse_invite(addr, server)) goto fail;
        if (!resolve_server(server, &target.sin_addr)) {
            SDL_SetError("Cannot resolve the relay. Check its hostname and IPv4 DNS record.");
            goto fail;
        }
        if (!relay_init(p, secret + 1)) goto fail;
    } else if (inet_pton(AF_INET, addr, &target.sin_addr) != 1 || !usable_ip(target.sin_addr)) goto fail;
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
    p->config = fingerprint(w);
    if (!random_bytes((u8 *)&p->session, sizeof p->session)) goto fail;
    if (!p->session) p->session = 1;
    p->lastRecv = SDL_GetTicks();
    p->status = host ? "Waiting for player 2" : "Connecting to player 1";
    return p;
fail:
    peer_close(p);
    return NULL;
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
    for (int k = 0; k < HISTORY; k++)
        msg[HEADER + k] = p->local[(p->tick + DELAY - k) % SLOTS];
    u8 packet[SEALED];
    if (p->relay) seal(p, packet, msg);
    sendto(p->fd, (const char *)(p->relay ? packet : msg), p->relay ? SEALED : PACKET_SIZE, 0,
           (const struct sockaddr *)&p->remote, sizeof p->remote);
    p->lastSent = now;
}
static void receive(Peer *p, uint64_t now) {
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
            p->status = "Version, game or stage mismatch";
            p->failed = true;
            return;
        }
        /* Delayed datagrams from a previous pairing cannot refresh the
         * timeout or overwrite inputs that have already been consumed. */
        if (p->paired && (!echo || frame + DELAY < p->tick)) continue;
        if (!p->other) {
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
int peer_step(Peer *p, const World *w, u16 local, u16 *first, u16 *second) {
    uint64_t now = SDL_GetTicks();
    u32 i = p->tick % SLOTS;
    if (!p->sampled) {
        p->digests[i] = peer_digest(w);
        p->local[(p->tick + DELAY) % SLOTS] = local & 127;
        p->sampled = true;
        p->lastSent = 0;
    }
    receive(p, now);
    if (!p->lastSent || now - p->lastSent >= (p->paired ? 12 : 150)) transmit(p, now);
    if (p->failed) return -1;
    if (now - p->lastRecv > (p->paired ? 10000 : 60000)) {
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

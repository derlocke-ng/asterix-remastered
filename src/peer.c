#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Handle;
typedef int AddressLen;
#define BAD_SOCKET INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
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
#include <SDL3/SDL.h>
#include <zlib.h>

/* Two peers run the same simulation. Each sends a sliding window of inputs
 * for recovery from packet loss. Neither can advance past a missing input.
 * The lead covers roughly 66 ms at the native frame rate. */
enum { PORT = 29296, DELAY = 4, HISTORY = 16, SLOTS = 32, HEADER = 28, PACKET_SIZE = HEADER + HISTORY };
struct Peer {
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
    free(p);
}
Peer *peer_open(const char *addr, bool host, const World *w) {
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data)) return NULL;
#endif
    Peer *p = xcalloc(1, sizeof *p);
    p->fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (p->fd == BAD_SOCKET) goto fail;
    struct sockaddr_in target = {0};
    target.sin_family = AF_INET;
    target.sin_port = htons(PORT);
    if (inet_pton(AF_INET, addr, &target.sin_addr) != 1 || target.sin_addr.s_addr == 0) goto fail;
#ifdef _WIN32
    u_long flag = 1;
    if (ioctlsocket(p->fd, FIONBIO, &flag) != 0) goto fail;
#else
    if (fcntl(p->fd, F_SETFL, O_NONBLOCK) < 0) goto fail;
#endif
    if (host) {
        if (bind(p->fd, (const struct sockaddr *)&target, sizeof target) != 0) goto fail;
    } else
        p->remote = target;
    p->host = host;
    p->config = fingerprint(w);
    p->session = (u32)SDL_GetPerformanceCounter() | 1;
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
    sendto(p->fd, (const char *)msg, sizeof msg, 0, (const struct sockaddr *)&p->remote, sizeof p->remote);
    p->lastSent = now;
}
static void receive(Peer *p, uint64_t now) {
    for (int i = 0; i < 32; i++) {
        u8 msg[PACKET_SIZE + 1];
        struct sockaddr_in src = {0};
        AddressLen n = sizeof src;
        int got = (int)recvfrom(p->fd, (char *)msg, sizeof msg, 0, (struct sockaddr *)&src, &n);
        if (got < 0) break;
        if (got != PACKET_SIZE || memcmp(msg, "AOC1", 4) || msg[24] != (u8)!p->host) continue;
        if (p->remote.sin_port &&
            (src.sin_port != p->remote.sin_port || src.sin_addr.s_addr != p->remote.sin_addr.s_addr))
            continue;
        u32 sender = rd32le(msg + 4), echo = rd32le(msg + 8), frame = rd32le(msg + 16);
        if (!sender || (p->other && p->other != sender) || (echo && echo != p->session)) continue;
        if (frame > p->tick + DELAY + 1 || p->tick > frame + DELAY + 1) continue;
        if (rd32le(msg + 12) != p->config) {
            p->status = "Version, game or stage mismatch";
            p->failed = true;
            return;
        }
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

/* Opt-in loopback test. Two independent simulations, different inputs,
 * asymmetric polling and repeated controller events. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "peer.h"
#include "practice.h"
#include "player.h"

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) die("peer.c:%d: %s", __LINE__, #x);                                                        \
    } while (0)
typedef struct {
    EntityTables tables;
    World world;
    Peer *link;
    int frame;
    u32 digest[600];
} Side;
static Side sides[2];
static u16 keys(int player, int frame) {
    if (frame < 4) return 0;
    frame -= 4;
    if (player == 0) return IN_RIGHT | IN_RUN | (frame % 65 < 8 ? IN_JUMP : 0);
    return IN_RIGHT | (frame % 35 < 12 ? IN_ATTACK : IN_RUN);
}
int main(int argc, char **argv) {
    CHECK((argc == 2 || argc == 3) && SDL_Init(0));
    char invite[INVITE_CAP];
    const char *address = "127.0.0.1";
    if (argc == 3) {
        CHECK(!strcmp(argv[2], "--relay") && peer_invite(invite, "localhost"));
        CHECK(peer_valid_address(invite, true) && !peer_valid_address(invite, false));
        address = invite;
    }
    Assets a;
    BasePalette pal;
    CHECK(assets_open(&a, argv[1]) && base_palette_load(&pal, &a));
    for (int i = 0; i < 2; i++) {
        Side *s = &sides[i];
        CHECK(entity_tables_load(&s->tables, &a));
        CHECK(world_init(&s->world, &a, &pal, &s->tables, "VILLAGE", 320, 200, 1));
        world_join(&s->world);
        s->link = peer_open(address, !i, &s->world);
        CHECK(s->link);
    }
    uint64_t deadline = SDL_GetTicks() + 15000;
    for (int n = 0; sides[0].frame < 600 || sides[1].frame < 600; n++) {
        CHECK(SDL_GetTicks() < deadline);
        int i = n % 5 == 1;
        Side *s = &sides[i];
        if (s->frame >= 600) continue;
        u16 first, second;
        int status = peer_step(s->link, &s->world, keys(i, s->frame + 4), &first, &second);
        CHECK(status >= 0);
        if (!status) {
            if (!(n % 20)) SDL_Delay(1);
            continue;
        }
        CHECK(first == keys(0, s->frame) && second == keys(1, s->frame));
        Practice settings = {.partnerInput = second, .snes = true, .partnerSnes = true};
        do {
            CHECK(!practice_step(&s->world, &settings, first, NULL));
        } while (s->world.drawPending);
        s->digest[s->frame++] = peer_digest(&s->world);
        if (argc == 3 && i == 0) SDL_Delay(6);
    }
    CHECK(!memcmp(sides[0].digest, sides[1].digest, sizeof sides[0].digest));
    CHECK(sides[0].world.ast.x != sides[0].world.player.x);
    for (int i = 0; i < 2; i++) {
        peer_close(sides[i].link);
        world_free(&sides[i].world);
        entity_tables_free(&sides[i].tables);
    }
    assets_close(&a);
    SDL_Quit();
    puts("600 co-op frames matched with separate movement, jump and attack inputs");
    return 0;
}

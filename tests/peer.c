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
    Assets assets;
    BasePalette pal;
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
    CHECK((argc >= 2 && argc <= 4) && SDL_Init(0));
    char invite[INVITE_CAP];
    const char *address = "127.0.0.1";
    bool publicLobby = argc >= 3 && !strcmp(argv[2], "--public");
    if (argc >= 3 && !publicLobby) {
        CHECK(!strcmp(argv[2], "--relay") && peer_invite(invite, "localhost"));
        CHECK(peer_valid_address(invite, true) && !peer_valid_address(invite, false));
        address = invite;
    }
    for (int i = 0; i < 2; i++) {
        Side *s = &sides[i];
        CHECK(assets_open(&s->assets, argv[i && argc == 4 ? 3 : 1]));
        CHECK(base_palette_load(&s->pal, &s->assets));
        CHECK(entity_tables_load(&s->tables, &s->assets));
        CHECK(world_init(&s->world, &s->assets, &s->pal, &s->tables, "VILLAGE", 320, 200, 1));
        world_join(&s->world);
        if (!publicLobby)
            s->link = peer_open(address, !i, &s->world);
        else if (!i)
            s->link = peer_public("localhost", NULL, &s->world);
        else {
            LobbyBrowser *browser = lobby_find("localhost");
            CHECK(browser);
            uint64_t until = SDL_GetTicks() + 5000;
            const LobbyPage *page;
            do {
                u16 first, second;
                CHECK(SDL_GetTicks() < until);
                CHECK(peer_step(sides[0].link, &sides[0].world, keys(0, 4), &first, &second) == 0);
                SDL_Delay(5);
                page = lobby_poll(browser);
            } while (!page->count);
            CHECK(page->count == 1 && page->pages == 1);
            s->link = peer_public("localhost", page->row[0].id, &s->world);
            lobby_close(browser);
        }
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
        if (argc >= 3 && i == 0) SDL_Delay(6);
    }
    CHECK(!memcmp(sides[0].digest, sides[1].digest, sizeof sides[0].digest));
    CHECK(sides[0].world.ast.x != sides[0].world.player.x);
    for (int i = 0; i < 2; i++) {
        CHECK((sides[i].tables.local != NULL) == (argc == 4));
        peer_close(sides[i].link);
        world_free(&sides[i].world);
        entity_tables_free(&sides[i].tables);
        assets_close(&sides[i].assets);
    }
    SDL_Quit();
    puts("600 co-op frames matched with separate movement, jump and attack inputs");
    return 0;
}

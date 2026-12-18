/* Each participant reads only its own files. Check offscreen geometry and
 * linked actors too, since a short replay won't reach every encounter. */
#include "peer.h"
#include "practice.h"

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) die("crossplay.c:%d: %s", __LINE__, #x);                                                   \
    } while (0)
static Assets assets[2];
static BasePalette pal[2];
static EntityTables tables[2];
static World world[2];

static bool advance(World *w, int frame) {
    Practice p = {.snes = true, .partnerSnes = true, .coop = true};
    p.partnerInput = IN_RIGHT | (frame % 58 < 17 ? IN_ATTACK : IN_RUN);
    if (frame % 67 < 9) p.partnerInput |= IN_JUMP;
    u16 keys = IN_RIGHT | IN_RUN | (frame % 65 < 8 ? IN_JUMP : 0);
    if (frame % 37 < 7) keys |= IN_ATTACK;
    bool ended;
    do {
        ended = practice_step(w, &p, keys, NULL);
    } while (w->drawPending && !ended);
    return ended;
}

int main(int argc, char **argv) {
    CHECK(argc == 3 || argc == 4);
    for (int i = 0; i < 2; i++) {
        const char *companion = i == 0 && argc == 4 ? argv[3] : NULL;
        CHECK(assets_open_game(&assets[i], argv[i + 1], companion));
        CHECK(base_palette_load(&pal[i], &assets[i]));
        CHECK(entity_tables_load(&tables[i], &assets[i]));
        CHECK(world_init(&world[i], &assets[i], &pal[i], &tables[i], "VILLAGE", 320, 200, 1));
        world_join(&world[i]);
        CHECK(world_crossplay(&world[i]));
        CHECK(tables[i].local && tables[i].cartridge);
    }
    World *a = &world[0], *b = &world[1];
    CHECK(!rom_only(a->assets) && rom_only(b->assets));
    CHECK(peer_digest(a) == peer_digest(b));
    int frames = 0;
    for (int hero = 0; hero < 2; hero++)
        for (int i = 0; i < PRACTICE_COUNT; i++) {
            int id = practice_levels[i];
            for (int j = 0; j < 2; j++) {
                CHECK(practice_start(&world[j], id, 1, hero));
                world_join(&world[j]);
            }
            CHECK(a->timer == b->timer);
            CHECK(a->lv.widthPx == b->lv.widthPx && a->lv.heightPx == b->lv.heightPx);
            CHECK(a->lv.colSize == b->lv.colSize);
            CHECK(!memcmp(a->lv.colMap, b->lv.colMap, a->lv.colSize));
            CHECK(a->lvEnt.numSen == b->lvEnt.numSen);
            CHECK(a->lvEnt.totalCoins == b->lvEnt.totalCoins && a->lvEnt.totalStars == b->lvEnt.totalStars);
            CHECK(a->lvEnt.totalItems == b->lvEnt.totalItems);
            for (int j = 0; j < a->lvEnt.numSen; j++)
                CHECK(!memcmp(&a->lvEnt.sen[j], &b->lvEnt.sen[j], sizeof(SenRecord)));
            CHECK(peer_digest(a) == peer_digest(b));
            for (int f = 0; f < 900; f++) {
                bool ended = advance(a, f);
                bool other = advance(b, f);
                if (ended != other || peer_digest(a) != peer_digest(b))
                    die("%s diverged with hero %d at frame %d", level_exe_name(id), hero, f);
                frames++;
                if (ended) break;
            }
        }
    for (int i = 0; i < 2; i++) {
        world_free(&world[i]);
        entity_tables_free(&tables[i]);
        assets_close(&assets[i]);
    }
    printf("%d frames compared across %d stages with both leads\n", frames, PRACTICE_COUNT);
    return 0;
}

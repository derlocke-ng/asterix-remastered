#include <SDL3/SDL_main.h>
#include "frontend.h"
#include "save.h"
#include "player.h"

#define CHECK(e)                                                                                             \
    do {                                                                                                     \
        if (!(e)) die("save.c:%d: %s (%s)", __LINE__, #e, SDL_GetError());                                   \
    } while (0)
static World w;
static EntityTables tables;
static Practice settings;

static void key(SDL_Keycode code) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.scancode = SDL_GetScancodeFromKey(code, NULL);
    CHECK(SDL_PushEvent(&e));
}
static void step(int n) {
    for (int i = 0; i < n; i++)
        do {
            if (practice_step(&w, &settings,
                              w.game.level == 24   ? IN_DOWN
                              : w.game.level == 12 ? 0
                                                   : IN_RIGHT | IN_RUN | (i == 1 ? IN_JUMP : 0),
                              NULL))
                die("ended %d frame %d tick %d", w.game.level, i, w.levelTick);
        } while (w.drawPending);
}
static void compare_after_load(int hero, int level) {
    CHECK(practice_start(&w, level, 1, hero));
    w.game.language = level % (rom_only(w.assets) ? 4 : 6);
    step(3);
    int slot = 1 + level % SAVE_SLOTS;
    int mode = BEHAVIOR_AUTO;
    CHECK(save_write(&w, slot, BEHAVIOR_SNES));
    SaveInfo info = save_info(save_source(w.assets), slot);
    CHECK(info.valid && info.level == level && info.hero == hero);
    step(7);
    size_t n = world_snapshot(&w, NULL, false);
    u8 *before = xmalloc(n), *after = xmalloc(n);
    world_snapshot(&w, before, false);
    CHECK(practice_start(&w, 0, 2, !hero));
    if (!save_restore(&w, slot, &mode)) die("restore failed in level %d hero %d", level, hero);
    CHECK(mode == BEHAVIOR_SNES && w.game.level == level && w.game.character == hero);
    CHECK(world_player(&w)->attackCtx == &w.sim);
    step(7);
    CHECK(world_snapshot(&w, NULL, false) == n);
    world_snapshot(&w, after, false);
    if (memcmp(before, after, n)) {
        size_t pos = 0;
        while (pos < n && before[pos] == after[pos])
            pos++;
        die("different after restore at byte %zu in level %d hero %d", pos, level, hero);
    }
    free(after);
    free(before);
}

int main(int argc, char **argv) {
    Assets a;
    BasePalette palette;
    CHECK(argc == 2 && SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    CHECK(getenv("AO_TEST_PREFS") && strstr(getenv("AO_TEST_PREFS"), "test-save"));
    CHECK(assets_open(&a, argv[1]) && base_palette_load(&palette, &a));
    CHECK(entity_tables_load(&tables, &a));
    CHECK(world_init(&w, &a, &palette, &tables, "VILLAGE", 320, 200, 1));
    /* A state from another data source must not load, even if a copied
     * file has the expected slot name. These are isolated test profiles. */
    SaveSource source = save_source(&a);
    CHECK(save_write(&w, 1, BEHAVIOR_DOS));
    char own[2048], other[2048];
    SDL_snprintf(own, sizeof own, "%s/%s-1.sav", getenv("AO_TEST_PREFS"), save_prefix(source));
    for (int kind = SAVE_PC; kind <= SAVE_ROM; kind++) {
        if ((SaveSource)kind == source) continue;
        SDL_snprintf(other, sizeof other, "%s/%s-1.sav", getenv("AO_TEST_PREFS"), save_prefix(kind));
        CHECK(strcmp(own, other) && SDL_CopyFile(own, other));
        CHECK(save_info(kind, 1).exists && !save_info(kind, 1).valid);
        CHECK(SDL_RemovePath(other));
    }
    int savedMode = BEHAVIOR_SNES;
    CHECK(save_restore(&w, 1, &savedMode) && savedMode == BEHAVIOR_DOS);
    if (rom_only(&a)) {
        /* Simulate a pre-update save with obsolete fixed colours and fog.
         * The tile colour in the save must survive the sprite refresh. */
        CHECK(practice_start(&w, 0, 1, 0));
        int mode, colour = 182 * 3;
        u8 shield = w.lv.palette[colour], fog = w.lv.whiten[182];
        w.dac.pal6[colour] ^= 1;
        w.dac.actend8[colour] ^= 1;
        w.lv.pal6[colour] ^= 1;
        w.lv.palette[colour] ^= 1;
        w.lv.whiten[182] ^= 1;
        w.lv.palette[3 * PAL_TILE_BASE] ^= 1;
        u8 tile = w.lv.palette[3 * PAL_TILE_BASE];
        CHECK(save_write(&w, 1, BEHAVIOR_SNES));
        CHECK(save_restore(&w, 1, &mode));
        CHECK(w.dac.pal6[colour] == palette.pal6[colour] && w.dac.actend8[colour] == palette.actend8[colour]);
        CHECK(w.lv.pal6[colour] == palette.pal6[colour] && w.lv.palette[colour] == shield);
        CHECK(w.lv.whiten[182] == fog && w.lv.palette[3 * PAL_TILE_BASE] == tile);
    }
    for (int hero = 0; hero < 2; hero++)
        for (int i = 0; i < PRACTICE_COUNT; i++)
            compare_after_load(hero, practice_levels[i]);
    for (int hero = 0; hero < 2; hero++) {
        CHECK(practice_start(&w, 0, 1, hero));
        settings.coop = true;
        settings.partnerInput = IN_RUN | IN_RIGHT;
        settings.partnerSnes = true;
        int original = world_partner(&w)->x;
        int leader = world_player(&w)->x;
        for (int n = 0; n < 40; n++)
            do {
                CHECK(!practice_step(&w, &settings, 0, NULL));
            } while (w.drawPending);
        CHECK(world_dual(&w) && w.sim.ast == &w.ast && !w.ast.absent && !w.player.absent);
        CHECK(world_partner(&w)->x > original && world_player(&w)->x == leader);
        CHECK(world_partner(&w)->snes && !world_player(&w)->snes);
        int x = world_partner(&w)->x;
        CHECK(save_write(&w, 1, BEHAVIOR_AUTO));
        step(12);
        int behavior = 0;
        CHECK(save_restore(&w, 1, &behavior) && world_dual(&w));
        CHECK(w.sim.ast == &w.ast && world_partner(&w)->x == x);
        History h = {0};
        for (int n = 0; n < 12; n++) {
            step(1);
            history_record(&h, &w);
        }
        int moved = world_partner(&w)->x;
        CHECK(history_back(&h, &w) && history_back(&h, &w));
        CHECK(world_partner(&w)->x < moved && w.sim.ast == &w.ast);
        history_reset(&h);
        CHECK(practice_start(&w, 12, 1, hero));
        step(3);
        CHECK(w.coop && !world_dual(&w) && world_partner(&w)->absent);
    }
    settings.coop = false;
    settings.partnerInput = 0;
    CHECK(practice_start(&w, 0, 1, 0));
    step(75);
    Preferences p;
    prefs_load(&p, true);
    SessionMenu session = {.world = &w, .openPause = true, .canSave = true};
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    CHECK(SDL_CreateWindowAndRenderer("pause test", 1000, 640, SDL_WINDOW_RESIZABLE, &window, &renderer));
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    key(SDLK_RETURN);
    key(SDLK_RETURN);
    key(SDLK_ESCAPE);
    CHECK(launcher(&p, 2, "pause.bmp", renderer, &session));
    int x = w.player.x;
    step(15);
    CHECK(w.player.x != x);
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    key(SDLK_RETURN);
    key(SDLK_RETURN);
    CHECK(launcher(&p, 2, NULL, renderer, &session));
    CHECK(session.loaded && w.player.x == x);
    int last = save_latest(save_source(&a));
    char path[2048];
    SDL_snprintf(path, sizeof path, "%s/%s-%d.sav", getenv("AO_TEST_PREFS"), save_prefix(save_source(&a)),
                 last);
    CHECK(SDL_SaveFile(path, "broken", 6));
    CHECK(!save_restore(&w, last, &p.value[BEHAVIOR]) && w.player.x == x && w.loaded);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    world_free(&w);
    entity_tables_free(&tables);
    assets_close(&a);
    SDL_Quit();
    puts("Save, resume, replay and corruption checks passed");
    return 0;
}

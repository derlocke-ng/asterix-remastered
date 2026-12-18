#include "screens.h"
#include "view.h"
#include "practice.h"

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) die("cartridge.c:%d: %s", __LINE__, #x);                                                   \
    } while (0)
static World w;
static EntityTables tables;
static Screens ui;
static View view;

int main(int argc, char **argv) {
    Assets a;
    BasePalette pal;
    CHECK(argc == 2 && assets_open(&a, argv[1]));
    CHECK(rom_only(&a) && !a.haveEpf && !a.haveDir && !a.discWin);
    CHECK(base_palette_load(&pal, &a));
    CHECK(entity_tables_load(&tables, &a) && tables.cartridge && !tables.exeData);
    CHECK(world_init(&w, &a, &pal, &tables, "VILLAGE", 320, 200, 1));
    CHECK(view_load(&view, &a, &tables));
    screens_init(&ui, &w);
    Framebuffer f;
    fb_init(&f, 320, 200);
    screens_title(&ui);
    screens_render(&ui, &f);
    CHECK(ui.bg.pixels && f.px[68 * 320 + 80]);
    screens_key(&ui, UI_DOWN);
    for (int i = 1; i <= PRACTICE_COUNT; i++) {
        screens_key(&ui, UI_RIGHT);
        CHECK(ui.startLevel == practice_levels[i % PRACTICE_COUNT]);
    }
    screens_key(&ui, UI_UP);
    screens_key(&ui, UI_OK);
    CHECK(ui.screen == CHARACTER);
    screens_key(&ui, UI_RIGHT);
    CHECK(ui.character == 1 && screens_key(&ui, UI_OK) == UI_START);
    const ViewLayers layers = {.showBg = true, .showFg = true, .showMap = true, .showEntities = true};
    Practice p = {.snes = true};
    for (int hero = 0; hero < 2; hero++) {
        for (int i = 0; i < PRACTICE_COUNT; i++) {
            int level = practice_levels[i];
            CHECK(practice_start(&w, level, 1, hero));
            CHECK(w.game.level == level && world_player(&w)->character == hero);
            int start = world_player(&w)->x;
            for (int j = 0; j < 175; j++) {
                u16 keys = IN_RUN | IN_RIGHT;
                if (j % 38 == 35) keys |= IN_ATTACK;
                if (j % 49 == 42) keys |= IN_JUMP;
                if (level == 12) keys = 0;
                bool ended;
                do {
                    ended = practice_step(&w, &p, keys, NULL);
                } while (w.drawPending);
                if (ended) break;
            }
            if (level == 0) CHECK(world_player(&w)->x > start);
            view_render(&view, &f, &w, &layers, true, 1);
            int pixels = 0;
            for (int j = 0; j < f.h * f.w; j++)
                pixels += f.px[j] != 0;
            CHECK(pixels > 1000);
        }
    }
    fb_free(&f);
    screens_free(&ui);
    view_free(&view);
    world_free(&w);
    entity_tables_free(&tables);
    assets_close(&a);
    puts("ROM only: both heroes, menu and 44 stage starts passed");
    return 0;
}

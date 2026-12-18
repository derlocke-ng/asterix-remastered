#include "screens.h"
#include "view.h"
#include "romui.h"
#include "practice.h"

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) die("cartridge.c:%d: %s", __LINE__, #x);                                                   \
    } while (0)
static World w;
static EntityTables tables;
static Screens ui;
static View view;

/* A held button, input device changes and rewind must not alter the
 * clock's unit. PAL Village shows 50 at the start, then each interval
 * of 200 reference frames lasts 361 or 362 native logic ticks. */
static void check_clock(int hero) {
    CHECK(practice_start(&w, 0, 1, hero));
    Practice cfg = {.snes = true};
    int last = 0, shown = 50;
    for (int tick = 1; tick <= 1810; tick++) {
        CHECK(!practice_step(&w, &cfg, 0, NULL));
        int value = world_timer_display(&w);
        if (value == shown) continue;
        CHECK(value == shown - 1 && (tick - last == 361 || tick - last == 362));
        last = tick;
        shown = value;
    }
    CHECK(shown == 45);
    int left = w.timer;
    cfg.enabled[STOP_CLOCK] = true;
    for (int i = 0; i < 80; i++)
        CHECK(!practice_step(&w, &cfg, 0, NULL));
    CHECK(w.timer == left);
    cfg.enabled[STOP_CLOCK] = false;
    cfg.snes = false;
    for (int i = 0; i < 340; i++)
        CHECK(!practice_step(&w, &cfg, 0, NULL));
    CHECK(w.timer == left - 340 && world_timer_display(&w) == w.timer / 340);
}

static void check_animations(int hero) {
    const SprBank *banks = hero ? view.aBanks : view.pBanks;
    for (int action = 0; action < tables.numPlayerAnims[hero]; action++) {
        const u16 *pose = tables.playerAnim[hero][action];
        for (; pose && pose[0] < 0xfffd; pose += 3) {
            unsigned bank = pose[1] - (hero ? 150u : 0u);
            CHECK(bank < 45 && pose[0] < banks[bank].numFrames);
        }
    }
}

static u32 screen_hash(Framebuffer *f, int x, int y, int width, int height) {
    u32 hash = 0;
    for (int j = y; j < y + height; j++)
        for (int i = x; i < x + width; i++)
            hash = 31 * hash + f->px[j * f->w + i];
    return hash;
}

/* Render the same two coins at different local animation phases. The
 * cartridge updates one shared tile for every coin in the level. */
static void check_coins(Framebuffer *f) {
    const ViewLayers sprites = {.showEntities = true};
    const int ticks[] = {0, 15, 29, 44, 58, 73};
    const int opaque[] = {16, 36, 54, 52, 36, 16};
    u32 faces[6];
    draw_clear(&w.draw);
    draw_add(&w.draw, 0, w.camX + 80, w.camY + 100, 0, 51);
    draw_add(&w.draw, 0, w.camX + 120, w.camY + 100, 3, 51);
    for (int i = 0; i < 6; i++) {
        w.levelTick = ticks[i];
        view_render(&view, f, &w, &sprites, true, 1);
        faces[i] = screen_hash(f, 76, 88, 10, 8);
        CHECK(faces[i] == screen_hash(f, 116, 88, 10, 8));
        int pixels = 0;
        for (int y = 88; y < 96; y++)
            for (int x = 76; x < 86; x++) {
                u8 c = f->px[y * f->w + x];
                if (!c) continue;
                CHECK(c > 192 && c < 208);
                pixels++;
            }
        CHECK(pixels == opaque[i]);
        if (i < 5)
            for (int j = 0; j < i; j++)
                CHECK(faces[i] != faces[j]);
    }
    CHECK(faces[5] == faces[0]);
    w.levelTick = 0;
    draw_clear(&w.draw);
}

static void check_soldiers(Framebuffer *f) {
    const ViewLayers sprites = {.showEntities = true};
    CHECK(practice_start(&w, 0, 1, 0));
    for (int i = 0; i < ENT_SLOTS; i++) w.sim.e[i].type = -1;
    /* Exercise the actual draw list, including its body and foot offsets. */
    const int poses[][3] = {{52, 10, 0}, {52, 11, 1}, {52, 13, 2}, {52, 14, 3}, {52, 16, 4},
                            {52, 17, 5}, {52, 19, 6}, {97, 0, 4}, {97, 1, 5}, {93, 4, 0}};
    for (size_t i = 0; i < sizeof poses / sizeof poses[0]; i++) {
        for (int flip = 0; flip < 2; flip++) {
            w.sim.e[0] = (Entity){.type = 1, .x = w.camX + 200, .y = w.camY + 120, .mirror = flip,
                                  .bank = poses[i][0], .frame = poses[i][1], .v4c = poses[i][2]};
            draw_clear(&w.draw);
            w.drawPending = true;
            world_frame_draw(&w);
            view_render(&view, f, &w, &sprites, true, 1);
            int torso = 0, feet = 0;
            for (int y = 56; y < 120; y++)
                for (int x = 144; x < 256; x++)
                    if (f->px[y * f->w + x]) {
                        torso += y < 100;
                        feet += y >= 112;
                    }
            CHECK(torso > 300 && feet > 20);
        }
    }
}

static void wait_for(Screen screen) {
    for (int i = 0; i < 3600 && ui.screen != screen; i++)
        CHECK(screens_tick(&ui) == UI_STAY);
    CHECK(ui.screen == screen);
}

static void check_opening(Framebuffer *f) {
    u32 flags[4], story[4];
    screens_startup(&ui);
    CHECK(ui.screen == ROM_LEGAL);
    wait_for(ROM_PUBLISHER);
    wait_for(ROM_LANGUAGE);
    for (int i = 0; i < 600; i++)
        screens_tick(&ui);
    CHECK(ui.screen == ROM_LANGUAGE);
    for (int lang = 0; lang < 4; lang++) {
        CHECK(ui.language == lang);
        screens_render(&ui, f);
        flags[lang] = screen_hash(f, 112, 0, 30, 200);
        CHECK(flags[lang]);
        CHECK(screens_key(&ui, UI_OK) == UI_STAY && ui.screen == ROM_STORY);
        ui.age = 800;
        screens_render(&ui, f);
        story[lang] = screen_hash(f, 32, 0, 256, 200);
        for (int j = 0; j < lang; j++)
            CHECK(flags[j] != flags[lang] && story[j] != story[lang]);
        wait_for(ROM_CHASE);
        wait_for(TITLE);
        for (int j = 0; j < 3; j++)
            screens_key(&ui, UI_DOWN);
        screens_key(&ui, UI_OK);
        CHECK(ui.screen == ROM_LANGUAGE);
        screens_key(&ui, UI_DOWN);
    }
    CHECK(ui.language == 0);
    screens_key(&ui, UI_BACK);
    CHECK(ui.screen == TITLE);
}

static void check_tally(Framebuffer *f, int hero) {
    CHECK(practice_start(&w, 0, 1, hero));
    Player *p = world_player(&w);
    p->timeBonus = 38;
    p->score = 3500;
    p->coinBank = 48;
    p->coins = 5;
    p->stars = 2;
    int lives = p->lives;
    game_level_ended(&w.game, p);
    CHECK(screens_after_level(&ui, &w, 38) && ui.screen == TALLY);
    CHECK(p->coinBank == 3 && p->score == 5400 && p->lives == lives + 1);
    ui.age = 50;
    screens_render(&ui, f);
    int side = hero ? 230 : 0;
    u32 entry = screen_hash(f, side, 148, 90, 50);
    CHECK(entry && !screen_hash(f, 230 - side, 148, 90, 50));
    ui.age = 330;
    screens_render(&ui, f);
    CHECK(entry != screen_hash(f, side, 148, 90, 50));
    Framebuffer expected;
    fb_init(&expected, 320, 200);
    fb_clear(&expected, 0);
    const u8 *tiles = w.assets->rom + 0x1439c6;
    rom_number(&expected, tiles, 176, 56, 0, 2);
    rom_number(&expected, tiles, 176, 72, 3, 2);
    rom_number(&expected, tiles, 176, 92, 2, 2);
    rom_number(&expected, tiles, 152, 120, 5400, 6);
    CHECK(screen_hash(f, 176, 56, 16, 44) == screen_hash(&expected, 176, 56, 16, 44));
    CHECK(screen_hash(f, 152, 120, 48, 8) == screen_hash(&expected, 152, 120, 48, 8));
    fb_free(&expected);
    screens_key(&ui, UI_OK);
    CHECK(p->coinBank == 3 && p->score == 5400 && p->lives == lives + 1);
}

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
    check_coins(&f);
    check_opening(&f);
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
        check_tally(&f, hero);
        check_clock(hero);
        check_animations(hero);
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
    check_soldiers(&f);
    fb_free(&f);
    screens_free(&ui);
    view_free(&view);
    world_free(&w);
    entity_tables_free(&tables);
    assets_close(&a);
    puts("ROM only: both heroes, menu and 44 stage starts passed");
    return 0;
}

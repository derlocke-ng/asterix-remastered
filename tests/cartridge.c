#include "screens.h"
#include "view.h"
#include "romui.h"
#include "practice.h"
#include "romrules.h"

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

/* No modulo fallback for out-of-range poses, no cropped opaque tiles
 * and no empty frames except intentional pauses in multipart animations. */
static void check_objects(const u8 *rom) {
    const int blank[][2] = {{71, 5}, {81, 20}, {83, 12}, {85, 4}, {86, 2}, {87, 11},
                            {94, 7}, {95, 7}, {98, 16}, {116, 1}, {141, 3}};
    const int expected[][3] = {
        /* slot, distinct images, total opaque pixels */
        {54, 6, 2652},    {65, 6, 4800},    {77, 4, 11632},   {78, 8, 5911},
        {94, 10, 10593},  {95, 10, 10628},  {96, 8, 1042},    {98, 19, 6541},
        {116, 4, 2807},   {122, 16, 14816}, {123, 1, 73},     {129, 4, 13649}
    };
    int frames = 0;
    for (int slot = 50; slot <= 142; slot++) {
        SprBank b = {0};
        CHECK(rom_object_bank(&b, rom, slot));
        int distinct = 0, pixels = 0;
        for (int i = 0; i < b.numFrames; i++) {
            const SprFrame *f = &b.frames[i];
            const u8 *data = b.data + f->offset;
            int n = f->w * f->h, count = 0;
            for (int j = 0; j < n; j++) count += data[j] != 0;
            bool empty = false;
            for (size_t j = 0; j < sizeof blank / sizeof blank[0]; j++)
                if (slot == blank[j][0] && i == blank[j][1]) empty = true;
            CHECK((count == 0) == empty);
            int k = 0;
            while (k < i && memcmp(data, b.data + b.frames[k].offset, n)) k++;
            distinct += k == i;
            pixels += count;
            frames++;
        }
        for (size_t j = 0; j < sizeof expected / sizeof expected[0]; j++)
            if (slot == expected[j][0])
                CHECK(distinct == expected[j][1] && pixels == expected[j][2]);
        spr_free(&b);
    }
    CHECK(frames == 763);
}

static void check_events(int hero) {
    Practice p = {.snes = true};
    for (int level = 25; level <= 27; level++) {
        CHECK(practice_start(&w, level, 1, hero));
        int starts = 0, cheers = 0;
        bool carry = false, aim = false, thrown = false;
        for (int i = 0; i < 650; i++) {
            u16 keys = i % 20 < 11 ? IN_RUN : 0;
            if (i >= 300 && i < 344) keys |= IN_JUMP;
            bool ended = practice_step(&w, &p, keys, NULL);
            const Player *pl = world_player(&w);
            starts += !!(pl->sounds & SOUND(FX_START));
            cheers += !!(pl->sounds & SOUND(FX_CHEER));
            if (ended) break;
            if (level != 27 || w.drawPending) continue;
            bool held = false, meter = false, flying = false;
            for (int l = 0; l < DRAW_LISTS; l++)
                for (int j = 0; j < w.draw.n[l]; j++) {
                    const DrawCmd *d = &w.draw.c[l][j];
                    if (d->bank == 122) meter = true;
                    if (d->bank == 96 && d->key != d->y) held = true;
                    if (d->bank == 96 && d->key == d->y) flying = true;
                }
            if (pl->state == 1 && held) carry = true;
            if (pl->state == 6 && meter && held) aim = true;
            if (pl->state == 7) {
                CHECK(!held);
                if (flying) thrown = true;
            }
        }
        CHECK(starts == 1);
        if (level == 27) CHECK(carry && aim && thrown && cheers == 1);
    }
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

/* First unopposed contact on each road, compared with both PAL heroes. */
static void check_damage(int hero) {
    static const int normal[] = {5, 6, 8};
    for (int difficulty = 0; difficulty < 3; difficulty++) {
        for (int heavy = 0; heavy < 2; heavy++) {
            CHECK(practice_start(&w, heavy ? 10 : 0, difficulty, hero));
            Player *p = world_player(&w);
            Practice input = {.snes = true};
            CHECK(p->health == 40);
            for (int i = 0; i < 1400 && p->health == 40; i++)
                CHECK(!practice_step(&w, &input, IN_RIGHT | IN_RUN, NULL));
            CHECK(p->health == 40 - normal[difficulty] * (heavy + 1));
        }
    }
}

static void check_village_scroll(Framebuffer *f) {
    /* A 37px camera step must shift actual ground pixels the same amount.
     * Use a non-tile-aligned step and include the wrap at the map edge. */
    fb_clear(f, 0);
    render_parallax_layer(f, &w.lv, &w.lv.fg, false, 442, 32, -1);
    u32 start = screen_hash(f, 0, 164, f->w - 37, 36);
    u32 shifted = screen_hash(f, 37, 164, f->w - 37, 36);
    CHECK(start != shifted);
    fb_clear(f, 0);
    render_parallax_layer(f, &w.lv, &w.lv.fg, false, 479, 32, -1);
    CHECK(shifted == screen_hash(f, 0, 164, f->w - 37, 36));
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
    check_objects(a.rom);
    check_coins(&f);
    check_opening(&f);
    screens_title(&ui);
    screens_render(&ui, &f);
    CHECK(ui.bg.pixels && f.px[68 * 320 + 80]);
    screens_key(&ui, UI_DOWN);
    screens_key(&ui, UI_RIGHT);
    CHECK(ui.startLevel == 0);
    screens_key(&ui, UI_OK);
    CHECK(ui.screen == PASSWORD_ENTRY);
    CHECK(ui.faces[0] == 1 && ui.faces[1] == 0 && ui.faces[2] == 2 && ui.faces[3] == 4);
    screens_key(&ui, UI_BACK);
    CHECK(ui.screen == TITLE && ui.selection == 0);
    screens_key(&ui, UI_OK);
    CHECK(ui.screen == CHARACTER);
    screens_key(&ui, UI_RIGHT);
    CHECK(ui.character == 1 && screens_key(&ui, UI_OK) == UI_START);
    const ViewLayers layers = {.showBg = true, .showFg = true, .showMap = true, .showEntities = true};
    Practice p = {.snes = true};
    for (int hero = 0; hero < 2; hero++) {
        check_damage(hero);
        check_tally(&f, hero);
        check_clock(hero);
        check_events(hero);
        check_animations(hero);
        for (int i = 0; i < PRACTICE_COUNT; i++) {
            int level = practice_levels[i];
            CHECK(practice_start(&w, level, 1, hero));
            CHECK(w.game.level == level && world_player(&w)->character == hero);
            if (level == 0) {
                check_village_scroll(&f);
                /* The walkable ground must scroll one pixel per camera
                 * pixel. The four distant bands have distinct speeds. */
                for (int row = 0; row < 32; row++) {
                    CHECK(w.lv.fg.speed[row] == 0x100);
                    CHECK(w.lv.bg.speed[row] == (row < 10 ? 0x40 : row < 14 ? 0x64 : row < 30 ? 0x80 : 0x140));
                }
            }
            if (level == 3) CHECK(w.lv.bg.forceBlend == 1);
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

#include "screens.h"
#include "romui.h"
#include "romintro.h"
#include "practice.h"

/* Fixed menu sprite slots loaded by FUN_00417047. */
enum { LOGO = 2, GOLD, DARK, FACE, ACT_END, SCROLL, PEOPLE, DOG, LIGHT, LETTERS, NAMES, PLAYERS, TITLES,
       STAND_OBELIX, STAND_ASTERIX };

void screens_init(Screens *s, const World *w) {
    memset(s, 0, sizeof *s);
    s->assets = w->assets;
    s->tables = w->ent;
    s->base = w->basePal;
    s->difficulty = w->difficulty;
    s->character = w->game.character;
    fb_init(&s->page, 320, 200);
    if (rom_only(w->assets)) {
        s->language = w->game.language;
        rom_menu_init(s);
        return;
    }
    static const char *const files[] = {
        "INTROSPR.SPR", "SFONT2.SPR", "DARKFONT.SPR", "PASSFACE.SPR", "ACTEND.SPR",
        "SCROLL.SPR", "PEOPLE.SPR", "IDEFENDX.SPR", "LITEFONT.SPR", "MIDFONT.SPR",
        "NAMES.SPR", "PLAYERS.SPR", "TITLES.SPR", "OSTAND.SPR", "ASTAND.SPR"
    };
    for (int n = LOGO; n <= STAND_ASTERIX; n++)
        if (!spr_load(&s->banks[n], s->assets, files[n - LOGO])) logw("missing %s", files[n - LOGO]);
}

void screens_free(Screens *s) {
    for (int n = LOGO; n <= STAND_ASTERIX; n++) spr_free(&s->banks[n]);
    rom_intro_free(s);
    lbm_free(&s->bg);
    fb_free(&s->page);
}

static u32 ptr(const Screens *s, u32 va) { return (u32)exe_i32(s->tables, va); }
static u8 byte_at(const Screens *s, u32 va) { return exe_u8(s->tables, va); }

/* FUN_00415e04 / FUN_00420e51. An English four-face password is indexed
 * by the act just finished. It starts the following act. */
static u32 password(const Screens *s, int level) {
    if (rom_only(s->assets)) return 0;
    if (level < 1 || level > 20) return 0;
    return ptr(s, ptr(s, 0x4437dc) + 4u * (u32)level);
}

static void show(Screens *s, Screen screen) {
    s->screen = screen;
    s->age = 0;
    s->pageNo = 0;
    if (rom_only(s->assets)) return;
    lbm_free(&s->bg);
    const char *file = NULL;
    char name[32];
    switch (screen) {
    case TITLE: case CHARACTER: file = "INTRO2.LBM"; break;
    case PASSWORD_ENTRY: case PASSWORD_CARD: file = "PASSWORD.LBM"; break;
    case INTRO: file = "WINTRO.LBM"; break;
    case SOUVENIR:
        snprintf(name, sizeof name, "WEND%d.LBM", s->chapter / 4);
        file = name;
        break;
    case CAESAR: file = "CESAR.LBM"; break;
    case CREDITS: file = "BANQUET.LBM"; break;
    default: break;
    }
    if (file) {
        size_t size;
        u8 *data = assets_read(s->assets, file, &size);
        if (!data || !lbm_parse(data, size, &s->bg)) logw("cannot load %s", file);
        free(data);
    }
    for (int i = 0; i < 768; i++) {
        int idx = i / 3;
        u8 v = (s->bg.pixels && !(idx >= 10 && idx < 16) && !(idx >= 144 && idx < 246))
                   ? s->bg.cmap[i] >> 2 : s->base->pal6[i];
        s->palette[i] = (u8)((v << 2) | (v >> 4));
    }
    memset(s->palette, 0, 3);
}

void screens_startup(Screens *s) {
    if (rom_only(s->assets)) {
        s->language = 0;
        s->selection = s->startLevel = 0;
        show(s, ROM_LEGAL);
    } else screens_title(s);
}

void screens_play(Screens *s) { show(s, PLAY); }

void screens_title(Screens *s) {
    s->selection = s->startLevel = 0;
    show(s, TITLE);
}

static void show_password(Screens *s) {
    u32 code = password(s, s->chapter);
    for (int i = 0; i < 4; i++) s->faces[i] = byte_at(s, code + i);
    show(s, PASSWORD_CARD);
}

/* FUN_0041f710. Crossings, vaults, retries and event changes can skip the
 * tally. A bonus stage uses its parent act for the password and map. */
bool screens_after_level(Screens *s, const World *w, int time) {
    const Game *g = &w->game;
    s->character = w->game.character;
    const Player *p = w->game.character ? &w->ast : &w->player;
    s->score = p->score;
    s->chapter = g->returnLevel;
    if (g->gameOver) show(s, GAME_OVER);
    else if (g->endKind == 8) show(s, TIME_UP);
    else if (game_shows_tally(g)) {
        s->time = time;
        s->coins = p->coinBank;
        s->collected = p->coins;
        s->stars = p->stars;
        s->bonus = g->level > 0x1c;
        s->percent = w->lvEnt.totalCoins ? 100 * p->coins / w->lvEnt.totalCoins : 0;
        show(s, TALLY);
    } else if (g->endKind == 0 && s->chapter >= 4 && s->chapter <= 20 && s->chapter % 4 == 0)
        show(s, SOUVENIR);
    else return false;
    return true;
}

static UiResult advance(Screens *s) {
    switch (s->screen) {
    case ROM_LEGAL: show(s, ROM_PUBLISHER); break;
    case ROM_PUBLISHER: show(s, ROM_LANGUAGE); break;
    case ROM_LANGUAGE: show(s, ROM_STORY); break;
    case ROM_STORY: show(s, ROM_CHASE); break;
    case ROM_CHASE: show(s, TITLE); break;
    case TALLY: case SOUVENIR:
        if (s->chapter == 20) { show(s, CAESAR); break; }
        if (password(s, s->chapter)) { show_password(s); break; }
        if (s->chapter == 0 || s->screen == SOUVENIR) { show(s, INTRO); break; }
        goto resume;
    case PASSWORD_CARD:
        if (s->chapter % 4 == 0) { show(s, INTRO); break; }
        goto resume;
    case INTRO: case CAESAR:
        if (s->pageNo == 0) { s->pageNo++; s->age = 0; break; }
        if (s->screen == CAESAR) { show(s, THE_END); break; }
        goto resume;
    case GAME_OVER: case THE_END: show(s, CREDITS); break;
    case CREDITS: screens_title(s); break;
    case TIME_UP:
    resume:
        show(s, PLAY);
        return UI_RESUME;
    default: break;
    }
    return UI_STAY;
}

UiResult screens_key(Screens *s, UiKey key) {
    if (s->screen == ROM_LANGUAGE) {
        if (key == UI_UP || key == UI_LEFT) s->language = (s->language + 3) % 4;
        if (key == UI_DOWN || key == UI_RIGHT) s->language = (s->language + 1) % 4;
        if (key == UI_OK) return advance(s);
        if (key == UI_BACK) show(s, TITLE);
    } else if (s->screen == TITLE) {
        int count = rom_only(s->assets) ? 5 : 4;
        if (key == UI_BACK) return UI_QUIT;
        if (key == UI_UP) s->selection = (s->selection + count - 1) % count;
        if (key == UI_DOWN) s->selection = (s->selection + 1) % count;
        if (rom_only(s->assets) && s->selection == 1) {
            if (key == UI_LEFT || key == UI_RIGHT || key == UI_OK) {
                int i = practice_index(s->startLevel);
                s->startLevel = practice_levels[(i + (key==UI_LEFT?-1:1) + PRACTICE_COUNT)%PRACTICE_COUNT];
            }
            return UI_STAY;
        }
        if (s->selection == 2 && (key == UI_LEFT || key == UI_RIGHT || key == UI_OK))
            s->difficulty = (s->difficulty + (key == UI_LEFT ? 2 : 1)) % 3;
        if (key != UI_OK) return UI_STAY;
        if (s->selection == count - 1) return UI_QUIT;
        if (s->selection == 3) {
            s->selection = 0;
            show(s, ROM_LANGUAGE);
            return UI_STAY;
        }
        if (s->selection == 0) {
            if (!rom_only(s->assets)) s->startLevel = 0;
            show(s, CHARACTER);
        }
        if (s->selection == 1) {
            for (int i = 0; i < 4; i++) s->faces[i] = i & 1;
            s->slot = 0;
            s->invalid = false;
            show(s, PASSWORD_ENTRY);
        }
    } else if (s->screen == CHARACTER) {
        if (key == UI_BACK) show(s, s->startLevel && !rom_only(s->assets) ? PASSWORD_ENTRY : TITLE);
        else if (key == UI_OK) {
            show(s, PLAY);
            return UI_START;
        } else s->character ^= 1;
    } else if (s->screen == PASSWORD_ENTRY) {
        s->invalid = false;
        if (key == UI_BACK) screens_title(s);
        if (key == UI_LEFT) s->slot = (s->slot + 3) % 4;
        if (key == UI_RIGHT) s->slot = (s->slot + 1) % 4;
        if (key == UI_UP || key == UI_DOWN)
            s->faces[s->slot] = (u8)((s->faces[s->slot] + (key == UI_UP ? 1 : 5)) % 6);
        if (key == UI_OK) {
            for (int i = 1; i < 20; i++) {
                u32 code = password(s, i);
                if (!code) continue;
                int k = 0;
                while (k < 4 && s->faces[k] == byte_at(s, code + k)) k++;
                if (k == 4) {
                    s->startLevel = i + 1;
                    show(s, CHARACTER);
                    return UI_STAY;
                }
            }
            s->invalid = true;
        }
    } else if (key == UI_OK || key == UI_BACK) {
        if (key == UI_BACK && s->screen == CREDITS) screens_title(s);
        else return advance(s);
    }
    return UI_STAY;
}

UiResult screens_tick(Screens *s) {
    s->age++;
    int timeout = 0;
    switch (s->screen) {
    case ROM_LEGAL: timeout = 600; break;
    case ROM_PUBLISHER: timeout = 240; break;
    case ROM_STORY: timeout = rom_story_ticks(s); break;
    case ROM_CHASE: timeout = 2640; break;
    case TALLY:
        timeout = rom_only(s->assets) ? 240 + 5 * (s->time + s->collected + s->stars) : 180 + 2 * s->time;
        break;
    case GAME_OVER: case THE_END: case TIME_UP: timeout = 440; break;
    case INTRO: case SOUVENIR: timeout = 700; break;
    case CAESAR: timeout = 420; break;
    case PASSWORD_CARD: timeout = 600; break;
    case CREDITS: timeout = 3600; break;
    default: break;
    }
    if (timeout && s->age >= (u32)timeout) return advance(s);
    return UI_STAY;
}

/* FUN_00409db0 uses top-left coordinates on these full-screen pages. */
static void stamp(Screens *s, int slot, int n, int x, int y) {
    const SprBank *b = &s->banks[slot];
    if (n < 0 || n >= b->numFrames) return;
    const SprFrame *f = &b->frames[n];
    spr_draw(&s->page, b, n, x + f->w / 2, y + f->h, false, false);
}

/* 4171b7: one pixel of space after each variable-width glyph. */
static int advance_x(const Screens *s, int slot, int c) {
    const SprBank *b = &s->banks[slot];
    return c < 32 || c - 32 >= b->numFrames ? 0 : b->frames[c - 32].w + 1;
}

static void text(Screens *s, int slot, int x, int y, const char *str) {
    if (x < 0) {
        int width = 0;
        for (const char *c = str; *c; c++) width += advance_x(s, slot, (u8)*c);
        x = 160 - width / 2;
    }
    for (; *str; str++) {
        stamp(s, slot, (u8)*str - 32, x, y);
        x += advance_x(s, slot, (u8)*str);
    }
}

static void digits(Screens *s, int x, int y, int value, int n) {
    char buf[7] = {0};
    for (; n > 0; value /= 10) buf[--n] = (char)('0' + value % 10);
    text(s, GOLD, x, y, buf);
}

static void title(Screens *s) {
    stamp(s, LOGO, 6, 117, 5);
    stamp(s, LOGO, 7, 155, 31);
    for (int i = 0; i < 6; i++) stamp(s, LOGO, i, 60 + i * 27, 44);
    if (s->screen == CHARACTER) {
        text(s, GOLD, -1, 84, "CHOOSE YOUR PLAYER");
        for (int i = 0; i < 2; i++) {
            int x = 96 + 128 * i;
            spr_draw(&s->page, &s->banks[STAND_OBELIX + i], 0, x, 161, i == 1, false);
            stamp(s, LOGO, 16 + i, x - 48, 167);
        }
        stamp(s, LOGO, 11 + (int)(s->age / 9 % 3), 42 + s->character * 128, 132);
        return;
    }
    stamp(s, PLAYERS, 1, 96, 95);
    stamp(s, PLAYERS, 13, 91, 115);
    static const char *const options[] = {"EASY", "MEDIUM", "HARD"};
    char label[32];
    snprintf(label, sizeof label, "DIFFICULTY  %s", options[s->difficulty]);
    text(s, GOLD, -1, 139, label);
    text(s, GOLD, -1, 160, "EXIT");
    int y = 97 + s->selection * 21;
    stamp(s, LOGO, 11 + (int)(s->age / 9 % 3), 54, y - 16);
}

static void password_screen(Screens *s) {
    stamp(s, TITLES, 1, 60, 45);
    for (int i = 0; i < 4; i++) stamp(s, FACE, s->faces[i], 60 + 50 * i, 110);
    if (s->screen == PASSWORD_ENTRY) {
        stamp(s, FACE, 6, 60 + 50 * s->slot, 110);
        text(s, GOLD, -1, 78, "ARROWS TO CHOOSE");
        text(s, GOLD, -1, 166, s->invalid ? "INVALID PASSWORD" : "ENTER TO START");
    } else {
        u32 label = ptr(s, password(s, s->chapter) + 4);
        char name[16] = {0};
        for (int i = 0; i < 15; i++) name[i] = (char)byte_at(s, label + i);
        text(s, GOLD, 98, 160, name);
    }
}

static void tally(Screens *s) {
    /* 4207fd, 42044f. Reconstruct the countdown for display only. */
    int left = s->time - (int)s->age / 2;
    if (left < 0) left = 0;
    stamp(s, ACT_END, (s->bonus ? 8 : 0) + s->character, 100, 10);
    stamp(s, ACT_END, 11, 100, s->bonus ? 44 : 49);
    stamp(s, ACT_END, 3, s->bonus ? 82 : 74, s->bonus ? 83 : 108);
    digits(s, 173, s->bonus ? 43 : 48, left, 2);
    digits(s, 173, s->bonus ? 59 : 64, s->coins, 2);
    if (s->bonus) {
        stamp(s, ACT_END, 17, 141, 72);
        digits(s, s->percent >= 100 ? 94 : 102, 73, s->percent, s->percent >= 100 ? 3 : 2);
    } else digits(s, 173, 84, s->stars, 2);
    digits(s, 153, s->bonus ? 87 : 112, s->score - 50 * left, 6);
}

/* 420d88: open the parchment from the centre. Two decorative rows
 * enclose five rows of 24 glyphs, read from the game's language tables. */
static void story(Screens *s) {
    u32 chapter = (u32)s->chapter, lines;
    if (s->screen == SOUVENIR) lines = ptr(s, ptr(s, 0x44411e) + chapter);
    else if (s->screen == CAESAR) lines = ptr(s, s->pageNo ? 0x443fe6 : 0x443fce);
    else {
        u32 pos = 0x4436c0 + chapter * 4;
        stamp(s, PEOPLE, (int)ptr(s, 0x443714 + chapter), exe_u16(s->tables, 0x44372c + chapter),
              exe_u16(s->tables, 0x44372e + chapter));
        stamp(s, NAMES, (int)ptr(s, pos + 12), (int)ptr(s, pos), (int)ptr(s, pos + 4));
        lines = ptr(s, ptr(s, s->pageNo ? 0x444016 : 0x443ffe) + chapter);
    }
    int extent = s->pageNo || s->age >= 48 ? 96 : (int)s->age * 2;
    int half = (extent + 7) / 8;
    for (int i = 12 - half; i < 12 + half; i++) {
        int x = 64 + i * 8;
        stamp(s, SCROLL, byte_at(s, 0x443618 + i) - 32, x, 129);
        for (int j = 0; j < 5; j++) stamp(s, SCROLL, byte_at(s, lines + j * 24 + i) - 32, x, 137 + j * 8);
        stamp(s, SCROLL, byte_at(s, 0x4436a8 + i) - 32, x, 177);
    }
    stamp(s, SCROLL, 71, 152 - extent, 121);
    stamp(s, SCROLL, 72, 160 + extent, 121);
}

/* FUN_0041fc0e: staggered bouncing letters from the EXE's tables. */
static void end_title(Screens *s) {
    u32 line = ptr(s, s->screen == THE_END ? 0x4442b8 : s->screen == GAME_OVER ? 0x4442d0 : 0x4442e8);
    for (int i = 0; i < 13; i++, line += 12) {
        int frame = (int)ptr(s, line);
        if (frame == -1) break;
        u32 pos = ptr(s, line + 8) + s->age / 2;
        int y = 60 - byte_at(s, 0x444ae8 + (pos < 196 ? pos : 195));
        stamp(s, LETTERS, frame, (int)ptr(s, line + 4), y);
    }
    if (s->screen != TIME_UP) {
        stamp(s, ACT_END, 3, 92, 101);
        digits(s, 161, 105, s->score, 6);
    }
}

static void credits(Screens *s) {
    stamp(s, DOG, byte_at(s, 0x4441f2 + (s->age * 2 / 11) % 29), 118, 138);
    u32 p = ptr(s, 0x43d784);
    int x = 50, y = -10 - (int)s->age / 4, bank = GOLD;
    for (int i = 0; i < 2048 && y < 200; i++) {
        u8 c = byte_at(s, p + i);
        if (c == 0xff) break;
        if (c == 0 || c == 0xfe) { x = 50; y += 10; bank = GOLD; }
        else if (c == 2) bank = LIGHT;
        else { if (y >= -8) stamp(s, bank, c - 32, x, y); x += advance_x(s, bank, c); }
    }
}

void screens_render(Screens *s, Framebuffer *fb) {
    fb_clear(&s->page, 0);
    if (s->bg.pixels) render_indexed_image(&s->page, s->bg.pixels, s->bg.width, s->bg.height);
    if (rom_only(s->assets)) rom_menu_draw(s);
    else switch (s->screen) {
    case TITLE: case CHARACTER: title(s); break;
    case PASSWORD_ENTRY: case PASSWORD_CARD: password_screen(s); break;
    case TALLY: tally(s); break;
    case INTRO: case SOUVENIR: case CAESAR: story(s); break;
    case GAME_OVER: case TIME_UP: case THE_END: end_title(s); break;
    case CREDITS: credits(s); break;
    default: return;
    }
    int dx = (fb->w - 320) / 2, dy = (fb->h - 200) / 2;
    int width = fb->w < 320 ? fb->w : 320;
    fb_clear(fb, 0);
    for (int y = 0; y < 200; y++) {
        if (y + dy < 0 || y + dy >= fb->h) continue;
        memcpy(fb->px + (y + dy) * fb->w + (dx > 0 ? dx : 0),
               s->page.px + y * 320 + (dx < 0 ? -dx : 0), (size_t)width);
    }
}

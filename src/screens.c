#include "screens.h"
#include "romui.h"
#include "romintro.h"
#include "pcintro.h"
#include "dosclock.h"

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
    s->language = w->game.language;
    if (rom_only(w->assets)) {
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
    pc_chase_free(s);
    lbm_free(&s->bg);
    fb_free(&s->page);
}

static u32 ptr(const Screens *s, u32 va) { return (u32)exe_i32(s->tables, va); }
static u8 byte_at(const Screens *s, u32 va) { return exe_u8(s->tables, va); }

static u32 localized(const Screens *s, u32 table) {
    return ptr(s, table + 4u * (u32)s->language);
}

/* FUN_00415e04 / FUN_00420e51. A four-face password is indexed
 * by the act just finished. It starts the following act. */
static u32 password(const Screens *s, int level) {
    if (level < 1 || level > 20) return 0;
    if (rom_only(s->assets)) {
        /* Four chapter passwords. After the four portrait bytes, the
         * cartridge stores the destination as a one-based stage number. */
        for (u32 a = 0xec71; a < 0xec91; a += 8)
            if (s->assets->rom[a + 4] == level + 2) return a;
        return 0;
    }
    return ptr(s, localized(s, 0x4437d8) + 4u * (u32)level);
}

/* DOS advances the 6-bit palette by one step per timer interrupt.
 * Recompute from the source so stepping or rendering twice never compounds a fade. */
static void pc_palette(Screens *s, int in, int out) {
    /* Fade in caps the DAC value. Fade out subtracts from every channel,
     * so dark map colours vanish sooner than the bright lettering. */
    if (in < 0) in = 0;
    int subtract = out < 63 ? 63 - out : 0;
    bool still = s->screen == PC_LEGAL || s->screen == PC_PUBLISHER;
    for (int i = 0; i < 768; i++) {
        int idx = i / 3;
        bool sprite = (idx >= 10 && idx < 16) || (idx >= 144 && idx < 246);
        int v = s->bg.pixels && (still || !sprite) ? s->bg.cmap[i] >> 2 : s->base->pal6[i];
        if (v > in) v = in;
        v = v > subtract ? v - subtract : 0;
        s->palette[i] = (u8)((v << 2) | (v >> 4));
    }
    memset(s->palette, 0, 3);
}

enum { PC_FLAG_TICKS = 1620, PC_CONFIRM_TICKS = 86 };

static int opening_duration(const Screens *s, Screen screen) {
    switch (screen) {
    case PC_LEGAL: return 528;
    case PC_PUBLISHER: return 534;
    case PC_LANGUAGE: return PC_FLAG_TICKS;
    case PC_CHASE: return PC_CHASE_TICKS;
    case PC_STORY: {
        u32 start = localized(s, 0x4343c3);
        int lines = 0;
        for (int i = 0; i < 1024; i++) {
            u8 c = byte_at(s, start + i);
            if (c == 0xff) break;
            if (!c) lines++;
        }
        /* The text contains its own 21-line lead-in. Each new line
         * consumes 70 IRQs, followed by fade-out and the song change. */
        if (lines <= 21) return 1;
        int ticks = (lines - 21) * 70 + 127 + 30;
        return (int)(((uint64_t)ticks * DOS_PIT_DIVISOR * 60 + DOS_PIT_HZ - 1) / DOS_PIT_HZ);
    }
    default: return 0;
    }
}

static void opening_palette(Screens *s) {
    int in = (int)s->age, out = s->openingDuration - in;
    if (s->screen == PC_CHASE) {
        in -= PC_FOREST_START;
        out = 63; /* The forest stays visible behind the title. */
    } else if (s->screen == PC_STORY) {
        out -= 31; /* Allow for the change to INTRO2 after fading the map. */
    } else if (s->screen == PC_LEGAL) {
        in -= 2;
        out -= 2;
    } else {
        in--;
        out -= s->screen == PC_PUBLISHER ? 8 : 4;
    }
    pc_palette(s, in, out);
}

static void show(Screens *s, Screen screen) {
    s->animateTitle = s->screen == PC_CHASE && screen == TITLE;
    s->flagConfirmed = false;
    s->openingDuration = opening_duration(s, screen);
    s->screen = screen;
    s->age = 0;
    s->pageNo = 0;
    if (rom_only(s->assets)) return;
    lbm_free(&s->bg);
    pc_chase_free(s);
    const char *file = NULL;
    char name[32];
    switch (screen) {
    case PC_LEGAL: file = "COPYRITE.LBM"; break;
    case PC_PUBLISHER: file = "TATOU.LBM"; break;
    case PC_LANGUAGE: file = "FLAGS.LBM"; break;
    case PC_STORY: file = "INTRO1.LBM"; break;
    case PC_CHASE: pc_chase_init(s); file = "INTRO2.LBM"; break;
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
    pc_palette(s, 63, 63);
}

void screens_startup(Screens *s) {
    if (rom_only(s->assets)) {
        s->language = 0;
        s->selection = s->startLevel = 0;
        show(s, ROM_LEGAL);
    } else {
        s->selection = s->startLevel = 0;
        show(s, PC_LEGAL);
    }
}

void screens_play(Screens *s) { show(s, PLAY); }

void screens_title(Screens *s) {
    s->selection = s->startLevel = 0;
    show(s, TITLE);
}

static u8 portrait(const Screens *s, u32 address) {
    return rom_only(s->assets) ? s->assets->rom[address] : byte_at(s, address);
}

static void show_password(Screens *s) {
    u32 code = password(s, s->chapter);
    for (int i = 0; i < 4; i++) s->faces[i] = portrait(s, code + i);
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
    if (g->endKind == 8 && (!g->gameOver || rom_only(s->assets))) {
        show(s, TIME_UP);
        s->finalTimeout = g->gameOver;
    } else if (g->gameOver) show(s, GAME_OVER);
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
    case PC_LEGAL: show(s, PC_PUBLISHER); break;
    case PC_PUBLISHER: show(s, PC_LANGUAGE); break;
    case PC_LANGUAGE: show(s, PC_STORY); break;
    case PC_STORY: show(s, PC_CHASE); break;
    case PC_CHASE: screens_title(s); break;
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
    case PASSWORD_ENTRY: screens_title(s); break;
    case PASSWORD_CARD:
        if (s->chapter % 4 == 0) { show(s, INTRO); break; }
        goto resume;
    case INTRO: case CAESAR:
        if (s->pageNo == 0) { s->pageNo++; s->age = 0; break; }
        if (s->screen == CAESAR) { show(s, THE_END); break; }
        goto resume;
    case GAME_OVER:
        if (rom_only(s->assets)) screens_startup(s);
        else show(s, CREDITS);
        break;
    case THE_END: show(s, CREDITS); break;
    case CREDITS: screens_title(s); break;
    case TIME_UP:
        if (s->finalTimeout) { show(s, GAME_OVER); break; }
    resume:
        show(s, PLAY);
        return UI_RESUME;
    default: break;
    }
    return UI_STAY;
}

UiResult screens_key(Screens *s, UiKey key) {
    if (s->screen == PC_LANGUAGE) {
        if (key == UI_BACK) { screens_title(s); return UI_STAY; }
        if (s->flagConfirmed) return key == UI_OK ? advance(s) : UI_STAY;
        int column = s->language / 3, row = s->language % 3;
        if (key == UI_UP) row = (row + 2) % 3;
        if (key == UI_DOWN) row = (row + 1) % 3;
        if (key == UI_LEFT || key == UI_RIGHT) column = key == UI_RIGHT;
        s->language = column * 3 + row;
        if (key == UI_OK) {
            s->flagConfirmed = true;
            s->age = PC_FLAG_TICKS - PC_CONFIRM_TICKS;
        }
    } else if (s->screen == ROM_LANGUAGE) {
        if (key == UI_UP || key == UI_LEFT) s->language = (s->language + 3) % 4;
        if (key == UI_DOWN || key == UI_RIGHT) s->language = (s->language + 1) % 4;
        if (key == UI_OK) return advance(s);
        if (key == UI_BACK) show(s, TITLE);
    } else if (s->screen == TITLE) {
        bool cart = rom_only(s->assets);
        int count = cart ? 5 : 4;
        if (key == UI_BACK) return UI_QUIT;
        if (key == UI_UP) s->selection = (s->selection + count - 1) % count;
        if (key == UI_DOWN) s->selection = (s->selection + 1) % count;
        if (s->selection == 2 && (key == UI_LEFT || key == UI_RIGHT || key == UI_OK)) {
            s->difficulty = (s->difficulty + (key == UI_LEFT ? 2 : 1)) % 3;
            return UI_STAY;
        }
        if (key != UI_OK) return UI_STAY;
        if (s->selection == count - 1) return UI_QUIT;
        if (cart && s->selection == 3) {
            s->selection = 0;
            show(s, ROM_LANGUAGE);
            return UI_STAY;
        }
        if (s->selection == 0) {
            s->startLevel = 0;
            show(s, CHARACTER);
        }
        if (s->selection == 1) {
            static const u8 initial[4] = {1, 0, 2, 4};
            for (int i = 0; i < 4; i++) s->faces[i] = cart ? initial[i] : i & 1;
            s->slot = 0;
            s->invalid = false;
            show(s, PASSWORD_ENTRY);
        }
    } else if (s->screen == CHARACTER) {
        if (key == UI_BACK) show(s, s->startLevel ? PASSWORD_ENTRY : TITLE);
        else if (key == UI_OK) {
            show(s, PLAY);
            return UI_START;
        } else s->character ^= 1;
    } else if (s->screen == PASSWORD_ENTRY) {
        s->invalid = false;
        if (key == UI_BACK) screens_title(s);
        if (key == UI_LEFT) s->slot = (s->slot + 3) % 4;
        if (key == UI_RIGHT) s->slot = (s->slot + 1) % 4;
        if (key == UI_UP || key == UI_DOWN) {
            bool increment = (key == UI_UP) != rom_only(s->assets);
            s->faces[s->slot] = (u8)((s->faces[s->slot] + (increment ? 1 : 5)) % 6);
        }
        if (key == UI_OK) {
            for (int i = 1; i < 20; i++) {
                u32 code = password(s, i);
                if (!code) continue;
                int k = 0;
                while (k < 4 && s->faces[k] == portrait(s, code + k)) k++;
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
        else if (s->screen == PC_STORY) {
            show(s, PC_CHASE);
            s->age = PC_FOREST_START; /* Skip the black lead-in on manual advance. */
        } else return advance(s);
    }
    return UI_STAY;
}

UiResult screens_tick(Screens *s) {
    s->age++;
    int timeout = s->openingDuration;
    switch (s->screen) {
    case ROM_LEGAL: timeout = 600; break;
    case ROM_PUBLISHER: timeout = 240; break;
    case ROM_STORY: timeout = rom_story_ticks(s); break;
    case ROM_CHASE: timeout = 2640; break;
    case TALLY:
        timeout = rom_only(s->assets) ? 240 + 5 * (s->time + s->collected + s->stars) : 180 + 2 * s->time;
        break;
    case PASSWORD_ENTRY: timeout = rom_only(s->assets) ? 1800 : 0; break;
    case GAME_OVER: case TIME_UP: timeout = rom_only(s->assets) ? 0 : 440; break;
    case THE_END: timeout = 440; break;
    case INTRO: case SOUVENIR: timeout = 700; break;
    case CAESAR: timeout = 420; break;
    case PASSWORD_CARD: timeout = rom_only(s->assets) ? 7200 : 600; break;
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

static void opening_scroll(Screens *s) {
    u32 start = localized(s, 0x4343c3);
    int elapsed = (int)dos_interrupts(s->age) - 63;
    int x = 70, line = 0, scroll = elapsed > 0 ? elapsed / 7 : 0;
    for (int i = 0; i < 1024; i++) {
        u8 c = byte_at(s, start + i);
        if (c == 0xff) break;
        if (!c) {
            line++;
            x = 70;
        } else {
            int y = line * 10 - 10 - scroll;
            if (y > -12 && y < 200) stamp(s, GOLD, c - 32, x, y);
            x += advance_x(s, GOLD, c);
        }
    }
}

static void digits(Screens *s, int x, int y, int value, int n) {
    char buf[7] = {0};
    for (; n > 0; value /= 10) buf[--n] = (char)('0' + value % 10);
    text(s, GOLD, x, y, buf);
}

static void title(Screens *s) {
    static const char *const labels[6][6] = {
        {"CHOISIS TON JOUEUR", "DIFFICULTE", "FACILE", "MOYEN", "DIFFICILE", "QUITTER"},
        {"CHOOSE YOUR PLAYER", "DIFFICULTY", "EASY", "MEDIUM", "HARD", "EXIT"},
        {"SPIELER WAHLEN", "SCHWIERIGKEIT", "LEICHT", "MITTEL", "SCHWER", "ENDE"},
        {"ELIGE TU JUGADOR", "DIFICULTAD", "FACIL", "MEDIA", "DIFICIL", "SALIR"},
        {"ESCOLHA SEU JOGADOR", "DIFICULDADE", "FACIL", "MEDIA", "DIFICIL", "SAIR"},
        {"SCEGLI IL GIOCATORE", "DIFFICOLTA", "FACILE", "MEDIA", "DIFFICILE", "ESCI"}
    };
    const char *const *words = labels[s->language];
    /* The small word slides in, then six individual letters drop and bounce. */
    int step = s->animateTitle && s->age < 80 ? (int)s->age / 2 : 40;
    static const int xPos[] = {58, 92, 123, 149, 168, 197};
    static const int bounce[] = {0, 3, 5, 7, 8, 7, 6, 4, 2};
    for (int i = 0; i < 6; i++) {
        int d = step - 21 - i;
        int lift = d < 0 ? -10 * d : d < 9 ? bounce[d] : 0;
        stamp(s, LOGO, i, xPos[i], 40 - lift);
    }
    int xLogo = step <= 11 ? -53 + 10 * step : step <= 20 ? 57 + 5 * (step - 11)
                           : step < 27 ? 105 + 2 * (step - 21) : 117;
    stamp(s, LOGO, 6, xLogo, 5);
    stamp(s, LOGO, 7, 154, 31);
    if (s->screen == CHARACTER) {
        text(s, GOLD, -1, 84, words[0]);
        for (int i = 0; i < 2; i++) {
            int x = 96 + 128 * i;
            spr_draw(&s->page, &s->banks[STAND_OBELIX + i], 0, x, 161, i == 1, false);
            stamp(s, LOGO, 16 + i, x - 48, 167);
        }
        stamp(s, LOGO, 11 + (int)(s->age / 9 % 3), 42 + s->character * 128, 132);
        return;
    }
    for (int i = 0; i < 2; i++) {
        int frame = i * 12 + s->language;
        const SprBank *b = &s->banks[PLAYERS];
        if (frame < b->numFrames) stamp(s, PLAYERS, frame, 160 - b->frames[frame].w / 2, 95 + i * 20);
    }
    char label[32];
    snprintf(label, sizeof label, "%s  %s", words[1], words[2 + s->difficulty]);
    text(s, GOLD, -1, 139, label);
    text(s, GOLD, -1, 160, words[5]);
    int y = 97 + s->selection * 21;
    stamp(s, LOGO, 11 + (int)(s->age / 9 % 3), 54, y - 16);
}

static void password_screen(Screens *s) {
    stamp(s, TITLES, s->language, 60, 45);
    for (int i = 0; i < 4; i++) stamp(s, FACE, s->faces[i], 60 + 50 * i, 110);
    if (s->screen == PASSWORD_ENTRY) {
        stamp(s, FACE, 6, 60 + 50 * s->slot, 110);
        static const char *const prompts[6][3] = {
            {"FLECHES POUR CHOISIR", "MOT DE PASSE INCORRECT", "ENTREE POUR JOUER"},
            {"ARROWS TO CHOOSE", "INVALID PASSWORD", "ENTER TO START"},
            {"MIT PFEILEN WAHLEN", "FALSCHES PASSWORT", "ENTER ZUM START"},
            {"ELIGE CON LAS FLECHAS", "CLAVE INCORRECTA", "ENTER PARA JUGAR"},
            {"ESCOLHA COM AS SETAS", "SENHA INCORRETA", "ENTER PARA JOGAR"},
            {"SCEGLI CON LE FRECCE", "PAROLA ERRATA", "INVIO PER GIOCARE"}
        };
        text(s, GOLD, -1, 78, prompts[s->language][0]);
        text(s, GOLD, -1, 166, prompts[s->language][s->invalid ? 1 : 2]);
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
    if (s->screen == SOUVENIR) lines = ptr(s, localized(s, 0x44411a) + chapter);
    else if (s->screen == CAESAR) lines = localized(s, s->pageNo ? 0x443fe2 : 0x443fca);
    else {
        u32 pos = 0x4436c0 + chapter * 4;
        stamp(s, PEOPLE, (int)ptr(s, 0x443714 + chapter), exe_u16(s->tables, 0x44372c + chapter),
              exe_u16(s->tables, 0x44372e + chapter));
        stamp(s, NAMES, (int)ptr(s, pos + 12), (int)ptr(s, pos), (int)ptr(s, pos + 4));
        lines = ptr(s, localized(s, s->pageNo ? 0x444012 : 0x443ffa) + chapter);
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
    u32 line = localized(s, s->screen == THE_END ? 0x4442b4 : s->screen == GAME_OVER ? 0x4442cc : 0x4442e4);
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
    u32 p = localized(s, 0x43d780);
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
    if (s->openingDuration) opening_palette(s);
    if (s->bg.pixels) render_indexed_image(&s->page, s->bg.pixels, s->bg.width, s->bg.height);
    if (rom_only(s->assets)) rom_menu_draw(s);
    else switch (s->screen) {
    case PC_LEGAL: case PC_PUBLISHER: break;
    case PC_LANGUAGE: {
        u32 offset = (u32)s->language * 4;
        bool confirm = s->flagConfirmed && s->age < PC_FLAG_TICKS - PC_CONFIRM_TICKS + 5;
        spr_draw(&s->page, &s->banks[LOGO], confirm ? 12 : 11,
                 exe_i32(s->tables, 0x4342f6 + offset), exe_i32(s->tables, 0x43430e + offset),
                 exe_i32(s->tables, 0x434326 + offset) != 0, false);
        break;
    }
    case PC_STORY: opening_scroll(s); break;
    case PC_CHASE: pc_chase_draw(s); break;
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

#include "romui.h"
#include "romrules.h"
#include "romintro.h"
#include "practice.h"

/* Standalone cartridge presentation. Use the same indexed layers as play,
 * leaving the tile and OBJ colour ranges alone. */
enum { INK = 1, BLUE, CREAM, GOLD, GREEN, RED, SLATE };
static void box(Framebuffer *f, int x, int y, int w, int h, u8 c) {
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > f->w) w = f->w - x;
    if (y + h > f->h) h = f->h - y;
    if (w > 0)
        for (int j = 0; j < h; j++)
            memset(f->px + (y + j) * f->w + x, c, w);
}
static void panel(Framebuffer *f, int x, int y, int w, int h) {
    box(f, x + 1, y + 2, w, h, INK);
    box(f, x, y, w, h, GOLD);
    box(f, x + 1, y + 1, w - 2, h - 2, INK);
    box(f, x + 3, y + 3, w - 6, h - 6, BLUE);
}
static void caption(Framebuffer *f, int cx, int y, int size, u8 color, const char *s) {
    static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789&-+<>./%:";
    static const u8 rows[][7] = {{14, 17, 17, 31, 17, 17, 17},
                                 {30, 17, 17, 30, 17, 17, 30},
                                 {15, 16, 16, 16, 16, 16, 15},
                                 {30, 17, 17, 17, 17, 17, 30},
                                 {31, 16, 16, 30, 16, 16, 31},
                                 {31, 16, 16, 30, 16, 16, 16},
                                 {15, 16, 16, 23, 17, 17, 15},
                                 {17, 17, 17, 31, 17, 17, 17},
                                 {14, 4, 4, 4, 4, 4, 14},
                                 {7, 2, 2, 2, 2, 18, 12},
                                 {17, 18, 20, 24, 20, 18, 17},
                                 {16, 16, 16, 16, 16, 16, 31},
                                 {17, 27, 21, 21, 17, 17, 17},
                                 {17, 25, 25, 21, 19, 19, 17},
                                 {14, 17, 17, 17, 17, 17, 14},
                                 {30, 17, 17, 30, 16, 16, 16},
                                 {14, 17, 17, 17, 21, 18, 13},
                                 {30, 17, 17, 30, 20, 18, 17},
                                 {15, 16, 16, 14, 1, 1, 30},
                                 {31, 4, 4, 4, 4, 4, 4},
                                 {17, 17, 17, 17, 17, 17, 14},
                                 {17, 17, 17, 17, 17, 10, 4},
                                 {17, 17, 17, 21, 21, 21, 10},
                                 {17, 17, 10, 4, 10, 17, 17},
                                 {17, 17, 10, 4, 4, 4, 4},
                                 {31, 1, 2, 4, 8, 16, 31},
                                 {14, 17, 19, 21, 25, 17, 14},
                                 {4, 12, 4, 4, 4, 4, 14},
                                 {14, 17, 1, 2, 4, 8, 31},
                                 {30, 1, 1, 14, 1, 1, 30},
                                 {2, 6, 10, 18, 31, 2, 2},
                                 {31, 16, 16, 30, 1, 1, 30},
                                 {14, 16, 16, 30, 17, 17, 14},
                                 {31, 1, 2, 4, 8, 8, 8},
                                 {14, 17, 17, 14, 17, 17, 14},
                                 {14, 17, 17, 15, 1, 1, 14},
                                 {12, 18, 20, 8, 21, 18, 13},
                                 {0, 0, 0, 31},
                                 {0, 4, 4, 31, 4, 4},
                                 {2, 4, 8, 16, 8, 4, 2},
                                 {8, 4, 2, 1, 2, 4, 8},
                                 {0, 0, 0, 0, 0, 6, 6},
                                 {1, 1, 2, 4, 8, 16, 16},
                                 {25, 25, 2, 4, 8, 19, 19},
                                 {0, 4, 4, 0, 4, 4}};
    int x = cx - ((int)strlen(s) * 6 - 1) * size / 2;
    for (; *s; s++, x += size * 6) {
        const char *k = strchr(keys, *s);
        if (!k) continue;
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (rows[k - keys][j] & (16 >> i)) box(f, x + i * size, y + j * size, size, size, color);
    }
}
void rom_menu_init(Screens *s) {
    for (int i = 0; i < 2; i++)
        rom_hero_bank(&s->banks[15 + i], s->assets->rom, i, 0);
    Level lv = {0};
    if (!level_load(&lv, s->assets, "VILLAGE", s->base)) return;
    Framebuffer *f = &s->page;
    int y = lv.heightPx - f->h, x = 1060 - (f->w - 256) / 2;
    fb_clear(f, 0);
    for (int pass = 0; pass < 2; pass++) {
        render_parallax_layer(f, &lv, &lv.bg, true, x, y, pass);
        render_parallax_layer(f, &lv, &lv.fg, false, x, y, pass);
        render_map_layer(f, &lv, x, y, pass);
    }
    s->bg.width = f->w;
    s->bg.height = f->h;
    s->bg.pixels = xmalloc(f->w * f->h);
    memcpy(s->bg.pixels, f->px, f->w * f->h);
    memcpy(s->bg.cmap, lv.palette, 768);
    memcpy(s->palette, lv.palette, 768);
    rom_intro_init(s);
    level_free(&lv);
}
void rom_menu_draw(Screens *s) {
    Framebuffer *f = &s->page;
    memcpy(s->palette, s->bg.cmap, 768);
    if (rom_intro_draw(s)) return;
    char line[52];
    const char *title = "", *sub = "";
    static const char *const words[][5] = {{"TEMPS ECOULE", "PARTIE FINIE", "FIN", "SCORE", "CONTINUER"},
                                           {"TIME UP", "GAME OVER", "THE END", "SCORE", "CONTINUE"},
                                           {"ZEIT VORBEI", "SPIEL VORBEI", "ENDE", "PUNKTE", "WEITER"},
                                           {"SIN TIEMPO", "FIN DEL JUEGO", "FIN", "PUNTOS", "CONTINUAR"}};
    const char *const *l = words[s->language];
    switch (s->screen) {
    case TIME_UP: title = l[0]; break;
    case GAME_OVER: title = l[1]; break;
    case THE_END: title = l[2]; break;
    case CREDITS:
        title = "ASTERIX & OBELIX";
        sub = "EAST POINT / INFOGRAMES   1996";
        break;
    default: break;
    }
    panel(f, 34, 52, 252, 95);
    caption(f, 160, 66, 2, GOLD, title);
    caption(f, 160, 93, 1, CREAM, sub ? sub : "");
    snprintf(line, sizeof line, "%s  %06d", l[3], s->score);
    caption(f, 160, 112, 1, GREEN, line);
    caption(f, 160, 130, 1, GOLD, l[4]);
}
static void hud_tile(Framebuffer *f, const u8 *tiles, int tile, int x, int y, bool mirror) {
    for (int j = 0; j < 8; j++) {
        if ((unsigned)(y + j) >= (unsigned)f->h) continue;
        for (int i = 0; i < 8; i++) {
            if ((unsigned)(x + i) >= (unsigned)f->w) continue;
            u8 v = rom_pixel(tiles + 32 * tile, mirror ? 7 - i : i, j);
            if (v) f->px[(y + j) * f->w + x + i] = rom_hud_index(v);
        }
    }
}

void rom_number(Framebuffer *f, const u8 *tiles, int x, int y, int value, int digits) {
    if (value < 0) value = 0;
    while (digits--) {
        hud_tile(f, tiles, 20 + value % 10, x + digits * 8, y, false);
        value /= 10;
    }
}

static void status(Framebuffer *f, const u8 *tiles, const Player *p, int x) {
    if (p->absent) return;
    int face = p->character ? 0 : 8;
    for (int i = 0; i < 8; i++)
        hud_tile(f, tiles, face + i, x + 8 * (i % 2), 8 + 8 * (i / 2), false);
    for (int i = 0; i < 2; i++)
        hud_tile(f, tiles, (p->character ? 16 : 18) + i, x + 16, 16 + i * 8, false);
    rom_number(f, tiles, x + 4, 32, p->lives, 2);
    rom_number(f, tiles, x + 32, 8, p->score, 6);
    hud_tile(f, tiles, 44, x + 28, 24, false);
    for (int i = 0; i < 5; i++) {
        int hp = p->health - 8 * i;
        hud_tile(f, tiles, 35 + (hp < 0 ? 0 : hp > 8 ? 8 : hp), x + 36 + 8 * i, 24, false);
    }
    hud_tile(f, tiles, 44, x + 76, 24, true);
}

static void stadium(Framebuffer *f, World *w) {
    static const char *const labels[][13] = {
        {"COURSE", "HAIES", "JAVELOT", "RESULTATS", "TAPEZ VITE SUR COURSE", "SAUTEZ LES HAIES",
         "SAUT POUR LANCER", "FRAPPE POUR LANCER", "ESSAI", "MEILLEUR DES TROIS", "GREC", "ROMAIN",
         "SAUT POUR CONTINUER"},
        {"RUNNING", "HURDLES", "JAVELIN", "RESULTS", "TAP RUN REPEATEDLY", "JUMP OVER THE HURDLES",
         "JUMP TO THROW", "PUNCH TO THROW", "ATTEMPT", "BEST OF THREE", "GREEK", "ROMAN",
         "PRESS JUMP TO CONTINUE"},
        {"WETTLAUF", "HUERDENLAUF", "SPEERWERFEN", "ERGEBNIS", "LAUF SCHNELL DRUECKEN",
         "UEBER DIE HUERDEN SPRINGEN", "SPRUNG ZUM WERFEN", "SCHLAG ZUM WERFEN", "VERSUCH", "BESTER VON DREI",
         "GRIECHE", "ROEMER", "WEITER MIT SPRUNG"},
        {"CARRERA", "OBSTACULOS", "JABALINA", "RESULTADOS", "PULSA CORRER REPETIDAMENTE",
         "SALTA LOS OBSTACULOS", "SALTO PARA LANZAR", "GOLPE PARA LANZAR", "INTENTO", "MEJOR DE TRES",
         "GRIEGO", "ROMANO", "SALTA PARA CONTINUAR"}};
    const char *const *l = labels[w->game.language];
    const Olympics *o = &w->game.oly;
    int n = o->stage, mid = f->w / 2;
    char line[48];
    if (n < 10) {
        panel(f, mid - 105, 37, 210, 125);
        caption(f, mid, 48, 2, GOLD, l[n / 3]);
        if (n < 9 && n % 3 == 0) {
            caption(f, mid, 82, 1, CREAM, l[4]);
            if (n == 3) caption(f, mid, 102, 1, GOLD, l[5]);
            if (n == 6) caption(f, mid, 102, 1, GOLD, world_player(w)->snes ? l[6] : l[7]);
        } else {
            bool attempt = n % 3 == 1;
            const i32 *values = n == 9 ? o->points : attempt ? o->result : o->best;
            int order[3];
            oly_rank(values, n >= 7, order);
            snprintf(line, sizeof line, "%s %d", l[8], o->attempts);
            caption(f, mid, 70, 1, CREAM, n == 9 ? "PTS" : attempt ? line : l[9]);
            const char *names[] = {l[10], l[11], w->game.character ? "ASTERIX" : "OBELIX"};
            for (int i = 0; i < 3; i++) {
                int team = order[i], value = values[team];
                u8 color = team == OLY_PLAYER ? GOLD : CREAM;
                snprintf(line, sizeof line, "%d  %-8s", i + 1, names[team]);
                caption(f, mid - 42, 87 + 15 * i, 1, color, line);
                if (n == 9)
                    snprintf(line, sizeof line, "%d PTS", value);
                else {
                    int tenth = n >= 7 ? (value % 25) & 15 : value % 70 / 7;
                    snprintf(line, sizeof line, "%d.%d %s", n >= 7 ? value * 10 / 256 : value / 70,
                             tenth > 9 ? 9 : tenth, n >= 7 ? "M" : "S");
                }
                caption(f, mid + 44, 87 + 15 * i, 1, color, line);
            }
        }
    }
    int y = n >= 10 ? f->h - 19 : 136;
    box(f, mid - 80, y, 160, 15, INK);
    caption(f, mid, y + 4, 1, GREEN, l[12]);
}

void rom_hud(Framebuffer *f, World *w) {
    int mid = f->w / 2;
    if (w->game.level == 12) {
        stadium(f, w);
        return;
    }
    const u8 *tiles = w->assets->rom + 0x1439c6;
    bool soloRugby = w->game.level == 4 && w->game.rugby.humans != 2;
    bool obelix = !w->player.absent && (!soloRugby || !w->game.rugby.choice);
    if (obelix) status(f, tiles, &w->player, 8);
    if (!soloRugby || w->game.rugby.choice) status(f, tiles, &w->ast, obelix ? f->w - 92 : 8);
    if (!w->game.oly.timerFrozen) rom_number(f, tiles, mid - 8, 8, world_timer_display(w), 2);
    if (w->introState) {
        panel(f, mid - 92, 48, 184, 23);
        caption(f, mid, 56, 1, CREAM, world_level_title(w, w->game.level));
    }
    if (w->game.level == 4 && w->game.rugby.phase >= 3 && w->game.rugby.kickShown != -1) {
        box(f, mid - 41, 25, 82, 6, INK);
        box(f, mid - 40, 26, w->game.rugby.power >> 15, 4, GREEN);
    }
}

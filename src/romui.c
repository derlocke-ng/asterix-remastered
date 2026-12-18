#include "romui.h"
#include "romrules.h"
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
    int y = lv.heightPx - f->h;
    fb_clear(f, 0);
    for (int pass = 0; pass < 2; pass++) {
        render_parallax_layer(f, &lv, &lv.bg, true, 0, y, pass);
        render_parallax_layer(f, &lv, &lv.fg, false, 0, y, pass);
        render_map_layer(f, &lv, 0, y, pass);
    }
    s->bg.width = f->w;
    s->bg.height = f->h;
    s->bg.pixels = xmalloc(f->w * f->h);
    memcpy(s->bg.pixels, f->px, f->w * f->h);
    memcpy(s->palette, lv.palette, 768);
    level_free(&lv);
}
void rom_menu_draw(Screens *s) {
    Framebuffer *f = &s->page;
    char line[52];
    const char *title = "", *sub = "";
    if (s->screen == TITLE || s->screen == CHARACTER) {
        panel(f, 39, 13, 242, 35);
        caption(f, 161, 26, 2, INK, "ASTERIX & OBELIX");
        caption(f, 160, 24, 2, GOLD, "ASTERIX & OBELIX");
        for (int i = 0; i < 2; i++) {
            const SprBank *b = &s->banks[15 + i];
            int x = s->screen == TITLE ? 41 + i * 238 : 94 + i * 132;
            if (b->numFrames) spr_draw(f, b, (s->age / 9) % b->numFrames, x, 177, i == 1, false);
        }
        if (s->screen == CHARACTER) {
            panel(f, 74, 60, 172, 26);
            caption(f, 160, 70, 1, CREAM, "CHOOSE YOUR HERO");
            for (int i = 0; i < 2; i++) {
                int x = 94 + i * 132;
                box(f, x - 40, 179, 80, 15, i == s->character ? GOLD : INK);
                caption(f, x, 183, 1, i == s->character ? INK : CREAM, i ? "ASTERIX" : "OBELIX");
            }
        } else {
            static const char *const difficulty[] = {"EASY", "MEDIUM", "HARD"};
            const char *options[] = {"START GAME", level_exe_name(s->startLevel), difficulty[s->difficulty],
                                     "EXIT"};
            panel(f, 80, 68, 160, 100);
            for (int i = 0; i < 4; i++) {
                int y = 82 + i * 22;
                if (i == s->selection) box(f, 87, y - 5, 146, 17, GOLD);
                snprintf(line, sizeof line, "%s%s%s",
                         i == 1   ? "< MAP  "
                         : i == 2 ? "< "
                                  : "",
                         options[i], i == 1 || i == 2 ? " >" : "");
                caption(f, 160, y, 1, i == s->selection ? INK : CREAM, line);
            }
        }
        return;
    }
    switch (s->screen) {
    case TALLY:
        title = s->bonus ? "BONUS CLEAR" : "STAGE CLEAR";
        snprintf(line, sizeof line, "COINS %d    STARS %d    %d%%", s->coins, s->stars, s->percent);
        sub = line;
        break;
    case INTRO:
        title = "ON THE ROAD";
        sub = level_exe_name(s->chapter + 1);
        break;
    case SOUVENIR:
        title = "SOUVENIR";
        sub = "CHAPTER COMPLETE";
        break;
    case CAESAR:
        title = "VICTORY";
        sub = "BACK TO THE VILLAGE";
        break;
    case TIME_UP: title = "TIME UP"; break;
    case GAME_OVER: title = "GAME OVER"; break;
    case THE_END: title = "THE END"; break;
    case CREDITS:
        title = "ASTERIX & OBELIX";
        sub = "EAST POINT / INFOGRAMES   1996";
        break;
    default: break;
    }
    panel(f, 34, 52, 252, 95);
    caption(f, 160, 66, 2, GOLD, title);
    caption(f, 160, 93, 1, CREAM, sub ? sub : "");
    snprintf(line, sizeof line, "SCORE  %06d", s->score);
    caption(f, 160, 112, 1, GREEN, line);
    caption(f, 160, 130, 1, GOLD, "CONTINUE  >");
}
static void status(Framebuffer *f, const Player *p, int x, const char *name) {
    if (p->absent) return;
    char line[42];
    box(f, x, 3, 111, 20, INK);
    snprintf(line, sizeof line, "%s  %06d", name, p->score);
    caption(f, x + 55, 6, 1, CREAM, line);
    box(f, x + 6, 16, 80, 4, SLATE);
    box(f, x + 6, 16,
        p->health < 0    ? 0
        : p->health > 40 ? 80
                         : p->health * 2,
        4, p->health > 10 ? GREEN : RED);
    snprintf(line, sizeof line, "%02d", p->lives % 100);
    caption(f, x + 98, 14, 1, GOLD, line);
}
void rom_hud(Framebuffer *f, World *w) {
    char line[40];
    int mid = f->w / 2;
    if (w->game.level == 12) {
        int n = w->game.oly.stage;
        panel(f, mid - 98, 44, 196, 110);
        caption(f, mid, 58, 2, GOLD, n < 3 ? "RUNNING" : n < 6 ? "HURDLES" : n < 9 ? "JAVELIN" : "RESULTS");
        snprintf(line, sizeof line, "ATTEMPT %d   POINTS %d", 1 + w->game.oly.attempts,
                 w->game.oly.points[2]);
        caption(f, mid, 92, 1, CREAM, line);
        caption(f, mid, 128, 1, GREEN, "PRESS JUMP TO CONTINUE");
        return;
    }
    status(f, &w->player, 3, "OBELIX");
    status(f, &w->ast, f->w - 114, "ASTERIX");
    if (!w->game.oly.timerFrozen) {
        snprintf(line, sizeof line, "%02d", w->timer / 340);
        box(f, mid - 13, 3, 26, 14, INK);
        caption(f, mid, 7, 1, GOLD, line);
    }
    if (w->introState) {
        panel(f, mid - 78, 48, 156, 23);
        caption(f, mid, 56, 1, CREAM, level_exe_name(w->game.level));
    }
    if (w->game.level == 4 && w->game.rugby.phase >= 3 && w->game.rugby.kickShown != -1) {
        box(f, mid - 41, 25, 82, 6, INK);
        box(f, mid - 40, 26, w->game.rugby.power >> 15, 4, GREEN);
    }
}

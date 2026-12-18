#include "hud.h"
#include "romui.h"

#include <stdio.h>
#include <string.h>

/* The EXE draws into a buffer with an 8-pixel border round the screen:
 * the status' coordinates are the buffer's. */
enum { BORDER = 8, FONT_DIGITS = 0x10, BAR_EMPTY = 0x45, BAR_FULL = 0x4d, BAR_LEFT = 0x4e, BAR_RIGHT = 0x4f };

bool hud_load(Hud *h, const Assets *a) {
    if(rom_only(a)){*h=(Hud){0};return true;}
    bool ok = spr_load(&h->font, a, "GAMEFONT.SPR");
    if (!spr_load(&h->act, a, "ACT.SPR")) ok = false;
    return ok;
}

void hud_free(Hud *h) {
    spr_free(&h->font);
    spr_free(&h->act);
}

/* FUN_00409db0: a sprite by its top-left corner; bit 30 mirrors it */
static void blit(Framebuffer *fb, const SprBank *b, int f, int x, int y, bool mirror) {
    if (f < 0 || f >= b->numFrames) return;
    const SprFrame *fr = &b->frames[f];
    spr_draw(fb, b, f, x - BORDER + (fr->w >> 1), y - BORDER + fr->h, mirror, false);
}

static int bar_frame(int v) { return v < 0 ? BAR_EMPTY : v >= 8 ? BAR_FULL : BAR_EMPTY + v; }

/* five pieces of 8 between two ends, filled from the left */
static void bar_right(Framebuffer *fb, const Hud *h, int x, int y, int v) {
    blit(fb, &h->font, BAR_LEFT, x, y, false);
    x += 8;
    for (int k = 0; k < 5; k++, x += 8, v -= 8) blit(fb, &h->font, bar_frame(v), x, y, false);
    blit(fb, &h->font, BAR_RIGHT, x, y, false);
}

/* FUN_0040d5a3: six digits at y 10 */
static void number6(Framebuffer *fb, const Hud *h, u32 v, int x, int level) {
    u8 d[6];
    if (level >= 0x19 && level <= 0x1b) { /* the events: " SPEED" (0xf0 + 0x10 wraps round to frame 0) */
        static const u8 SPEED[6] = {0xf0, 0x23, 0x20, 0x15, 0x15, 0x14};
        memcpy(d, SPEED, 6);
    } else {
        for (int i = 5; i >= 0; i--, v /= 10) d[i] = (u8)(v % 10);
    }
    for (int i = 0; i < 6; i++, x += 8) blit(fb, &h->font, (u8)(d[i] + FONT_DIGITS), x, 0xa, false);
}

/* FUN_0040d62a: two digits */
static void number2(Framebuffer *fb, const Hud *h, u32 v, int x, int y) {
    blit(fb, &h->font, (int)((v / 10) % 10) + FONT_DIGITS, x, y, false);
    blit(fb, &h->font, (int)(v % 10) + FONT_DIGITS, x + 8, y, false);
}

/* Short, non-blocking caption for entries without the large ACT.SPR
 * card. The tower's introState drives its walk-in, not a title. */
static void entry_caption(Framebuffer *fb, const Hud *h, const World *w) {
    int level = w->game.level;
    if (w->levelTick > 120 || (w->introState && level != 23)) return;
    if (level < 0 || level == 28 || level > 48) return;
    static const int parent[] = {1, 2, 3, 8, 12, 12, 12};
    static const char *const act[] = {"ACTE", "ACT", "AKT", "ACTO", "ATO", "ATTO"};
    int number = level;
    if (level >= 29) number = level - 29;
    else if (level >= 21) number = parent[level - 21];
    char label[96];
    const char *title = level >= 29 ? "BONUS" : world_level_title(w, number);
    snprintf(label, sizeof label, "%s %d  %s", act[w->game.language], number, title);
    int x = (fb->w - (int)strlen(label) * 8) / 2;
    for (const char *c = label; *c; c++, x += 8)
        blit(fb, &h->font, (u8)*c - 32, x + BORDER, 27 + BORDER, false);
}

void hud_draw(Framebuffer *fb, const Hud *h, World *w) {
    if(rom_only(w->assets)){rom_hud(fb,w);return;}
    entry_caption(fb, h, w);
    const Game *g = &w->game;
    Rugby *r = &w->game.rugby;
    int level = g->level;
    if (level == 0xc) return; /* GAMES: the stadium draws its own */
    bool blinkOff = world_player(w)->immortal && !(w->frame & 4); /* IMMORTALITY: the bars blink */
    if (level == 4) { /* FUN_0040e18f: the kick's power */
        if (r->phase >= 3 && r->kickShown != -1) bar_right(fb, h, 0x56, 0x10, (int)(r->power >> 16));
    }
    if (!(level == 4 && r->humans != 2 && r->choice == 0) && !w->ast.absent) { /* Asterix, on the right */
        const Player *a = &w->ast;
        blit(fb, &h->font, 0x50, 0x12e, 0xa, true);
        if (!blinkOff) {
            blit(fb, &h->font, BAR_RIGHT, 0x122, 0x1a, false);
            int x = 0x11a, v = a->health;
            for (int k = 0; k < 5; k++, x -= 8, v -= 8) blit(fb, &h->font, bar_frame(v), x, 0x1a, true);
            blit(fb, &h->font, BAR_LEFT, x, 0x1a, false);
        }
        number6(fb, h, (u32)a->score, 0xfa, level);
        number2(fb, h, (u32)a->lives, 0x134, 0x22);
    }
    if (level == 4 && r->humans != 2 && r->choice == 1) return;
    if (!w->player.absent) { /* Obelix, on the left */
        const Player *p = &w->player;
        blit(fb, &h->font, 0x51, 0xa, 0xa, true);
        if (!blinkOff) bar_right(fb, h, 0x24, 0x1a, p->health);
        number6(fb, h, (u32)p->score, 0x24, level);
        number2(fb, h, (u32)p->lives, 0xa, 0x22);
    }
    if (g->oly.timerFrozen) return;
    number2(fb, h, (u32)world_timer_display(w), 0x9e, 0xa);
}

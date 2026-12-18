#ifndef AO_VIEW_H
#define AO_VIEW_H

#include "hud.h"
#include "world.h"

/*
 * Drawing a running game (FUN_0040cfd6): the tile layers, the sprite lists
 * in between, the status on top. Shared by the front-end and the trace
 * checker (which can render what it replays, to compare with screenshots
 * of the real game).
 */
typedef struct {
    bool showBg, showFg, showMap, fgAboveMap, showEntities;
} ViewLayers;

typedef struct View {
    SprBank pBanks[64]; /* Obelix's sprites, slots 0.. (FUN_00413e37: list 0x432f4c, prefix 'O') */
    SprBank aBanks[64]; /* Asterix's, slots 0x96.. (prefix 'A') */
    Hud hud;
} View;

bool view_load(View *v, const Assets *a, const EntityTables *t);
void view_free(View *v);

/* The level's own animation, once per rendered frame before drawing:
 * colour cycles (FUN_0040e043), tile animations (FUN_0040e0d6), the
 * auto-scrolling backdrop rows (FUN_0040d1f4, on even frames). */
void view_animate(World *w);

/* `play`: the sprite lists and the status; otherwise the entities as the
 * level file places them (the free camera). */
void view_render(View *v, Framebuffer *fb, World *w, const ViewLayers *f, bool play, int difficulty);

/* 24-bit BMP of the frame buffer through an RGB palette */
bool fb_save_bmp(const Framebuffer *fb, const u8 pal[768], const char *path);

#endif

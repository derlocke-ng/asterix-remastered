#ifndef AO_RENDER_H
#define AO_RENDER_H

#include "level.h"

/* 8-bit indexed software framebuffer. All game drawing happens here; the
 * palette is applied once per frame when converting for the GPU. */
typedef struct {
    int w, h;
    u8 *px;
} Framebuffer;

void fb_init(Framebuffer *fb, int w, int h);
void fb_free(Framebuffer *fb);
void fb_clear(Framebuffer *fb, u8 idx);
void fb_to_xrgb(const Framebuffer *fb, const u8 pal[768], u32 *out);

/* Draw the MAP (main) layer for a camera at world (camX, camY). prioPass as
 * for parallax layers: PSD bit 13 splits MAP tiles into back/front maps. */
void render_map_layer(Framebuffer *fb, const Level *lv, int camX, int camY, int prioPass);

/* Draw a DFD/DAV parallax layer. prioPass: -1 = all tiles, 0 = only tiles
 * with bit 13 clear (back), 1 = only tiles with bit 13 set (front). */
void render_parallax_layer(Framebuffer *fb, const Level *lv, const ParallaxLayer *pl, bool is2bpp,
                           int camX, int camY, int prioPass);

/* Blit a full-screen LBM image (palette indices) at 0,0. */
void render_indexed_image(Framebuffer *fb, const u8 *pixels, int w, int h);

#endif

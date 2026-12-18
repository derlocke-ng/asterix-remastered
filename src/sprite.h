#ifndef AO_SPRITE_H
#define AO_SPRITE_H

#include "assets.h"
#include "render.h"

/*
 * SPR sprite banks (FUN_00409d1c draws, FUN_0040a27f loads into one of 200
 * slots). File layout:
 *   u16 numFrames
 *   numFrames x { u32 offset (from file start); u16 width; u16 height }
 *   per frame, per row: opcodes until 0
 *     0      end of row
 *     < 0    skip -b transparent pixels
 *     > 0    copy b palette indices
 * Sprites are anchored bottom-centre: drawn at (x - w/2, y - h).
 * Bits 30/31 of the sprite id select mirrored blits (jump table 0x42b390).
 */

typedef struct {
    int w, h;
    u32 offset;
} SprFrame;

typedef struct {
    char name[16];
    u8 *data;
    size_t size;
    int numFrames;
    SprFrame *frames;
    bool indexed; /* unpacked cartridge pixels, zero is transparent */
} SprBank;

bool spr_load(SprBank *b, const Assets *a, const char *name);
void spr_free(SprBank *b);

/* Validate every frame's RLE stream: rows end with 0 and never exceed the
 * width. Returns the number of bad frames (0 = ok). */
int spr_validate(const SprBank *b, char *why, size_t whyLen);

/* Draw frame f with its bottom-centre at screen (x, y). */
void spr_draw(Framebuffer *fb, const SprBank *b, int f, int x, int y, bool hflip, bool vflip);

#endif

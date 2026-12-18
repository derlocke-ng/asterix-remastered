#ifndef AO_SCALE_H
#define AO_SCALE_H
#include "common.h"

/* Palette-preserving 3x enlargement. The destination holds 9*w*h pixels.
 * Pass the level's indexed pixels for sprite filtering, NULL for the whole frame. */
void scale3x(const u32 *src, u32 *dst, int w, int h, const u8 *indices);
#endif

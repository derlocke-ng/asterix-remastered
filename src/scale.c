#include "scale.h"
#include "level.h"

/* Scale3x. Infer the direction of a contour from the four neighbours,
 * then use the diagonals to preserve corners and isolated details.
 * Work on resolved colours so duplicate palette entries compare equal. */
void scale3x(const u32 *src, u32 *dst, int w, int h, const u8 *indices) {
    for (int y = 0; y < h; y++) {
        const u32 *row = src + y * w, *top = y ? row - w : row, *bottom = y + 1 < h ? row + w : row;
        u32 *out = dst + 9 * y * w;
        for (int x = 0; x < w; x++, out += 3) {
            int l = x ? x - 1 : x, r = x + 1 < w ? x + 1 : x;
            u32 a = top[l], b = top[x], c = top[r];
            u32 d = row[l], e = row[x], f = row[r];
            u32 g = bottom[l], h0 = bottom[x], i = bottom[r];
            u32 *mid = out + 3 * w, *end = mid + 3 * w;
            if (b == h0 || d == f) {
                out[0] = out[1] = out[2] = mid[0] = mid[1] = mid[2] = end[0] = end[1] = end[2] = e;
                continue;
            }
            /* Tile dithering looks coarse when enlarged as continuous lines.
             * Only extend a sprite into a tile if two sprite neighbours
             * meet there. Keep the centre of every original pixel. */
            if (indices && indices[y * w + x] < PAL_SPRITE_BASE) {
                const u8 *p = indices + y * w;
                bool up = y && p[x - w] >= PAL_SPRITE_BASE, down = y + 1 < h && p[x + w] >= PAL_SPRITE_BASE;
                bool left = p[l] >= PAL_SPRITE_BASE, right = p[r] >= PAL_SPRITE_BASE;
                out[0] = up && left && d == b ? d : e;
                out[2] = up && right && b == f ? f : e;
                end[0] = down && left && d == h0 ? d : e;
                end[2] = down && right && h0 == f ? f : e;
                out[1] = mid[0] = mid[1] = mid[2] = end[1] = e;
                continue;
            }
            out[0] = d == b ? d : e;
            out[1] = ((d == b && e != c) || (b == f && e != a)) ? b : e;
            out[2] = b == f ? f : e;
            mid[0] = ((d == b && e != g) || (d == h0 && e != a)) ? d : e;
            mid[1] = e;
            mid[2] = ((b == f && e != i) || (h0 == f && e != c)) ? f : e;
            end[0] = d == h0 ? d : e;
            end[1] = ((d == h0 && e != i) || (h0 == f && e != g)) ? h0 : e;
            end[2] = h0 == f ? f : e;
        }
    }
}

#include "scale.h"
#include "level.h"

#define CHECK(e)                                                                                             \
    do {                                                                                                     \
        if (!(e)) die("scale.c:%d: %s", __LINE__, #e);                                                       \
    } while (0)

int main(void) {
    u32 dst[81], src[9] = {1, 2, 1, 2, 1, 3, 1, 3, 1};
    u8 idx[9] = {16, 17, 16, 17, 16, 18, 16, 18, 16};
    scale3x(src, dst, 1, 1, idx);
    for (int i = 0; i < 9; i++)
        CHECK(dst[i] == 1);
    /* Both corners join in full-frame mode. */
    scale3x(src, dst, 3, 3, NULL);
    CHECK(dst[3 * 9 + 3] == 2 && dst[4 * 9 + 4] == 1 && dst[5 * 9 + 5] == 3);
    /* Same RGB, but all tiles. No edges are rounded. */
    scale3x(src, dst, 3, 3, idx);
    for (int y = 0; y < 9; y++)
        for (int x = 0; x < 9; x++)
            CHECK(dst[y * 9 + x] == src[(y / 3) * 3 + x / 3]);
    idx[1] = idx[3] = PAL_SPRITE_BASE;
    scale3x(src, dst, 3, 3, idx);
    CHECK(dst[3 * 9 + 3] == 2 && dst[5 * 9 + 5] == 1);
    for (int i = 0; i < 9; i++)
        CHECK(dst[(3 * (i / 3) + 1) * 9 + 3 * (i % 3) + 1] == src[i]);
    return 0;
}

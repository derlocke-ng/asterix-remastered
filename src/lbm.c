#include "lbm.h"

/* PackBits RLE. Returns bytes written. */
static size_t unpack_bits(const u8 *in, size_t inSize, u8 *out, size_t outSize) {
    size_t pos = 0, o = 0;
    while (pos < inSize && o < outSize) {
        int n = (i8)in[pos++];
        if (n >= 0) {
            for (int i = 0; i <= n && pos < inSize && o < outSize; i++) out[o++] = in[pos++];
        } else if (n != -128) {
            if (pos >= inSize) break;
            u8 v = in[pos++];
            for (int i = 0; i < 1 - n && o < outSize; i++) out[o++] = v;
        }
    }
    return o;
}

bool lbm_parse(const u8 *data, size_t size, LbmImage *img) {
    memset(img, 0, sizeof *img);
    if (size < 12 || memcmp(data, "FORM", 4) != 0) return false;
    u32 formSize = rd32be(data + 4);
    if (memcmp(data + 8, "ILBM", 4) == 0) img->isPBM = false;
    else if (memcmp(data + 8, "PBM ", 4) == 0) img->isPBM = true;
    else return false;

    size_t end = 8 + formSize;
    if (end > size) end = size;

    const u8 *body = NULL;
    size_t bodySize = 0;
    bool haveBMHD = false;

    size_t pos = 12;
    while (pos + 8 <= end) {
        const u8 *id = data + pos;
        u32 csz = rd32be(data + pos + 4);
        const u8 *cd = data + pos + 8;
        if (pos + 8 + csz > end) csz = (u32)(end - pos - 8);

        if (memcmp(id, "BMHD", 4) == 0 && csz >= 20) {
            img->width = rd16be(cd);
            img->height = rd16be(cd + 2);
            img->numPlanes = cd[8];
            img->masking = cd[9];
            img->compression = cd[10];
            img->transClr = rd16be(cd + 12);
            haveBMHD = true;
        } else if (memcmp(id, "CMAP", 4) == 0) {
            size_t n = csz > 768 ? 768 : csz;
            memcpy(img->cmap, cd, n);
            img->cmapColors = (int)(n / 3);
        } else if (memcmp(id, "BODY", 4) == 0) {
            body = cd;
            bodySize = csz;
        }
        pos += 8 + csz + (csz & 1);
    }

    if (!haveBMHD) return img->cmapColors > 0;
    if (!body || img->width <= 0 || img->height <= 0) return true;

    size_t w = (size_t)img->width, h = (size_t)img->height;
    img->pixels = xcalloc(w * h, 1);

    if (img->isPBM) {
        size_t rowBytes = w + (w & 1);
        size_t expected = rowBytes * h;
        u8 *px = xcalloc(expected, 1);
        if (img->compression == 1) unpack_bits(body, bodySize, px, expected);
        else memcpy(px, body, bodySize < expected ? bodySize : expected);
        for (size_t y = 0; y < h; y++) memcpy(img->pixels + y * w, px + y * rowBytes, w);
        free(px);
    } else {
        size_t bytesPerRow = ((w + 15) / 16) * 2;
        int totalPlanes = img->numPlanes + (img->masking == 1 ? 1 : 0);
        size_t expected = bytesPerRow * (size_t)totalPlanes * h;
        u8 *planes = xcalloc(expected, 1);
        if (img->compression == 1) unpack_bits(body, bodySize, planes, expected);
        else memcpy(planes, body, bodySize < expected ? bodySize : expected);
        for (size_t y = 0; y < h; y++) {
            for (size_t x = 0; x < w; x++) {
                u8 pixel = 0;
                size_t byteIdx = x / 8;
                int bitIdx = 7 - (int)(x & 7);
                for (int p = 0; p < img->numPlanes; p++) {
                    size_t rowStart = (y * (size_t)totalPlanes + (size_t)p) * bytesPerRow;
                    pixel |= (u8)(((planes[rowStart + byteIdx] >> bitIdx) & 1) << p);
                }
                img->pixels[y * w + x] = pixel;
            }
        }
        free(planes);
    }
    return true;
}

void lbm_free(LbmImage *img) {
    free(img->pixels);
    memset(img, 0, sizeof *img);
}

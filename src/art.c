/* Launcher art is independent of the selected game. The panorama is drawn
 * once at half resolution and cached as a texture. */
#include "art.h"
#include <zlib.h>

static SDL_Renderer *ren;
static SDL_Texture *atlas, *sky;
static u8 advance[4][224];
static const u8 masks[] = {
#include "font.inc"
};

void rect(int x, int y, int w, int h, u32 c) {
    SDL_FRect r = {(float)x, (float)y, (float)w, (float)h};
    SDL_SetRenderDrawColor(ren, c >> 16, c >> 8, c, 255);
    SDL_RenderFillRect(ren, &r);
}

void panel(int x, int y, int w, int h, int r, u32 c) {
    rect(x, y + r, w, h - 2 * r, c);
    for (int i = 0; i < r; i++) {
        int dx = r - (int)SDL_sqrtf((float)(r * r - (r - i - 1) * (r - i - 1)));
        rect(x + dx, y + i, w - 2 * dx, 1, c);
        rect(x + dx, y + h - 1 - i, w - 2 * dx, 1, c);
    }
}

static int glyph(const char **s) {
    Uint32 c = SDL_StepUTF8(s, NULL);
    return (c < 32 || c > 255 ? '?' : (int)c) - 32;
}

int text_width(Font font, const char *str) {
    int w = 0;
    while (*str)
        w += advance[font][glyph(&str)];
    return w;
}

void label(Font font, int x, int middle, u32 c, const char *str) {
    static const int baseline[] = {5, 6, 8, 5};
    SDL_SetTextureColorMod(atlas, c >> 16, c >> 8, c);
    while (*str) {
        int i = glyph(&str);
        SDL_FRect src = {32 * (i % 32), 32 * (font * 7 + i / 32), 32, 32};
        SDL_FRect dst = {x - 2, middle + baseline[font] - 24, 32, 32};
        SDL_RenderTexture(ren, atlas, &src, &dst);
        x += advance[font][i];
    }
}

void centered(Font font, int x, int middle, u32 c, const char *str) {
    label(font, x - text_width(font, str) / 2, middle, c, str);
}

static u32 blend(u32 a, u32 b, int t, int n) {
    int r = ((a >> 16) * (n - t) + (b >> 16) * t) / n;
    int g = ((a >> 8 & 255) * (n - t) + (b >> 8 & 255) * t) / n;
    int blue = ((a & 255) * (n - t) + (b & 255) * t) / n;
    return (u32)((r << 16) | (g << 8) | blue);
}

static void orb(int x, int y, int r, u32 top, u32 bottom) {
    for (int i = -r; i <= r; i++) {
        int w = (int)SDL_sqrtf((float)(r * r - i * i));
        rect(x - w, y + i, w * 2 + 1, 1, blend(top, bottom, i + r, 2 * r));
    }
}

static u32 seed;
static int pick(int n) {
    seed = seed * 1664525u + 1013904223u;
    return (int)((seed >> 8) % n);
}

static void pine(int x, int y, int h, u32 color) {
    int w = h / 5;
    rect(x - h / 35, y - h, 1 + 2 * (h / 35), h, color);
    for (int i = 0; i < h * 9 / 10; i++) {
        int width = i * w / h + (i % 10) * w / 23 - pick(1 + w / 6);
        if (width > 0) rect(x - width, y - h + i, width * 2 + 1, 1, color);
    }
}

static void horizon(void) {
    seed = 115;
    for (int y = 0; y < 96; y++) {
        u32 c = y < 41 ? blend(0x282458, 0xc45c85, y, 41) : blend(0xc45c85, 0xffcf70, y - 41, 54);
        rect(0, y, 500, 1, c);
    }
    for (int i = 0; i < 80; i++) {
        int x = pick(500), y = pick(33);
        rect(x, y, 1, 1, 0xffdcba);
        if (i % 16 == 0) {
            rect(x - 1, y, 3, 1, 0xffdcba);
            rect(x, y - 1, 1, 3, 0xffdcba);
        }
    }
    orb(375, 56, 39, 0x964675, 0xffbb60);
    orb(375, 56, 32, 0xc95877, 0xffce68);
    orb(375, 56, 25, 0xffd26e, 0xfff9ad);
    for (int i = 0; i < 24; i++) {
        int x = pick(500), y = 22 + pick(40), n = 8 + pick(32);
        u32 c = y > 45 ? 0xffaa77 : 0xb3638b;
        rect(x, y, n, 1, c);
        rect(x + n / 3, y - 1, n / 2, 1, c);
        rect(x - 9, y + 2, 6, 1, c);
    }
    for (int i = 0; i < 5; i++) {
        int x = 299 + i * 10, y = 25 - pick(11);
        rect(x - 3, y - 1, 2, 1, 0x342654);
        rect(x - 1, y, 3, 1, 0x342654);
        rect(x + 2, y - 1, 2, 1, 0x342654);
    }
    for (int layer = 0; layer < 3; layer++) {
        int y = 54 + layer * 10;
        u32 colors[] = {0xa34b6e, 0x67396b, 0x38295a};
        for (int x = 0; x < 500; x++) {
            int target = 47 + layer * 9 + 18 - SDL_abs(x - 371) / 6;
            if (target < 50 + layer * 7) target = 50 + layer * 7;
            y += pick(3) - 1 + (y < target - 3) - (y > target + 3);
            rect(x, y, 1, 96 - y, colors[layer]);
            if (layer && !pick(5)) pine(x, y + 3, pick(10) + 4, colors[layer]);
        }
    }
    /* A line of arches and a red standard above the valley. */
    for (int x = 303; x < 500; x++) {
        int dx = (x - 303) % 27 - 13;
        int top = 60 - (x - 303) / 13;
        int depth = SDL_abs(dx) > 10 ? 50 : 16 - (int)SDL_sqrtf((float)(100 - dx * dx));
        rect(x, top, 1, depth, 0x30234b);
        rect(x, top, 1, 1, 0xf58a68);
        rect(x, top + 2, 1, 1, 0x684061);
        if (dx == -11) rect(x, top + 5, 1, 30, 0x7d425e);
    }
    rect(423, 28, 2, 22, 0x292043);
    rect(422, 26, 4, 3, 0xffca62);
    for (int i = 0; i < 10; i++)
        rect(425, 30 + i, 19 - SDL_min(i, 9 - i) * 2, 1, i < 3 ? 0xff6547 : 0xd32943);
    for (int x = 0; x < 500; x++) {
        int h = 4 + SDL_abs(x - 357) / 16 + pick(3);
        if (x > 405) h += (x - 405) / 3;
        rect(x, 96 - h, 1, h, 0x191c3d);
        if (!pick(4)) pine(x, 101 - h, 5 + pick(16), 0x191c3d);
    }
    for (int x = 0; x < 500; x++) {
        int h = (x < 110 ? (110 - x) / 4 : x > 410 ? (x - 410) / 3 : 0) + pick(4) + 3;
        rect(x, 96 - h, 1, h, 0x10182c);
        if (x % 5 == 0) pine(x, 102 - h, pick(13) + 7, 0x10182c);
    }
    pine(7, 94, 82, 0x10182c);
    pine(493, 88, 83, 0x10182c);
    pine(468, 88, 65, 0x10182c);
}

static void logo(void) {
    /* Block lettering, with a one-pixel bevel and a deep ink outline. */
    static const u8 letters[][7] = {
        {14, 17, 17, 31, 17, 17, 17}, {15, 16, 16, 14, 1, 1, 30},   {31, 4, 4, 4, 4, 4, 4},
        {31, 16, 16, 30, 16, 16, 31}, {30, 17, 17, 30, 20, 18, 17}, {7, 2, 2, 2, 2, 2, 7},
        {17, 17, 10, 4, 10, 17, 17},  {12, 18, 20, 8, 21, 18, 13},  {14, 17, 17, 17, 17, 17, 14},
        {30, 17, 17, 30, 17, 17, 30}, {16, 16, 16, 16, 16, 16, 31}};
    static const char alphabet[] = "ASTERIX&OBL";
    for (int pass = 0; pass < 3; pass++) {
        int x = 29;
        for (const char *s = "ASTERIX & OBELIX"; *s; s++) {
            if (*s == ' ') {
                x += 6;
                continue;
            }
            int id = (int)(strchr(alphabet, *s) - alphabet);
            int width = *s == 'I' ? 3 : 5;
            for (int y = 0; y < 7; y++)
                for (int j = 0; j < width; j++) {
                    if (!(letters[id][y] & (1 << (width - 1 - j)))) continue;
                    int px = x + j * 3 + (6 - y) / 3, py = 26 + y * 4;
                    if (!pass)
                        rect(px - 2, py - 2, 9, 12, 0x15132d);
                    else if (pass == 1)
                        rect(px, py + 3, 5, 4, 0xc33c28);
                    else {
                        u32 c = *s == '&' ? 0xfffaf0 : blend(0xffed87, 0xff9a22, y, 6);
                        rect(px, py, 5, 4, c);
                        if (!y) rect(px, py, 5, 1, 0xfff8d1);
                    }
                }
            x += width * 3 + 5;
        }
    }
}

bool art_init(SDL_Renderer *renderer) {
    ren = renderer;
    uLongf len = sizeof advance + 1024 * 896;
    u8 *data = xmalloc(len);
    bool ok = uncompress(data, &len, masks, sizeof masks) == Z_OK && len == sizeof advance + 1024 * 896;
    if (ok) {
        memcpy(advance, data, sizeof advance);
        SDL_Surface *s = SDL_CreateSurface(1024, 896, SDL_PIXELFORMAT_ARGB8888);
        if (s) {
            for (int i = 0; i < 1024 * 896; i++)
                ((u32 *)s->pixels)[i] = 0xffffffu | ((u32)data[sizeof advance + i] << 24);
            atlas = SDL_CreateTextureFromSurface(ren, s);
            SDL_DestroySurface(s);
        }
    }
    free(data);
    sky = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, 500, 96);
    if (!sky || !atlas || !SDL_SetRenderTarget(ren, sky)) return false;
    SDL_SetTextureScaleMode(sky, SDL_SCALEMODE_NEAREST);
    horizon();
    logo();
    SDL_SetRenderTarget(ren, NULL);
    return true;
}

void landscape(void) {
    SDL_FRect dst = {0, 0, 1000, 192};
    SDL_RenderTexture(ren, sky, NULL, &dst);
    rect(139, 144, 63, 2, 0xf4b94f);
    rect(438, 144, 63, 2, 0xf4b94f);
    centered(BOLD, 320, 145, 0xfff3d9, "R E M A S T E R E D");
}

void art_free(void) {
    if (sky) SDL_DestroyTexture(sky);
    if (atlas) SDL_DestroyTexture(atlas);
    sky = atlas = NULL;
}

void media_icon(int x, int y) {
    int cx = x + 65, cy = y + 40;
    orb(cx, cy + 3, 38, 0x0c1123, 0x0c1123);
    orb(cx, cy, 37, 0xf6fbff, 0x7378cb);
    for (int i = -34; i <= 34; i += 2) {
        int dx = (int)SDL_sqrtf((float)(34 * 34 - i * i));
        int a = SDL_min(i / 2, i * 2), b = SDL_max(i / 2, i * 2);
        a = SDL_max(a, -dx);
        b = SDL_min(b, dx);
        if (b > a) rect(cx + a, cy + i, b - a, 2, i < 0 ? 0x87f1fc : 0xf9bcdd);
    }
    orb(cx, cy, 16, 0x8e97ce, 0xe4fdff);
    orb(cx, cy, 9, 0x11192d, 0x252f47);
    /* Golden folder with an inset disc. */
    panel(x - 3, y + 29, 68, 54, 5, 0x10152a);
    panel(x, y + 32, 28, 18, 3, 0xffdc83);
    panel(x, y + 39, 62, 41, 3, 0xde7e35);
    rect(x + 6, y + 44, 52, 16, 0xffeed3);
    for (int i = 0; i < 31; i++) {
        int dx = 9 - i / 3;
        rect(x + dx, y + 50 + i, 63, 1, i < 3 ? 0xffea95 : i < 26 ? 0xffc448 : 0xf5a435);
    }
}

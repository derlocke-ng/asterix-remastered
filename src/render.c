#include "render.h"

void fb_init(Framebuffer *fb, int w, int h) {
    fb->w = w;
    fb->h = h;
    fb->px = xcalloc((size_t)w * h, 1);
}

void fb_free(Framebuffer *fb) {
    free(fb->px);
    memset(fb, 0, sizeof *fb);
}

void fb_clear(Framebuffer *fb, u8 idx) { memset(fb->px, idx, (size_t)fb->w * fb->h); }

void fb_to_xrgb(const Framebuffer *fb, const u8 pal[768], u32 *out) {
    u32 lut[256];
    for (int i = 0; i < 256; i++)
        lut[i] = ((u32)pal[i * 3] << 16) | ((u32)pal[i * 3 + 1] << 8) | pal[i * 3 + 2];
    size_t n = (size_t)fb->w * fb->h;
    for (size_t i = 0; i < n; i++) out[i] = lut[fb->px[i]];
}

static int tile_pal_base(void) { return g_legacyPalette ? 0 : PAL_TILE_BASE; }

/* 4bpp atom index space (FUN_0040c1e8: CAR, then the PAT atoms; the 4CL ones
 * are a space of their own). The PAT animations swap atoms of the upright
 * and the mirrored set only (FUN_0040e0d6). */
static const u8 *atom4(const Level *lv, int idx, bool vflip) {
    if (idx >= lv->numAtoms4) return NULL;
    if (!vflip && lv->atomMap) idx = lv->atomMap[idx];
    return lv->atoms4 + (size_t)idx * 64;
}

/* Opaque 8x8 atom, colour 0 transparent (FUN_0040d945 / FUN_0040d8ad). */
static void draw_atom(Framebuffer *fb, const u8 *atom, int x, int y, int palBase, bool hf, bool vf) {
    if (x <= -ATOM_PX || y <= -ATOM_PX || x >= fb->w || y >= fb->h) return;
    for (int py = 0; py < ATOM_PX; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= fb->h) continue;
        const u8 *row = atom + (vf ? 7 - py : py) * ATOM_PX;
        u8 *dst = fb->px + (size_t)dy * fb->w;
        for (int px = 0; px < ATOM_PX; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= fb->w) continue;
            u8 v = row[hf ? 7 - px : px];
            if (v) dst[dx] = (u8)(palBase + v);
        }
    }
}

/* Translucent 2bpp atom (FUN_0040d9d5): each pixel but 0 (transparent)
 * becomes whiten[group + pixel*256 + current screen colour]. */
static void draw_atom_whiten(Framebuffer *fb, const u8 *atom, int x, int y, const u8 *whiten, int group, bool hf,
                             bool vf) {
    if (x <= -ATOM_PX || y <= -ATOM_PX || x >= fb->w || y >= fb->h) return;
    for (int py = 0; py < ATOM_PX; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= fb->h) continue;
        const u8 *row = atom + (vf ? 7 - py : py) * ATOM_PX;
        u8 *dst = fb->px + (size_t)dy * fb->w;
        for (int px = 0; px < ATOM_PX; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= fb->w) continue;
            u8 p = row[hf ? 7 - px : px];
            if (!(p & 0xf)) continue; /* transparent, as in every atom (FUN_0040c484) */
            u8 v = p & 3;
            dst[dx] = whiten[group + v * 256 + dst[dx]];
        }
    }
}

/* The EXE clears the expanded 8x8 atom map. Suppress the same rectangles
 * on both passes without editing MAP blocks shared by other rooms. */
static bool map_cleared(const Level *lv, int x, int y) {
    for (int i = 0; i < lv->numTargets; i++) {
        const Breakable *b = &lv->targets[i];
        if (b->broken && x >= b->x && x < b->x + 64 && y >= b->y && y < b->y + lv->targetHeight)
            return true;
    }
    return false;
}

void render_map_layer(Framebuffer *fb, const Level *lv, int camX, int camY, int prioPass) {
    int tx0 = camX >= 0 ? camX / TILE_PX : (camX - TILE_PX + 1) / TILE_PX;
    int ty0 = camY >= 0 ? camY / TILE_PX : (camY - TILE_PX + 1) / TILE_PX;
    int tx1 = (camX + fb->w + TILE_PX - 1) / TILE_PX;
    int ty1 = (camY + fb->h + TILE_PX - 1) / TILE_PX;
    int base = tile_pal_base();

    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            if (lv->numTargets && map_cleared(lv, tx * TILE_PX, ty * TILE_PX)) continue;
            u16 mv = level_map_entry(lv, tx, ty);
            int flip = (mv >> 14) & 3;
            size_t pbo = mv & 0x3fff;
            if (pbo + 8 > lv->psd.size) continue;

            u16 pv[4];
            for (int i = 0; i < 4; i++) pv[i] = rd16le(lv->psd.data + pbo + i * 2);

            /* MAP-level flip reorders the 2x2 atoms and toggles their flip bits. */
            u16 t[4];
            if (flip == 1) {
                t[0] = pv[1] ^ 0x4000; t[1] = pv[0] ^ 0x4000;
                t[2] = pv[3] ^ 0x4000; t[3] = pv[2] ^ 0x4000;
                memcpy(pv, t, sizeof pv);
            } else if (flip == 2) {
                t[0] = pv[2] ^ 0x8000; t[1] = pv[3] ^ 0x8000;
                t[2] = pv[0] ^ 0x8000; t[3] = pv[1] ^ 0x8000;
                memcpy(pv, t, sizeof pv);
            } else if (flip == 3) {
                t[0] = pv[3] ^ 0xc000; t[1] = pv[2] ^ 0xc000;
                t[2] = pv[1] ^ 0xc000; t[3] = pv[0] ^ 0xc000;
                memcpy(pv, t, sizeof pv);
            }

            int baseX = tx * TILE_PX - camX;
            int baseY = ty * TILE_PX - camY;
            for (int ay = 0; ay < 2; ay++) {
                for (int ax = 0; ax < 2; ax++) {
                    u16 p = pv[ay * 2 + ax];
                    int atomIdx = p & 0x3ff;
                    /* FUN_0040d8ad: 3 palette bits; bit 13 is priority (FUN_0040c484 split). */
                    int palIdx = g_legacyPalette ? (p >> 10) & 0xf : (p >> 10) & 7;
                    int prio = (p >> 13) & 1;
                    if (prioPass >= 0 && prio != prioPass) continue;
                    const u8 *atom = atom4(lv, atomIdx, (p >> 15) & 1);
                    if (!atom) continue;
                    draw_atom(fb, atom, baseX + ax * ATOM_PX, baseY + ay * ATOM_PX, base + palIdx * 16,
                              (p >> 14) & 1, (p >> 15) & 1);
                }
            }
        }
    }
}

static int floor_mod(int a, int m) {
    int r = a % m;
    return r < 0 ? r + m : r;
}

/* FUN_0040d1f4 + FUN_0040d819 / FUN_0040dd17. Per layer row r:
 *   x = camX * (speed[r] & 0x3ff) / 256 + autoOff[r]
 *   y = camY * vscale / 256, wrapping over the 64-row map
 * A DAV row whose speed has bits 10-15 set is drawn translucently. */
void render_parallax_layer(Framebuffer *fb, const Level *lv, const ParallaxLayer *pl, bool is2bpp,
                           int camX, int camY, int prioPass) {
    if (!pl->entries) return;
    const u8 *atoms = is2bpp ? lv->atoms2 : lv->atoms4;
    int numAtoms = is2bpp ? lv->numAtoms2 : lv->numAtoms4;
    int palMul = is2bpp ? 4 : 16;
    int base = tile_pal_base();
    if (!atoms) return;

    int layerW = pl->cols * ATOM_PX;
    int layerH = pl->rows * ATOM_PX;
    int vOff = (int)(((long)camY * pl->vscale) >> 8);
    if (lv->exeIndex == 0x2f && vOff > 0x38) vOff = 0x38;
    int firstRow = floor_mod(vOff, layerH) / ATOM_PX;
    int vShift = floor_mod(vOff, ATOM_PX);
    int screenRows = (fb->h + vShift + ATOM_PX - 1) / ATOM_PX;

    for (int i = 0; i <= screenRows; i++) {
        int r = (firstRow + i) % pl->rows;
        int sy = i * ATOM_PX - vShift;
        if (sy <= -ATOM_PX || sy >= fb->h) continue;

        u16 sp = pl->speed[r];
        bool blend = pl->canBlend && (pl->forceBlend == 1 || (pl->forceBlend == -1 && (sp & 0xfc00) != 0));
        int off = (int)(((long)camX * (sp & 0x3ff)) >> 8) + pl->autoOff[r];

        int firstCol = floor_mod(off, layerW) / ATOM_PX;
        int shift = floor_mod(off, ATOM_PX);
        int screenCols = (fb->w + shift + ATOM_PX - 1) / ATOM_PX;

        for (int j = 0; j <= screenCols; j++) {
            int c = (firstCol + j) % pl->cols;
            u16 val = pl->entries[r * pl->cols + c];
            if (val == 0) continue;
            int prio = (val >> 13) & 1;
            if (prioPass >= 0 && prio != prioPass) continue;
            int atomIdx = val & 0x3ff;
            int palIdx = (val >> 10) & 7;
            int x = j * ATOM_PX - shift;
            const u8 *atom;
            if (is2bpp) {
                if (atomIdx >= numAtoms) continue;
                atom = atoms + (size_t)atomIdx * 64;
            } else {
                atom = atom4(lv, atomIdx, (val >> 15) & 1);
                if (!atom) continue;
            }
            if (blend) {
                /* group = internal bits 13-14 = file palette bits 10-11 (table 0x42cfec) */
                static const int GROUP[4] = {0, 256, 768, 1024};
                draw_atom_whiten(fb, atom, x, sy, lv->whiten, GROUP[palIdx & 3], (val >> 14) & 1, (val >> 15) & 1);
            } else {
                draw_atom(fb, atom, x, sy, base + palIdx * palMul, (val >> 14) & 1, (val >> 15) & 1);
            }
        }
    }
}

void render_indexed_image(Framebuffer *fb, const u8 *pixels, int w, int h) {
    int cw = w < fb->w ? w : fb->w;
    int ch = h < fb->h ? h : fb->h;
    for (int y = 0; y < ch; y++) memcpy(fb->px + (size_t)y * fb->w, pixels + (size_t)y * w, (size_t)cw);
}

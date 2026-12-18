#include "level.h"
#include "cartridge.h"

bool g_legacyPalette = false;

/* Level table order of the EXE (OBELIXW.EXE 0x42c912, 8 chars each). The
 * game derives everything per-level from this index. */
static const char *const EXE_LEVELS[] = {
    "VILLAGE", "CROSSING", "GARDEN",  "LONDON",  "RUGBY",   "ROAD",    "LAKE",    "MOUNTAIN",
    "BANK",    "PORT",     "COUNTRY", "OLYMPIA", "GAMES",   "DESERT",  "NILE",    "CAMPDES",
    "PALACE",  "PIRATES",  "PYRENEES", "CAMP",   "BULL",    "CLIFF",   "SOUTER",  "TOWER",
    "COFFR",   "RUNNING",  "SAUT",    "JAVELOT", "POLLO",   "BONUS01", "BONUS11", "BONUS12",
    "BONUS13", "BONUS14",  "BONUS21", "BONUS22", "BONUS23", "BONUS24", "BONUS31", "BONUS32",
    "BONUS33", "BONUS34",  "BONUS41", "BONUS42", "BONUS43", "BONUS44", "BONUS51", "BONUS52",
    "BONUS53", "BONUS54",
};
#define EXE_LEVEL_COUNT ((int)(sizeof EXE_LEVELS / sizeof EXE_LEVELS[0]))

enum {
    LVL_BANK = 8, LVL_GAMES = 12,
    LVL_CLIFF = 21, LVL_TOWER = 23, LVL_COFFR = 24,
};

/* Levels that actually ship in the EPF (POLLO does not; PODIUM is not in the EXE table). */
const char *const LEVEL_NAMES[] = {
    "VILLAGE",  "CROSSING", "GARDEN",  "LONDON",  "RUGBY",   "ROAD",    "LAKE",    "MOUNTAIN",
    "BANK",     "PORT",     "COUNTRY", "OLYMPIA", "GAMES",   "DESERT",  "NILE",    "CAMPDES",
    "PALACE",   "PIRATES",  "PYRENEES", "CAMP",   "BULL",    "CLIFF",   "SOUTER",  "TOWER",
    "COFFR",    "RUNNING",  "SAUT",    "JAVELOT", "PODIUM",  "BONUS01", "BONUS11", "BONUS12",
    "BONUS13",  "BONUS21",  "BONUS22", "BONUS23", "BONUS31", "BONUS32", "BONUS33", "BONUS41",
    "BONUS42",  "BONUS43",  "BONUS51", "BONUS52", "BONUS53",
};
const int LEVEL_COUNT = (int)(sizeof LEVEL_NAMES / sizeof LEVEL_NAMES[0]);

int level_exe_index(const char *name) {
    for (int i = 0; i < EXE_LEVEL_COUNT; i++)
        if (strcmp(EXE_LEVELS[i], name) == 0) return i;
    return -1;
}

const char *level_exe_name(int idx) {
    return idx >= 0 && idx < EXE_LEVEL_COUNT ? EXE_LEVELS[idx] : NULL;
}

/* FUN_0040c17a: tile-set level index derived from the level index. */
const char *level_tileset_parent(const char *name) {
    int idx = level_exe_index(name);
    if (idx < 0) return strcmp(name, "PODIUM") == 0 ? "GAMES" : NULL;
    if (idx <= 24) return NULL;
    int p;
    if (idx == 30) p = LVL_CLIFF;            /* BONUS11 */
    else if (idx >= 25 && idx <= 27) p = LVL_GAMES; /* RUNNING/SAUT/JAVELOT */
    else p = idx - 29;                       /* BONUSxy -> world level */
    if (p < 0 || p >= EXE_LEVEL_COUNT) return NULL;
    return EXE_LEVELS[p];
}

/* ── Palette ────────────────────────────────────────────────────────────── */

static u8 dac6_to_8(u8 v) { return (u8)((v << 2) | (v >> 4)); }

/* The EXE holds system colours 10-15 (18 bytes) followed, 30 bytes later, by
 * the 102-entry sprite palette (144-245). Locate it by the first block. */
static const u8 EXE_PAL_SIG[18] = {0x15, 0x13, 0x10, 0x17, 0x16, 0x13, 0x1a, 0x1a, 0x16,
                                   0x1c, 0x1f, 0x1b, 0x21, 0x24, 0x22, 0x35, 0x31, 0x28};

static bool palette_from_exe(BasePalette *bp, const u8 *exe, size_t size) {
    for (size_t i = 0; i + 30 + 306 <= size; i++) {
        if (memcmp(exe + i, EXE_PAL_SIG, sizeof EXE_PAL_SIG) != 0) continue;
        memcpy(bp->pal6 + 10 * 3, exe + i, 18);
        memcpy(bp->pal6 + PAL_SPRITE_BASE * 3, exe + i + 30, 306);
        return true;
    }
    return false;
}

bool base_palette_load(BasePalette *bp, const Assets *a) {
    memset(bp, 0, sizeof *bp);
    if (rom_only(a)) {
        cartridge_palette(bp, a->rom);
        return true;
    }
    size_t sz;
    u8 *d;

    /* ACTEND.LBM CMAP: the JS tools' base palette (legacy mode), and the
     * fallback source for the sprite palette. */
    bool haveActend = false;
    if ((d = assets_read(a, "ACTEND.LBM", &sz)) != NULL) {
        /* minimal IFF walk for CMAP to avoid a dependency on lbm.c here */
        if (sz > 12 && memcmp(d, "FORM", 4) == 0) {
            size_t pos = 12;
            while (pos + 8 <= sz) {
                u32 csz = rd32be(d + pos + 4);
                if (csz > sz - pos - 8) break;
                if (memcmp(d + pos, "CMAP", 4) == 0 && csz >= 768) {
                    memcpy(bp->actend8, d + pos + 8, 768);
                    for (int i = 0; i < 768; i++) bp->pal6[i] = bp->actend8[i] >> 2;
                    haveActend = true;
                    break;
                }
                pos += 8 + csz + (csz & 1);
            }
        }
        free(d);
    }

    static const char *const exes[] = {"OBELIXW.EXE", "OBELIX.EXE"};
    for (size_t i = 0; i < 2 && !bp->fromExe; i++) {
        if ((d = assets_read(a, exes[i], &sz)) != NULL) {
            bp->fromExe = palette_from_exe(bp, d, sz);
            free(d);
        }
    }
    return haveActend || bp->fromExe;
}

static void snes15_to_dac6(u16 v, u8 *rgb) {
    rgb[0] = (u8)((v & 0x1f) << 1);
    rgb[1] = (u8)(((v >> 5) & 0x1f) << 1);
    rgb[2] = (u8)(((v >> 10) & 0x1f) << 1);
}

/* FUN_0040ce44: PAL overlay. Block start s (1-based) lands on VGA 16+(s-1). */
static void apply_pal_overlay(u8 pal6[768], const u8 *pal, size_t palSize, int baseIdx) {
    if (!pal || palSize < 2) return;
    int n = pal[0];
    if (palSize < 1 + (size_t)n * 33) {
        logw("PAL too small: %zu < %d", palSize, 1 + n * 33);
        return;
    }
    for (int blk = 0; blk < n; blk++) {
        const u8 *p = pal + 1 + blk * 33;
        int start = baseIdx + (int)p[0] - 1;
        for (int i = 0; i < 16; i++) {
            int idx = start + i;
            if (idx < 0 || idx >= 256) continue;
            snes15_to_dac6(rd16le(p + 1 + i * 2), pal6 + idx * 3);
        }
    }
}

/* FUN_0040dd52: 12 levels of fog, each colour's nearest among 10..245 -
 * towards white (FUN_0040ddc3), or in BANK, TOWER and COFFR, in steps of
 * 0x1c towards black (FUN_0040de98: the dark the torches light up). */
static void build_whiten(Level *lv) {
    bool dark = lv->exeIndex == LVL_BANK || lv->exeIndex == LVL_TOWER || lv->exeIndex == LVL_COFFR;
    int step = dark ? 0x1c : 0x10;
    u8 factor = 0xff;
    for (int lvl = 0; lvl < WHITEN_LEVELS; lvl++) {
        u8 *row = lv->whiten + lvl * 256;
        for (int c = 0; c < 256; c++) {
            i8 t[3];
            for (int k = 0; k < 3; k++)
                t[k] = dark ? (i8)((lv->pal6[c * 3 + k] * factor) >> 8)
                            : (i8)(0x3f - (u8)(((0x3f - lv->pal6[c * 3 + k]) & 0xff) * factor >> 8));
            u8 best = 0xff, bestIdx = 0xff;
            for (int j = 10; j < 246; j++) {
                u8 dist = 0;
                for (int k = 0; k < 3; k++) {
                    i8 dd = (i8)(t[k] - (i8)lv->pal6[j * 3 + k]);
                    dist = (u8)(dist + (dd < 0 ? -dd : dd));
                }
                if (dist < best) {
                    best = dist;
                    bestIdx = (u8)j;
                }
            }
            row[c] = bestIdx;
        }
        factor = (u8)(factor - step);
    }
}

static void build_palette(Level *lv, const BasePalette *base) {
    memcpy(lv->pal6, base->pal6, 768);
    if (g_legacyPalette) {
        /* JS tools: 8-bit ACTEND values, overlay at s-1, 5->8 bit replication. */
        u8 pal8[768];
        memcpy(pal8, base->actend8, 768);
        if (lv->pal.size >= 2) {
            int n = lv->pal.data[0];
            for (int blk = 0; blk < n && lv->pal.size >= 1 + (size_t)(blk + 1) * 33; blk++) {
                const u8 *p = lv->pal.data + 1 + blk * 33;
                for (int i = 0; i < 16; i++) {
                    int idx = (int)p[0] - 1 + i;
                    if (idx < 0 || idx >= 256) continue;
                    u16 v = rd16le(p + 1 + i * 2);
                    u8 r5 = v & 0x1f, g5 = (v >> 5) & 0x1f, b5 = (v >> 10) & 0x1f;
                    pal8[idx * 3] = (u8)((r5 << 3) | (r5 >> 2));
                    pal8[idx * 3 + 1] = (u8)((g5 << 3) | (g5 >> 2));
                    pal8[idx * 3 + 2] = (u8)((b5 << 3) | (b5 >> 2));
                }
            }
        }
        memcpy(lv->palette, pal8, 768);
        for (int i = 0; i < 768; i++) lv->pal6[i] = pal8[i] >> 2;
        return;
    }
    apply_pal_overlay(lv->pal6, lv->pal.data, lv->pal.size, PAL_TILE_BASE);
    for (int i = 0; i < 768; i++) lv->palette[i] = dac6_to_8(lv->pal6[i]);
}

/* Older saves may contain a previous renderer's fixed sprite colours.
 * Rebuild fog from the room's initial colours, including tiles inherited
 * from the parent room. Then put the saved colour cycles back in place. */
void level_refresh_sprite_palette(Level *lv, BasePalette *dac, const BasePalette *base) {
    enum { TILES = 3 * PAL_SPRITE_BASE };
    if (!memcmp(dac->pal6 + TILES, base->pal6 + TILES, sizeof dac->pal6 - TILES)) return;
    u8 tiles6[TILES], tiles8[TILES];
    memcpy(tiles6, lv->pal6, TILES);
    memcpy(tiles8, lv->palette, TILES);
    memcpy(dac->pal6 + TILES, base->pal6 + TILES, sizeof dac->pal6 - TILES);
    memcpy(dac->actend8 + TILES, base->actend8 + TILES, sizeof dac->actend8 - TILES);
    build_palette(lv, dac);
    build_whiten(lv);
    memcpy(lv->pal6, tiles6, TILES);
    memcpy(lv->palette, tiles8, TILES);
}

/* ── CYC colour cycling ─────────────────────────────────────────────────── */

static void parse_cycles(Level *lv) {
    const Blob *b = &lv->cyc;
    lv->numCycles = 0;
    if (b->size < 2) return;
    int n = rd16le(b->data);
    size_t pos = 2;
    for (int i = 0; i < n && i < MAX_CYCLES; i++) {
        if (pos + 6 > b->size) break;
        ColourCycle *c = &lv->cycles[lv->numCycles];
        c->period = rd16le(b->data + pos);
        c->countdown = c->period;
        c->start = PAL_TILE_BASE + b->data[pos + 2];
        c->dir = b->data[pos + 3];
        c->count = rd16le(b->data + pos + 4);
        c->offset = 0;
        pos += 6;
        if (c->count <= 0 || c->count > MAX_CYCLE_COLOURS || pos + (size_t)c->count * 2 > b->size) break;
        for (int k = 0; k < c->count; k++) snes15_to_dac6(rd16le(b->data + pos + k * 2), c->colours + k * 3);
        pos += (size_t)c->count * 2;
        lv->numCycles++;
    }
}

/* FUN_0040e043, once per frame. */
static void cycles_tick(Level *lv) {
    for (int i = 0; i < lv->numCycles; i++) {
        ColourCycle *c = &lv->cycles[i];
        if (--c->countdown >= 0) continue;
        c->countdown = c->period >> 1;
        int n3 = c->count * 3;
        if (c->dir == 0) {
            c->offset += 3;
            if (c->offset >= n3) c->offset = 0;
        } else {
            c->offset -= 3;
            if (c->offset < 0) c->offset += n3;
        }
        int src = c->offset;
        for (int k = 0; k < c->count; k++) {
            int idx = c->start + k;
            if (idx < 256) {
                memcpy(lv->pal6 + idx * 3, c->colours + src, 3);
                for (int j = 0; j < 3; j++) lv->palette[idx * 3 + j] = dac6_to_8(lv->pal6[idx * 3 + j]);
            }
            src += 3;
            if (src >= n3) src = 0;
        }
    }
}

/* ── Atom decoding ──────────────────────────────────────────────────────── */

static u8 *decode_atoms_4bpp(const u8 *car, size_t size, int *count) {
    int n = (int)(size / 32);
    *count = n;
    u8 *out = xcalloc((size_t)n * 64, 1);
    for (int a = 0; a < n; a++) {
        const u8 *src = car + (size_t)a * 32;
        u8 *dst = out + (size_t)a * 64;
        for (int y = 0; y < 8; y++) {
            u8 b0 = src[y * 2], b1 = src[y * 2 + 1];
            u8 b2 = src[16 + y * 2], b3 = src[16 + y * 2 + 1];
            for (int x = 0; x < 8; x++) {
                int bit = 7 - x;
                dst[y * 8 + x] = (u8)(((b0 >> bit) & 1) | (((b1 >> bit) & 1) << 1) |
                                      (((b2 >> bit) & 1) << 2) | (((b3 >> bit) & 1) << 3));
            }
        }
    }
    return out;
}

static u8 *decode_atoms_2bpp(const u8 *fcl, size_t size, int *count) {
    int n = (int)(size / 16);
    *count = n;
    u8 *out = xcalloc((size_t)n * 64, 1);
    for (int a = 0; a < n; a++) {
        const u8 *src = fcl + (size_t)a * 16;
        u8 *dst = out + (size_t)a * 64;
        for (int y = 0; y < 8; y++) {
            u8 b0 = src[y * 2], b1 = src[y * 2 + 1];
            for (int x = 0; x < 8; x++) {
                int bit = 7 - x;
                dst[y * 8 + x] = (u8)(((b0 >> bit) & 1) | (((b1 >> bit) & 1) << 1));
            }
        }
    }
    return out;
}

/* ── Parallax tilemaps ──────────────────────────────────────────────────── */

/* FUN_0040c857 / FUN_0040cab9: the file holds up to four 32x32 pages which
 * the game expands into a 64x64 map. `mode` (TET w8/w9 & 3) is the SNES
 * screen-size: 0 = 32x32, 1 = 64x32, 2 = 32x64, 3 = 64x64; the remaining
 * area repeats, exactly like SNES tilemap mirroring. */
static void parse_parallax(ParallaxLayer *pl, const Blob *map, int mode, u16 constSpeed, const Blob *speedFile,
                           int vscale) {
    memset(pl, 0, sizeof *pl);
    pl->vscale = vscale;
    pl->forceBlend = -1;
    if (map->size < 2048) return;

    int pages = (int)(map->size / 2048);
    int pagesX = (mode & 1) ? 2 : 1;
    int pagesY = (mode & 2) ? 2 : 1;
    pl->pagesX = pagesX;
    pl->pagesY = pagesY;
    pl->cols = PARALLAX_ROWS;
    pl->rows = PARALLAX_ROWS;
    pl->entries = xcalloc((size_t)pl->cols * pl->rows, sizeof(u16));
    for (int r = 0; r < pl->rows; r++) {
        for (int c = 0; c < pl->cols; c++) {
            int px = (c / 32) % pagesX, py = (r / 32) % pagesY;
            int page = py * pagesX + px;
            if (page >= pages) page = page % pages;
            size_t idx = (size_t)page * 1024 + (size_t)(r % 32) * 32 + (c % 32);
            pl->entries[r * pl->cols + c] = rd16le(map->data + idx * 2);
        }
    }

    /* FUN_0040baa0: TET word != 0xFFFF -> constant for all 64 rows, else file. */
    if (constSpeed != 0xffff) {
        for (int i = 0; i < PARALLAX_ROWS; i++) pl->speed[i] = constSpeed;
    } else {
        int n = (int)(speedFile->size / 2);
        for (int i = 0; i < PARALLAX_ROWS; i++) pl->speed[i] = i < n ? rd16le(speedFile->data + i * 2) : 0;
    }
}

/* FUN_0040d1f4: auto-scroll speeds indexed by HDA/HDF bits 10-15 (table at 0x42cf98). */
static const int AUTO_SCROLL[17] = {0, 1, 2, 3, 4, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96};

static void layer_tick(ParallaxLayer *pl) {
    for (int i = 0; i < PARALLAX_ROWS; i++) {
        u16 s = pl->speed[i];
        if ((s & 0xfc00) == 0) continue;
        if ((i16)s < 0) s = (u16)-s;
        int idx = (s >> 10) & 0x3f;
        pl->autoOff[i] = (i16)(pl->autoOff[i] + (idx < 17 ? AUTO_SCROLL[idx] : 0));
    }
}

/* FUN_0040e0d6, once per frame. Frame 0 names the animation's own atoms:
 * once it has moved on, they keep the last frame it showed. */
static void pats_tick(Level *lv) {
    for (int i = 0; i < lv->numPats; i++) {
        PatAnim *a = &lv->pats[i];
        if (--a->countdown >= 0) continue;
        a->countdown = 0x11 - a->speed;
        if (!lv->patHold || a->frame != 0) a->frame++;
        if (a->frame >= a->numFrames) a->frame = 0;
        int src = a->src[a->frame & 7];
        for (int k = 0; k < a->count; k++) {
            if (a->dst + k >= lv->numAtoms4 || src + k >= lv->numAtoms4) break;
            lv->atomMap[a->dst + k] = lv->atomMap[src + k];
        }
    }
}

void level_tick(Level *lv, u32 tick) {
    cycles_tick(lv);
    pats_tick(lv);
    if (tick & 1) return;
    layer_tick(&lv->fg);
    layer_tick(&lv->bg);
}

/* ── Loading ────────────────────────────────────────────────────────────── */

static Blob read_blob(const Assets *a, const char *level, const char *ext) {
    char name[32];
    snprintf(name, sizeof name, "%s.%s", level, ext);
    Blob b = {0};
    b.data = assets_read(a, name, &b.size);
    if (!b.data) b.size = 0;
    return b;
}

static Blob read_blob_with_parent(const Assets *a, const char *level, const char *parent, const char *ext,
                                  bool *usedParent) {
    Blob b = read_blob(a, level, ext);
    if (b.size == 0 && parent) {
        free(b.data);
        b = read_blob(a, parent, ext);
        if (usedParent && b.size) *usedParent = true;
    }
    return b;
}

static void build_col_map(Level *lv);

/* FUN_0040bede / FUN_0040c2e0: count, then 14 words per animation: speed,
 * first frame, bytes to swap, where to (both in the file's units), frames,
 * 8 frame offsets into the file; the first offset is where the atoms start. */
static void parse_pats(Level *lv) {
    const u8 *d = lv->pat.data;
    size_t size = lv->pat.size;
    lv->atomMap = xcalloc((size_t)lv->numAtoms4 + (size > 30 ? size / 32 : 0) + 1, sizeof(u16));
    for (int i = 0; i < lv->numAtoms4; i++) lv->atomMap[i] = (u16)i;
    if (size < 30) return;
    int n = rd16le(d);
    if (n <= 0 || 2 + (size_t)n * 28 > size) return;
    int gfx = rd16le(d + 2 + 10);
    if ((size_t)gfx > size) return;
    int carN = lv->numAtoms4, extra = (int)((size - (size_t)gfx) >> 5);
    u8 *all = xcalloc((size_t)(carN + extra) * 64, 1);
    memcpy(all, lv->atoms4, (size_t)carN * 64);
    int got = 0;
    u8 *ex = decode_atoms_4bpp(d + gfx, (size_t)extra * 32, &got);
    memcpy(all + (size_t)carN * 64, ex, (size_t)got * 64);
    free(ex);
    free(lv->atoms4);
    lv->atoms4 = all;
    lv->numAtoms4 = carN + extra;
    for (int i = carN; i < lv->numAtoms4; i++) lv->atomMap[i] = (u16)i;
    for (int i = 0; i < n && lv->numPats < MAX_PATS; i++) {
        const u8 *e = d + 2 + i * 28;
        PatAnim *a = &lv->pats[lv->numPats++];
        a->speed = rd16le(e);
        a->countdown = 0;
        a->frame = rd16le(e + 2);
        a->count = rd16le(e + 4) >> 5;
        a->dst = rd16le(e + 6) >> 4;
        a->numFrames = rd16le(e + 8);
        for (int k = 0; k < 8; k++) a->src[k] = ((rd16le(e + 10 + k * 2) - gfx) >> 5) + carN;
    }
}

bool level_load(Level *lv, const Assets *a, const char *name, const BasePalette *base) {
    memset(lv, 0, sizeof *lv);
    snprintf(lv->name, sizeof lv->name, "%s", name);
    lv->exeIndex = level_exe_index(name);
    const char *parent = level_tileset_parent(name);
    bool usedParent = false;

    /* The status screens, wider bonus rooms and PC-only corrections
     * need companion resources. Do not fetch PC versions of ROM layers. */
    bool board = lv->exeIndex == LVL_GAMES || lv->exeIndex < 0;
    bool bonus = lv->exeIndex >= 29;
    if (rom_only(a)) {
        if (!cartridge_standalone_level(lv, a->rom)) {
            level_free(lv);
            return false;
        }
    } else {
    lv->col = read_blob(a, name, "COL");
    lv->hda = read_blob(a, name, "HDA");
    lv->hdf = read_blob(a, name, "HDF");
    lv->cyc = read_blob(a, name, "CYC");
    lv->sen = read_blob(a, name, "SEN");
    if (!a->rom || board || bonus) {
        lv->tet = read_blob(a, name, "TET");
        lv->map = read_blob(a, name, "MAP");
        lv->pal = read_blob(a, name, "PAL");
    }
    if (!a->rom || board) {
        lv->dfd = read_blob(a, name, "DFD");
        lv->dav = read_blob(a, name, "DAV");
    }
    if (!a->rom || bonus) lv->psd = read_blob_with_parent(a, name, parent, "PSD", &usedParent);
    if (!a->rom) {
        lv->car = read_blob_with_parent(a, name, parent, "CAR", &usedParent);
        lv->fcl = read_blob_with_parent(a, name, parent, "4CL", &usedParent);
    } else {
        if (parent && !bonus) usedParent = true;
        if (!cartridge_level(lv,a->rom)) {
            logw("%s: unable to read native SNES assets",name);
            level_free(lv);
            return false;
        }
    }
    }
    snprintf(lv->tileSet, sizeof lv->tileSet, "%s", usedParent && parent ? parent : name);

    if (lv->tet.size < 32 || lv->map.size == 0 || lv->psd.size == 0 || lv->car.size == 0) {
        logw("%s: missing TET/MAP/PSD/CAR", name);
        level_free(lv);
        return false;
    }

    const u8 *t = lv->tet.data;
    u16 davSpeed = rd16le(t + 0), davV = rd16le(t + 2);
    u16 dfdSpeed = rd16le(t + 4), dfdV = rd16le(t + 6);
    lv->scrollX = rd16le(t + 8);
    lv->scrollY = rd16le(t + 10);
    lv->widthBlocks = rd16le(t + 12);
    lv->heightBlocks = rd16le(t + 14);
    int dfdMode = rd16le(t + 16) & 3, davMode = rd16le(t + 18) & 3;
    int numBlocks = lv->widthBlocks * lv->heightBlocks;
    if (numBlocks <= 0 || numBlocks > MAX_BLOCKS || 30 + (size_t)numBlocks * 2 > lv->tet.size) {
        logw("%s: bad TET block layout %dx%d", name, lv->widthBlocks, lv->heightBlocks);
        level_free(lv);
        return false;
    }
    for (int i = 0; i < numBlocks; i++) lv->blockTable[i] = (u8)(rd16le(t + 30 + i * 2) & 0xff);

    lv->widthTiles = lv->widthBlocks * BLOCK_TILES;
    lv->heightTiles = lv->heightBlocks * BLOCK_TILES;
    lv->widthPx = lv->widthBlocks * BLOCK_PX;
    lv->heightPx = lv->heightBlocks * BLOCK_PX;

    if (!rom_only(a)) lv->pat = read_blob(a, lv->tileSet, "PAT");
    lv->atoms4 = decode_atoms_4bpp(lv->car.data, lv->car.size, &lv->numAtoms4);
    parse_pats(lv);
    if (lv->fcl.size) lv->atoms2 = decode_atoms_2bpp(lv->fcl.data, lv->fcl.size, &lv->numAtoms2);

    build_palette(lv, base);
    build_whiten(lv);
    parse_cycles(lv);

    parse_parallax(&lv->fg, &lv->dfd, dfdMode, dfdSpeed, &lv->hdf, dfdV);
    parse_parallax(&lv->bg, &lv->dav, davMode, davSpeed, &lv->hda, davV);
    lv->bg.canBlend = true;
    /* FUN_0040d819: TOWER/COFFR blend every row, CROSSING/PALACE/GAMES none
     * (their auto-scrolling rows are drawn opaque: PALACE's clouds sit on
     * lilac sky, not on the backdrop colour - checked against the real game). */
    /* The cartridge's London mist also covers the player. Its rows
     * lack the PC auto-scroll flags used to detect translucency. */
    if (lv->exeIndex == LVL_TOWER || lv->exeIndex == LVL_COFFR || (rom_only(a) && lv->exeIndex == 3))
        lv->bg.forceBlend = 1;
    if (lv->exeIndex == 1 || lv->exeIndex == 0x10 || lv->exeIndex == 0xc) lv->bg.forceBlend = 0;
    build_col_map(lv);
    if (rom_only(a) && lv->exeIndex == 0) {
        /* Align the final hut with the 28-pixel-wide player. The upper
         * wall was one tile early and both eaves were hollow, blocking
         * the route to the tenth star. */
        for (int y = 3; y <= 7; y++) {
            level_col_set(lv, 220, y, 0);
            for (int x = 221; x <= 223; x++) level_col_set(lv, x, y, 2);
        }
        for (int x = 222; x <= 224; x++) {
            level_col_set(lv, x, 8, 2);
            if (x != 222) level_col_set(lv, x, 9, 2);
        }
    }
    if (rom_only(a) && lv->exeIndex == 14) {
        /* Nile arches have a flat collision tile beneath each sloped
         * end. Leave the ramp exposed and mark the deck as a landing
         * surface for falling blocks. The first span tile is passable
         * from below, like the other one-way platforms. */
        for (int x = 0; x < lv->widthTiles; x++) {
            if (level_col(lv, x, 9) != 10) continue;
            int tile = level_map_entry(lv, x, 9) & 0x3fff;
            if (tile == 0xbe0) level_col_set(lv, x, 9, 0);
            if (tile == 0xbe8 && x && (level_map_entry(lv, x - 1, 9) & 0x3fff) == 0xbe8)
                level_col_set(lv, x, 9, 0xea);
        }
    }
    return true;
}

static void blob_free(Blob *b) {
    free(b->data);
    b->data = NULL;
    b->size = 0;
}

void level_free(Level *lv) {
    Blob *blobs[] = {&lv->tet, &lv->map, &lv->psd, &lv->car, &lv->fcl, &lv->col, &lv->pal,
                     &lv->dfd, &lv->dav, &lv->hda, &lv->hdf, &lv->cyc, &lv->sen, &lv->pat};
    for (size_t i = 0; i < sizeof blobs / sizeof blobs[0]; i++) blob_free(blobs[i]);
    free(lv->atoms4);
    free(lv->atomMap);
    free(lv->atoms2);
    free(lv->fg.entries);
    free(lv->bg.entries);
    free(lv->colMap);
    memset(lv, 0, sizeof *lv);
}

static int block_index(const Level *lv, int tx, int ty) {
    if (tx < 0 || ty < 0 || tx >= lv->widthTiles || ty >= lv->heightTiles) return -1;
    int block = lv->blockTable[(ty / BLOCK_TILES) * lv->widthBlocks + (tx / BLOCK_TILES)];
    return block * 256 + (ty % BLOCK_TILES) * BLOCK_TILES + (tx % BLOCK_TILES);
}

u16 level_map_entry(const Level *lv, int tx, int ty) {
    int i = block_index(lv, tx, ty);
    if (i < 0 || (size_t)i * 2 + 2 > lv->map.size) return 0;
    return rd16le(lv->map.data + (size_t)i * 2);
}

/* FUN_0040c5d0: de-block the COL file into one map and apply the EXE's fixes */
static void build_col_map(Level *lv) {
    lv->colSize = lv->widthTiles * lv->heightTiles;
    lv->colMap = xcalloc((size_t)(lv->colSize ? lv->colSize : 1), 1);
    for (int ty = 0; ty < lv->heightTiles; ty++)
        for (int tx = 0; tx < lv->widthTiles; tx++) {
            int i = block_index(lv, tx, ty);
            if (i >= 0 && (size_t)i < lv->col.size) lv->colMap[ty * lv->widthTiles + tx] = lv->col.data[i];
        }
    static const struct { int level, off; u8 v; } FIX[] = {
        {0x10, 0x21d3, 0xea}, {0x10, 0x21d6, 0xea}, {0x10, 0x2233, 0xea}, {0x10, 0x2236, 0xea}, {0x10, 0x96, 2},
        {0x13, 0x1e9f, 0xea},
    };
    for (size_t k = 0; k < sizeof FIX / sizeof FIX[0]; k++)
        if (lv->exeIndex == FIX[k].level && FIX[k].off < lv->colSize) lv->colMap[FIX[k].off] = FIX[k].v;
    if (lv->exeIndex == 1) /* CROSSING: ground under the two landing stages */
        for (int k = 1; k <= 10; k++) {
            if (0x2657 + k < lv->colSize) lv->colMap[0x2657 + k] = 0x0a;
            if (0x2707 + k < lv->colSize) lv->colMap[0x2707 + k] = 0x0a;
        }
}

u8 level_col(const Level *lv, int tx, int ty) {
    int i = ty * lv->widthTiles + tx;
    if (!lv->colMap || i < 0 || i >= lv->colSize) return 0;
    return lv->colMap[i];
}

void level_col_set(Level *lv, int tx, int ty, u8 v) {
    int i = ty * lv->widthTiles + tx;
    if (lv->colMap && i >= 0 && i < lv->colSize) lv->colMap[i] = v;
}

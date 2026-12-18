#ifndef AO_LEVEL_H
#define AO_LEVEL_H

#include "assets.h"

/*
 * Level data as shipped in OBELIX.EPF. Runtime
 * semantics (palette layout, TET words, parallax, fog) come from the
 * decompiled OBELIXW.EXE.
 *
 *   TET  header: w0 = DAV scroll speed (or 0xFFFF = load .HDA), w1 = DAV
 *        vertical factor (8.8), w2/w3 = same for DFD/.HDF, w6/w7 = size in
 *        blocks, w8 = DFD page layout, 30+ = block table
 *   MAP  blocks of 16x16 tiles, u16 per tile: flip(2) | PSD byte offset(14)
 *   PSD  4 x u16 per tile (2x2 atoms): vflip|hflip|subpal(4)|atom(10)
 *   CAR  4bpp 8x8 atoms, 32 bytes each (MAP + DFD layers)
 *   4CL  2bpp 8x8 atoms, 16 bytes each (DAV layer only)
 *   COL  1 byte collision per tile, same block layout as MAP
 *   PAL  overlay: N x (1-based start, 16 x SNES15); start 1 = VGA entry 16
 *   DFD  8x8 tilemap, u16: vflip|hflip|prio|subpal(3)|atom(10), 4bpp
 *   DAV  8x8 tilemap, same bits, 2bpp atoms; translucent rows use the
 *        whiten table (fog)
 *   HDA/HDF per-row u16: bits 0-9 = horizontal speed (8.8 of camera),
 *        bits 10-15 = auto-scroll index (nonzero also = translucent row)
 *
 * VGA palette layout (FUN_0040b7fb / FUN_0040ce44 / FUN_0040d945):
 *   0-15    system colours (10-15 constant from the EXE)
 *   16-143  level tiles: 8 sub-palettes of 16 (PAL overlay)
 *   144-245 sprite palette (constant table in the EXE)
 *   tile colour = 16 + subpal*16 + pixel (4bpp), 16 + subpal*4 + pixel (2bpp)
 */

#define TILE_PX 16
#define BLOCK_TILES 16
#define BLOCK_PX (TILE_PX * BLOCK_TILES)
#define ATOM_PX 8
#define MAX_BLOCKS 256
#define PAL_TILE_BASE 16
#define PAL_SPRITE_BASE 144
#define PARALLAX_ROWS 64
#define WHITEN_LEVELS 12

typedef struct {
    u8 *data;
    size_t size;
} Blob;

typedef struct {
    u16 *entries;    /* cols*rows, de-paged into row-major order */
    int cols, rows;  /* in atoms (always 64x64 after page expansion) */
    int pagesX, pagesY; /* page layout from TET mode */
    u16 speed[PARALLAX_ROWS]; /* per layer row: bits 0-9 speed, 10-15 auto-scroll idx */
    i16 autoOff[PARALLAX_ROWS];
    int vscale;      /* vertical camera factor, 8.8 */
    bool canBlend;   /* DAV only */
    int forceBlend;  /* -1 = per row, 0 = never, 1 = always (level overrides) */
} ParallaxLayer;

#define MAX_CYCLES 8
#define MAX_CYCLE_COLOURS 16

/* CYC record (FUN_0040df49): a palette range that rotates every `period`
 * frames (half that after the first step, as the game does). */
typedef struct {
    int period, countdown, offset;
    int start, count, dir;
    u8 colours[MAX_CYCLE_COLOURS * 3]; /* 6-bit */
} ColourCycle;

#define MAX_PATS 8

/* The punchable scenery is part of MAP, separate from the solid tiles. */
enum { TOWER_DOORS = 15, VAULT_BLOCKS = 11 };
typedef struct {
    int x, y, reward;
    bool broken;
} Breakable;

typedef struct {
    int speed, countdown, frame, count, dst, numFrames;
    int src[8];
} PatAnim;

typedef struct {
    char name[16];
    char tileSet[16];
    int exeIndex;    /* index in the EXE level table, -1 if unknown */

    Blob tet, map, psd, car, fcl, col, pal, dfd, dav, hda, hdf, cyc, sen, pat;

    int widthBlocks, heightBlocks;
    u8 blockTable[MAX_BLOCKS];
    int widthTiles, heightTiles;
    int widthPx, heightPx;
    u16 scrollX, scrollY; /* TET w4/w5: initial camera position */

    int numAtoms4;   /* CAR atoms, then the PAT ones */
    int numAtoms2;   /* 4CL atoms */
    u8 *atoms4;      /* numAtoms4 * 64 pixel values 0..15 */
    u8 *atoms2;      /* numAtoms2 * 64 pixel values 0..3 */

    u8 pal6[768];    /* VGA DAC palette, 6-bit components (what the game holds) */
    u8 palette[768]; /* display palette, RGB888 */
    u8 whiten[WHITEN_LEVELS * 256]; /* fog lookup: whiten[level*256 + colour] */

    ParallaxLayer fg; /* DFD */
    ParallaxLayer bg; /* DAV */

    ColourCycle cycles[MAX_CYCLES];
    int numCycles;

    /* PAT (FUN_0040bede): tile animations. Their atoms follow the CAR ones
     * (numAtoms4 counts them); each swaps `count` atoms from `dst` on
     * through its frames (FUN_0040e0d6). Only the upright and the mirrored
     * atom are swapped: a tile drawn upside down keeps the original atom. */
    PatAnim pats[MAX_PATS];
    int numPats;
    u16 *atomMap;    /* numAtoms4: the atom an upright atom index shows */
    bool patHold;    /* 0x42dd04: animations stop at their frame 0 (RUGBY's quiet crowd) */

    /* Collision as the game holds it (FUN_0040c5d0, 0x42cba0): one byte per
     * tile, row-major, widthTiles wide, with the EXE's per-level patches.
     * Entities write into it (breakable blocks, barriers). */
    u8 *colMap;
    int colSize;
    Breakable targets[TOWER_DOORS];
    int numTargets, targetHeight;
    bool vaultOpen;
} Level;

/* Base palette: system entries 0-15 and sprite entries 144-245. Read from
 * the game EXE when available (exact), else from ACTEND.LBM's CMAP. */
typedef struct {
    u8 pal6[768];
    u8 actend8[768]; /* raw ACTEND.LBM CMAP bytes, legacy mode only */
    bool fromExe;
} BasePalette;

bool base_palette_load(BasePalette *bp, const Assets *a);

extern const char *const LEVEL_NAMES[];
extern const int LEVEL_COUNT;

/* Set from the environment (AO_LEGACY_PALETTE=1) to reproduce the palette
 * mapping of the JS reference tools (no +16 offset, 5->8 bit replication,
 * ACTEND base). Only for the regression test against their PNGs. */
extern bool g_legacyPalette;

int level_exe_index(const char *name);
const char *level_exe_name(int idx);
const char *level_tileset_parent(const char *name);

bool level_load(Level *lv, const Assets *a, const char *name, const BasePalette *base);
void level_free(Level *lv);
void level_refresh_sprite_palette(Level *lv, BasePalette *dac, const BasePalette *base);

/* Advance per-frame state (auto-scrolling parallax rows). */
void level_tick(Level *lv, u32 tick);

u16 level_map_entry(const Level *lv, int tx, int ty);
/* Collision byte of a tile. As in the EXE only the index into the whole map
 * is range-checked: a column past the right edge reads the next row. */
u8 level_col(const Level *lv, int tx, int ty);
void level_col_set(Level *lv, int tx, int ty, u8 v);

#endif

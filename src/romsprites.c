#include "romrules.h"
#include "cartridge.h"
#include "sprite.h"

/* Palette slots are independent of the tile overlays. Player palettes
 * are the two 16-colour sets loaded into OBJ groups 6 and 7. */
static const unsigned palettes[] = {0x17cb8d, 0x17cb6b, 0x17d2b9, 0x17da6d,
                                    0x17d077, 0x17d275, 0x17dbbf + 2, 0x17cebd};

void cartridge_palette(BasePalette *bp, const u8 *rom) {
    static const u8 ui[][3] = {{13, 19, 33},    {29, 46, 74},   {252, 246, 214}, {255, 199, 73},
                               {108, 223, 171}, {255, 111, 94}, {74, 96, 124}};
    memcpy(bp->actend8 + 3, ui, sizeof ui);
    for (size_t i = 3; i < 3 + sizeof ui; i++)
        bp->pal6[i] = bp->actend8[i] >> 2;
    for (int k = 0; k <= 7; k++)
        for (int i = 0; i < 16; i++) {
            if (k == 7 && !i) continue;
            int idx = k == 7 ? rom_hud_index(i) : 144 + k * 16 + i;
            u16 color = rd16le(rom + palettes[k] + 2 * i);
            for (int c = 0; c < 3; c++) {
                u8 component = (color >> (c * 5)) & 31;
                bp->pal6[idx * 3 + c] = (component << 1) | (component >> 4);
                bp->actend8[idx * 3 + c] = (component << 3) | (component >> 2);
            }
        }
}

/* Translate native action/frame numbers to LoROM pose numbers. The 65816
 * uploads pairs of planar tiles from a different bank for each hero. */
typedef struct {
    u8 n;
    u16 frames[16];
} MotionFrames;
static const MotionFrames hero_frames[2][45] = {
    {
        {8, {1, 4, 5, 6, 7, 8, 2, 3}},                                     /* OSTAND */
        {8, {50, 51, 52, 53, 54, 55, 56, 57}},                          /* OWALK */
        {8, {58, 59, 60, 61, 62, 63, 64, 65}},                          /* ORUN */
        {4, {177, 178, 179, 180}},                                      /* OBEHIT */
        {4, {88, 89, 90, 91}},                                          /* OCROUCH */
        {6, {112, 113, 114, 115, 116, 117}},                            /* OJUMP1 */
        {2, {130, 131}},                                                /* OJUMP2 */
        {6, {181, 182, 183, 184, 185, 186}},                            /* ODEATH */
        {5, {189, 134, 135, 127, 133}},                                 /* OJUMPS */
        {7, {136, 137, 138, 139, 5, 4, 1}},                           /* OPUNCHG */
        {6, {74, 75, 76, 77, 78, 79}},                                  /* OSKID */
        {3, {75, 76, 124}},                                             /* OTURN */
        {8, {263, 264, 265, 266, 267, 268, 269, 270}},                  /* OEFFECT1 */
        {3, {271, 272, 273}},                                           /* OEFFECT2 */
        {5, {160, 161, 162, 163, 164}},                                 /* OMIAM1 */
        {5, {160, 161, 167, 163, 164}},                                 /* OMIAM2 */
        {7, {170, 171, 172, 173, 174, 175, 176}},                       /* OMPUNCHA */
        {7, {171, 172, 173, 174, 175, 176, 6}},                         /* OMPUNCHG */
        {4, {140, 141, 142, 143}},                                      /* OPUNCHA */
        {6, {150, 151, 152, 153, 154, 155}},                            /* OSPUNCHA */
        {6, {144, 145, 146, 147, 148, 149}},                            /* OSPUNCHG */
        {8, {66, 67, 68, 69, 70, 71, 72, 73}},                          /* OBALLRUN */
        {3, {192, 193, 194}},                                           /* OBTRY */
        {8, {96, 97, 98, 99, 96, 97, 98, 99}},                          /* OCLIMB1 */
        {5, {222, 223, 131, 225, 130}},                                 /* OGETUP */
        {8, {144, 147, 249, 250, 251, 252, 253, 254}},                  /* OJAVELO1 */
        {2, {39, 40}},                                                  /* OJAVELO2 */
        {4, {116, 117, 118, 119}},                                      /* OJUMPF1 */
        {5, {189, 134, 135, 127, 133}},                                 /* OJUMPS */
        {7, {207, 201, 202, 203, 204, 205, 206}},                       /* OKICK1 */
        {8, {100, 101, 102, 103, 104, 105, 106, 107}},                  /* OPUSH */
        {8, {58, 241, 242, 243, 244, 245, 246, 247}},                   /* ORUNJAVE */
        {7, {127, 211, 211, 212, 212, 133, 213}},                       /* ORUNPASS */
        {6, {80, 75, 82, 83, 84, 85}},                                  /* OSKIDBAL */
        {4, {128, 129, 130, 131}},                                      /* OSNOW */
        {2, {197, 233}},                                                /* OSQUASH */
        {6, {208, 210, 209, 209, 210, 210}},                            /* OSTDPASS */
        {8, {192, 215, 216, 217, 218, 219, 220, 221}},                  /* OTRIP1 */
        {8, {4, 5, 6, 7, 8, 7, 6, 5}},                            /* OWAIT1 */
        {8, {188, 22, 23, 24, 25, 26, 6, 7}},                           /* OWAIT2 */
        {4, {188, 22, 34, 35}},                                         /* OWAIT3 */
        {12, {1, 4, 5, 22, 39, 40, 40, 40, 40, 39, 5, 4}}, /* OWAIT4A */
        {12, {22, 23, 24, 25, 26, 25, 23, 22, 5, 4, 1, 1}},             /* OWAIT4B */
        {4, {119, 120, 121, 119}},                                      /* OLAND */
        {7, {226, 227, 228, 229, 230, 231, 232}},                       /* OBOAT */
    },
    {
        {5, {1, 8, 9, 3, 2}},               /* ASTAND */
        {10, {30, 31, 32, 33, 34, 35, 36, 37, 38, 39}}, /* AWALK */
        {8, {40, 41, 42, 43, 44, 45, 46, 47}},          /* ARUN */
        {3, {165, 166, 167}},                           /* ABEHIT */
        {4, {70, 71, 72, 73}},                          /* ACROUCH */
        {6, {98, 99, 100, 101, 102, 103}},              /* AJUMP1 */
        {2, {105, 106}},                                /* AJUMP2 */
        {7, {171, 172, 169, 178, 179, 180, 181}},       /* ADEATH */
        {6, {109, 110, 111, 112, 113, 114}},            /* AJUMPS */
        {5, {122, 123, 124, 125, 126}},                 /* APUNCHG */
        {3, {56, 58, 60}},                              /* ASKID */
        {1, {68}},                                      /* ATURN */
        {8, {245, 246, 247, 248, 249, 250, 251, 252}},  /* AEFFECT1 */
        {8, {245, 246, 247, 248, 249, 250, 251, 252}},  /* AEFFECT2 */
        {8, {150, 151, 152, 154, 156, 154, 156, 154}},  /* AMIAM1 */
        {4, {153, 154, 155, 156}},                      /* AMIAM2 */
        {7, {142, 143, 144, 145, 146, 147, 148}},       /* AMPUNCHA */
        {8, {142, 143, 144, 145, 146, 147, 148, 149}},  /* AMPUNCHG */
        {5, {122, 123, 124, 125, 126}},                 /* APUNCHA */
        {4, {141, 133, 134, 135}},                      /* ASPUNCHA */
        {4, {132, 133, 134, 135}},                      /* ASPUNCHG */
        {8, {48, 49, 50, 51, 52, 53, 54, 55}},          /* ABALLRUN */
        {6, {186, 187, 188, 189, 190, 191}},            /* ABTRY */
        {8, {80, 81, 82, 83, 80, 81, 82, 83}},          /* ACLIMB1 */
        {5, {215, 215, 215, 215, 216}},                 /* AGETUP */
        {8, {239, 235, 236, 237, 238, 239, 239, 239}},  /* AJAVELO1 */
        {4, {239, 240, 241, 242}},                      /* AJAVELO2 */
        {2, {104, 105}},                                /* AJUMPF1 */
        {6, {109, 110, 111, 112, 113, 114}},            /* AJUMPS */
        {8, {192, 193, 194, 195, 196, 197, 198, 199}},  /* AKICK1 */
        {10, {84, 85, 86, 86, 87, 88, 89, 86, 90, 91}}, /* APUSH */
        {8, {227, 228, 229, 230, 231, 232, 233, 234}},  /* ARUNJAVE */
        {3, {205, 206, 230}},                           /* ARUNPASS */
        {3, {62, 63, 64}},                              /* ASKIDBAL */
        {4, {119, 120, 121, 120}},                      /* ASNOW */
        {2, {156, 156}},                                /* ASQUASH */
        {3, {203, 204, 10}},                            /* ASTDPASS */
        {8, {207, 208, 209, 210, 211, 212, 213, 214}},  /* ATRIP1 */
        {2, {1, 1}},                                    /* AWAIT1 */
        {4, {8, 9, 8, 1}},                           /* AWAIT2 */
        {2, {22, 23}},                                  /* AWAIT3 */
        {4, {8, 20, 21, 20}},                         /* AWAIT4A */
        {10, {1, 4, 5, 6, 7, 6, 5, 4, 1, 1}},      /* AWAIT4B */
        {4, {116, 117, 118, 116}},                      /* ALAND */
        {7, {217, 218, 219, 220, 221, 222, 223}},       /* ABOAT */
    },
};

u8 rom_pixel(const u8 *tile, int x, int y) {
    const u8 *row = tile + 2 * y;
    int k = 7 - x;
    return ((row[0] >> k) & 1) | (((row[1] >> k) & 1) << 1) | (((row[16] >> k) & 1) << 2) |
           (((row[17] >> k) & 1) << 3);
}

static void indexed_bank(SprBank *b, int n, int w, int h) {
    *b = (SprBank){.numFrames = n, .indexed = true, .size = (size_t)n * w * h};
    b->frames = xcalloc(n, sizeof *b->frames);
    b->data = xcalloc(1, b->size);
    for (int i = 0; i < n; i++)
        b->frames[i] = (SprFrame){w, h, (u32)(w * h * i)};
}

bool rom_hero_bank(SprBank *bank, const u8 *rom, int hero, int action) {
    if ((unsigned)action >= 45 || (unsigned)hero > 1) return false;
    const MotionFrames *m = &hero_frames[hero][action];
    int cols = hero ? 3 : 4, dim = 16 * cols;
    indexed_bank(bank, m->n, dim, dim);
    for (int f = 0; f < m->n; f++) {
        unsigned pose = m->frames[f];
        if (pose >= (hero ? 253u : 274u)) continue;
        const u8 *pairs = rom + (hero ? 0x5b683 + 54 * pose : 0x20000 + 96 * pose);
        u8 *out = bank->data + bank->frames[f].offset;
        for (int j = 0; j < cols * cols; j++)
            for (int part = 0; part < 4; part++) {
                /* Two VRAM rows hold eight 16x16 objects. Asterix's ninth
                 * object occupies its own pair of rows, without padding on disk. */
                int pair = 2 * (j / 8) * 8 + j % 8 + (part / 2) * (j == 8 && hero ? 1 : 8);
                const u8 *ref = pairs + 3 * pair;
                size_t a =
                    (hero ? 0x80000 : 0xa8000) + ref[2] * 32768u + (rd16le(ref) & 0x7fff) + 32 * (part & 1);
                if (a > CARTRIDGE_SIZE - 32) {
                    spr_free(bank);
                    return false;
                }
                int x0 = j % cols * 16 + (part & 1) * 8, y0 = j / cols * 16 + (part / 2) * 8;
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x++) {
                        u8 v = rom_pixel(rom + a, x, y);
                        if (v) out[(y0 + y) * dim + x0 + x] = 144 + hero * 16 + v;
                    }
            }
    }
    return true;
}

/* Each entry in the object directory provides a bank of metasprites
 * and its own 15-bit palette. Remap to the shared indexed framebuffer. */
static size_t object_ptr(const u8 *p) {
    return (rd16le(p) & 32767) + ((size_t)(p[2] & 127) << 15);
}

static void object_colors(u8 map[16], const u8 *rom, size_t pal) {
    /* Keep direct palette indices when this set is already resident. */
    for (int k = 0; k < 7; k++) {
        if (pal != palettes[k]) continue;
        for (int i = 1; i < 16; i++) map[i] = 144 + k * 16 + i;
        return;
    }
    BasePalette bp = {0};
    cartridge_palette(&bp, rom);
    for (int i = 1; i < 16; i++) {
        int best = INT32_MAX;
        unsigned c = rd16le(rom + pal + 2 * i);
        for (int j = 144; j < 256; j++) {
            if (j % 16 == 0) continue;
            int err = 0;
            for (int k = 0; k < 3; k++) {
                int delta = (int)((c >> (k * 5)) & 31) - (bp.pal6[j * 3 + k] >> 1);
                err += delta * delta;
            }
            if (err < best) {
                best = err;
                map[i] = (u8)j;
            }
        }
    }
}

/* Directory +0 gives the frame commands. Usually tile offsets refer to
 * that same resource. With a nonzero +4 they index a separate tile pool,
 * shared for example by all the Roman shields, heads and weapons. */
typedef struct {
    Blob frames, pool;
} ObjectSource;

static Blob object_resource(const u8 *rom, size_t addr) {
    if (!addr || addr > CARTRIDGE_SIZE - 18) return (Blob){0};
    size_t raw = CARTRIDGE_SIZE - addr;
    return cartridge_resource(rom, addr, raw < 32768 ? raw : 32768);
}

static void object_free(ObjectSource *s) {
    free(s->frames.data);
    free(s->pool.data);
    *s = (ObjectSource){0};
}

static bool object_load(ObjectSource *s, const u8 *rom, const u8 *ref) {
    size_t pool = object_ptr(ref + 4);
    s->frames = object_resource(rom, object_ptr(ref));
    if (pool) s->pool = object_resource(rom, pool);
    if (!s->frames.size || !s->frames.data[0] || (pool && !s->pool.size)) {
        object_free(s);
        return false;
    }
    return true;
}

static bool object_render(u8 *out, int width, int height, int shiftY, const ObjectSource *s, int frame,
                          const u8 map[16]) {
    const Blob *src = &s->frames, *tiles = s->pool.data ? &s->pool : src;
    if (!src->size || frame < 0 || frame >= src->data[0]) return false;
    size_t off = 1;
    for (int i = 0; i < frame; i++) {
        if (off >= src->size) return false;
        off += 1 + 5 * src->data[off];
    }
    if (off >= src->size) return false;
    int count = src->data[off++];
    if (off + count * 5 > src->size) return false;
    for (int j = count - 1; j >= 0; j--) {
        const u8 *cmd = src->data + off + 5 * j;
        int x0 = width / 2 + (i8)cmd[0], y0 = height + shiftY + (i8)cmd[1];
        int flags = cmd[2], dim = (flags & 1) ? 16 : 8;
        size_t start = rd16le(cmd + 3);
        if (start + dim * dim / 2 > tiles->size) continue;
        for (int y = 0; y < dim; y++)
            for (int x = 0; x < dim; x++) {
                int dx = x0 + x, dy = y0 + y;
                if ((unsigned)dx >= (unsigned)width || (unsigned)dy >= (unsigned)height) continue;
                int u = (flags & 64) ? dim - 1 - x : x, v = (flags & 128) ? dim - 1 - y : y;
                u8 c = rom_pixel(tiles->data + start + 32 * (u / 8 + 2 * (v / 8)), u & 7, v & 7);
                if (c) out[dy * width + dx] = map[c];
            }
    }
    return true;
}
/* Presentation screens own their palettes. Keep the object's original
 * indices instead of finding approximate colours in the gameplay palette. */
bool rom_scene_bank(SprBank *b, const u8 *rom, int object, int base) {
    if ((unsigned)object >= 166) return false;
    ObjectSource src = {0};
    if (!object_load(&src, rom, rom + 0x9511 + object * 16)) return false;
    if (src.frames.data[0] > 64) {
        object_free(&src);
        return false;
    }
    u8 map[16];
    for (int i = 0; i < 16; i++) map[i] = base + i;
    indexed_bank(b, src.frames.data[0], 96, 64);
    for (int i = 0; i < b->numFrames; i++)
        object_render(b->data + b->frames[i].offset, 96, 64, 0, &src, i, map);
    object_free(&src);
    return true;
}

typedef struct {
    int count;
    u16 pose[40];
} ObjectSet;
#define OBJ(bank, frame) ((bank) * 256 + (frame))
static const ObjectSet objects[] = {
    {16,
     {OBJ(72, 0), OBJ(72, 1), OBJ(72, 2), OBJ(72, 3), OBJ(71, 0), OBJ(71, 1), OBJ(75, 1), OBJ(75, 0),
      OBJ(75, 3), OBJ(73, 0), OBJ(73, 1), OBJ(73, 2), OBJ(73, 1), OBJ(74, 0), OBJ(65, 1),
      OBJ(65, 0)}}, /* VILLAGE */
    {35,
     {OBJ(142, 0), OBJ(142, 1), OBJ(142, 2), OBJ(142, 3), OBJ(142, 4), OBJ(141, 0), OBJ(143, 0),
      OBJ(144, 0), OBJ(139, 0), OBJ(145, 0), OBJ(146, 0), OBJ(147, 0), OBJ(148, 0), OBJ(149, 0),
      OBJ(140, 0), OBJ(151, 0), OBJ(151, 1), OBJ(151, 2), OBJ(126, 0), OBJ(126, 1), OBJ(126, 2),
      OBJ(126, 3), OBJ(126, 4), OBJ(137, 0), OBJ(137, 1), OBJ(137, 2), OBJ(124, 0), OBJ(124, 1),
      OBJ(124, 2), OBJ(135, 0), OBJ(135, 1), OBJ(135, 2), OBJ(123, 0), OBJ(150, 0), OBJ(150, 0)}}, /* BONUS */
    {25,
     {OBJ(15, 6), OBJ(15, 0), OBJ(15, 1), OBJ(15, 2), OBJ(15, 3), OBJ(15, 4), OBJ(15, 5),
      OBJ(13, 1), OBJ(13, 0), OBJ(13, 2), OBJ(6, 0), OBJ(6, 1), OBJ(6, 2), OBJ(5, 0),
      OBJ(5, 1), OBJ(5, 2), OBJ(7, 1), OBJ(7, 0), OBJ(7, 2), OBJ(9, 1), OBJ(9, 0),
      OBJ(9, 2), OBJ(9, 3), OBJ(22, 0), OBJ(125, 0)}}, /* ROMANS1 */
    {9,
     {OBJ(55, 0), OBJ(55, 0), OBJ(55, 0), OBJ(55, 0), OBJ(55, 0), OBJ(55, 0), OBJ(55, 4), OBJ(55, 5),
      OBJ(55, 7)}},                                                                /* BUSHY1 */
    {6, {OBJ(57, 0), OBJ(57, 1), OBJ(57, 2), OBJ(57, 3), OBJ(57, 4), OBJ(57, 0)}}, /* BUSHY2 */
    {6, {OBJ(64, 0), OBJ(64, 1), OBJ(64, 2), OBJ(64, 3), OBJ(64, 4), OBJ(64, 5)}}, /* BOAR1 */
    {9,
     {OBJ(64, 0), OBJ(64, 1), OBJ(64, 2), OBJ(64, 3), OBJ(64, 11), OBJ(64, 5), OBJ(64, 6), OBJ(64, 7),
      OBJ(64, 8)}},                                                                     /* BOAR2 */
    {3, {OBJ(25, 2), OBJ(25, 3), OBJ(25, 10)}}, /* WHIPPY1 */
    {3, {OBJ(25, 0), OBJ(25, 1), OBJ(25, 4)}}, /* WHIPPY2 */
    {3, {OBJ(25, 5), OBJ(25, 6), OBJ(25, 7)}}, /* WHIPPY3 */
    {2, {OBJ(25, 8), OBJ(25, 9)}}, /* WHIPPY4 */
    {7, {OBJ(3, 0), OBJ(0, 0), OBJ(4, 0), OBJ(0, 0), OBJ(4, 0), OBJ(0, 0), OBJ(3, 0)}}, /* BOAT */
    {6, {OBJ(30, 0), OBJ(30, 1), OBJ(30, 2), OBJ(30, 3), OBJ(30, 4), OBJ(30, 5)}},      /* FISH1 */
    {4, {OBJ(36, 0), OBJ(36, 1), OBJ(36, 2), OBJ(36, 3)}},                              /* SPLASH */
    {14,
     {OBJ(49, 0), OBJ(49, 0), OBJ(49, 0), OBJ(49, 0), OBJ(49, 6), OBJ(49, 5), OBJ(49, 6), OBJ(49, 7),
      OBJ(49, 9), OBJ(49, 8), OBJ(49, 0), OBJ(49, 11), OBJ(49, 12), OBJ(49, 13)}}, /* ROMBAREL */
    {6, {OBJ(35, 0), OBJ(35, 0), OBJ(35, 0), OBJ(35, 0), OBJ(35, 0), OBJ(35, 0)}}, /* BARREL1 */
    {14,
     {OBJ(24, 10), OBJ(24, 11), OBJ(24, 12), OBJ(24, 14), OBJ(24, 15), OBJ(24, 16), OBJ(24, 0),
      OBJ(24, 1), OBJ(24, 2), OBJ(24, 5), OBJ(24, 9), OBJ(24, 6), OBJ(24, 7), OBJ(24, 8)}}, /* CENT1 */
    {6, {OBJ(46, 3), OBJ(46, 4), OBJ(46, 12), OBJ(46, 5), OBJ(46, 13), OBJ(46, 14)}}, /* BANDIT1 */
    {4, {OBJ(46, 6), OBJ(46, 3), OBJ(46, 7), OBJ(46, 3)}}, /* BANDIT2 */
    {5, {OBJ(46, 12), OBJ(46, 5), OBJ(46, 1), OBJ(46, 0), OBJ(46, 2)}}, /* BANDIT3 */
    {1, {OBJ(46, 8)}}, /* BANDIT5 */
    {6, {OBJ(46, 9), OBJ(46, 10), OBJ(46, 11), OBJ(46, 13), OBJ(46, 14), UINT16_MAX}}, /* BANDIT6 */
    {2, {OBJ(58, 0), OBJ(58, 1)}},                                                 /* TRAP1 */
    {5, {OBJ(51, 0), OBJ(51, 1), OBJ(51, 2), OBJ(51, 3), OBJ(51, 4)}},             /* TRONC1 */
    {4, {OBJ(32, 0), OBJ(32, 1), OBJ(32, 2), OBJ(32, 3)}},                         /* TRONC2A */
    {4, {OBJ(32, 0), OBJ(32, 1), OBJ(32, 2), OBJ(32, 3)}},                         /* TRONC2B */
    {4, {OBJ(32, 0), OBJ(32, 1), OBJ(32, 2), OBJ(32, 3)}},                         /* TRONC2C */
    {4, {OBJ(53, 0), OBJ(53, 1), OBJ(53, 2), OBJ(53, 3)}},                         /* HORSE */
    {8,
     {OBJ(52, 0), OBJ(52, 1), OBJ(52, 2), OBJ(52, 3), OBJ(52, 4), OBJ(52, 5), OBJ(52, 6),
      OBJ(52, 7)}},                                        /* CAVALIER */
    {4, {OBJ(52, 0), OBJ(52, 1), OBJ(52, 2), OBJ(52, 3)}}, /* CHAR */
    {3, {OBJ(45, 0), OBJ(45, 1), OBJ(45, 2)}},             /* SPECTATE */
    {21,
     {OBJ(78, 0),  OBJ(78, 1),  OBJ(78, 2),  OBJ(78, 3),  OBJ(78, 4),  OBJ(78, 5),  OBJ(78, 6),  OBJ(78, 7),
      OBJ(78, 8),  OBJ(78, 9),  OBJ(78, 10), OBJ(78, 11), OBJ(78, 12), OBJ(78, 13), OBJ(78, 14), OBJ(78, 15),
      OBJ(78, 16), OBJ(78, 17), OBJ(78, 18), OBJ(78, 19), OBJ(78, 20)}},                       /* SQUIRREL */
    {7, {OBJ(62, 0), OBJ(62, 1), OBJ(62, 2), OBJ(62, 3), OBJ(62, 4), OBJ(62, 5), OBJ(62, 3)}}, /* ROMSNOW */
    {13,
     {OBJ(54, 0), OBJ(54, 1), OBJ(54, 2), OBJ(54, 3), OBJ(54, 4), OBJ(54, 5), OBJ(54, 6), OBJ(54, 7),
      OBJ(54, 8), OBJ(54, 9), OBJ(54, 10), OBJ(54, 11), OBJ(54, 12)}}, /* ROMTENT */
    {3, {OBJ(20, 0), OBJ(20, 0), OBJ(20, 2)}},                         /* PILLUM */
    {5, {OBJ(19, 0), OBJ(19, 1), OBJ(19, 2), OBJ(19, 3), OBJ(19, 4)}}, /* BRANCH */
    {3, {OBJ(19, 0), OBJ(19, 0), OBJ(19, 2)}},                         /* ROMLAC */
    {12,
     {OBJ(115, 0), OBJ(115, 1), OBJ(115, 2), OBJ(115, 3), OBJ(115, 4), OBJ(115, 5), OBJ(115, 6), OBJ(115, 7),
      OBJ(115, 8), OBJ(115, 9), OBJ(115, 10), OBJ(115, 11)}}, /* EAGLE1 */
    {12,
     {OBJ(50, 0), OBJ(50, 1), OBJ(50, 2), OBJ(50, 3), OBJ(50, 9), OBJ(50, 5), OBJ(50, 6), OBJ(50, 7),
      OBJ(50, 16), OBJ(50, 10), OBJ(50, 10), OBJ(50, 11)}}, /* PIRATEP */
    {16,
     {OBJ(33, 0), OBJ(33, 1), OBJ(33, 2), OBJ(33, 3), OBJ(33, 4), OBJ(33, 5), OBJ(33, 6), OBJ(33, 7),
      OBJ(33, 8), OBJ(33, 9), OBJ(33, 10), OBJ(33, 11), OBJ(33, 12), OBJ(33, 13), OBJ(33, 14),
      OBJ(33, 15)}}, /* FISHMAN */
    {9,
     {OBJ(37, 0), OBJ(37, 1), OBJ(37, 2), OBJ(37, 3), OBJ(37, 4), OBJ(37, 5), OBJ(38, 0),
      OBJ(38, 1), OBJ(38, 2)}}, /* SEAGULL */
    {21,
     {OBJ(31, 0),  OBJ(31, 1),  OBJ(31, 2),  OBJ(31, 3),  OBJ(31, 4),  OBJ(31, 5),  OBJ(31, 6),
      OBJ(31, 7),  OBJ(31, 8),  OBJ(31, 9),  OBJ(31, 10), OBJ(31, 11), OBJ(31, 12), OBJ(31, 13),
      OBJ(31, 14), OBJ(31, 15), OBJ(31, 16), OBJ(31, 17), OBJ(31, 18), OBJ(31, 19), OBJ(31, 20)}}, /* JUG */
    {6, {OBJ(117, 0), OBJ(117, 1), OBJ(117, 2), OBJ(117, 3), OBJ(117, 4), OBJ(117, 5)}}, /* BEE */
    {6, {OBJ(114, 1), OBJ(114, 2), OBJ(114, 3), OBJ(114, 4), OBJ(114, 0), OBJ(114, 5)}}, /* GUARD */
    {11,
     {OBJ(112, 0), OBJ(112, 1), OBJ(112, 2), OBJ(112, 3), OBJ(112, 4), OBJ(112, 5), OBJ(112, 6), OBJ(112, 7),
      OBJ(112, 8), OBJ(112, 9), OBJ(112, 10)}}, /* RUNROMAN */
    {11,
     {OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3), OBJ(113, 4), OBJ(113, 5), OBJ(113, 6), OBJ(113, 7),
      OBJ(113, 8), OBJ(113, 9), OBJ(113, 10)}}, /* RUNGREEK */
    {8,
     {OBJ(114, 0), OBJ(114, 1), OBJ(114, 2), OBJ(114, 3), OBJ(114, 4), OBJ(114, 5), OBJ(114, 6),
      OBJ(114, 7)}},                                                               /* NORMJAV */
    {6, {OBJ(8, 2), OBJ(8, 1), OBJ(8, 0), OBJ(8, 3), OBJ(15, 6), OBJ(15, 3)}}, /* ROMANS4 */
    {19,
     {OBJ(28, 0), OBJ(27, 1), OBJ(27, 2), OBJ(27, 3), OBJ(27, 4), OBJ(27, 5), OBJ(27, 6), OBJ(28, 0),
      OBJ(27, 8), OBJ(27, 9), OBJ(27, 10), OBJ(27, 11), OBJ(28, 0), OBJ(26, 0), OBJ(26, 1), OBJ(26, 2),
      OBJ(27, 16), OBJ(27, 17), OBJ(27, 18)}}, /* PLATFORM */
    {3, {OBJ(32, 0), OBJ(32, 1), OBJ(32, 2)}}, /* BALANCE */
    {13,
     {OBJ(103, 0), OBJ(103, 1), OBJ(103, 2), OBJ(103, 11), OBJ(103, 3), OBJ(103, 4), OBJ(103, 10),
      OBJ(103, 5), OBJ(103, 6), OBJ(103, 7), OBJ(103, 12), OBJ(103, 8), OBJ(103, 9)}}, /* DOG */
    {17,
     {OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3), OBJ(113, 4), OBJ(113, 5), OBJ(113, 6), OBJ(113, 7),
      OBJ(113, 0), OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3), OBJ(113, 4), OBJ(113, 5), OBJ(83, 0),
      OBJ(113, 16)}}, /* BOY */
    {8,
     {OBJ(104, 0), OBJ(104, 1), OBJ(104, 6), OBJ(104, 7), OBJ(104, 10), OBJ(104, 2), OBJ(104, 3),
      OBJ(104, 4)}}, /* ROMEGYPT */
    {26, {OBJ(105, 0),  OBJ(105, 1),  OBJ(105, 2),  OBJ(105, 3),  OBJ(105, 4),  OBJ(105, 5),  OBJ(105, 6),
          OBJ(105, 7),  OBJ(105, 8),  OBJ(105, 0),  OBJ(105, 1),  OBJ(105, 2),  OBJ(105, 3),  OBJ(105, 4),
          OBJ(105, 5),  OBJ(105, 15), OBJ(105, 16), OBJ(105, 17), OBJ(105, 18), OBJ(105, 19), OBJ(105, 20),
          OBJ(105, 21), OBJ(105, 22), OBJ(105, 23), OBJ(108, 0),  OBJ(105, 25)}}, /* SCULPTER */
    {11,
     {OBJ(68, 5), OBJ(68, 6), OBJ(68, 0), OBJ(68, 1), OBJ(68, 7), OBJ(68, 8), OBJ(68, 2), OBJ(68, 9),
      OBJ(68, 3), OBJ(68, 4), OBJ(68, 10)}},                                                   /* TONTO */
    {7, {OBJ(70, 5), OBJ(70, 6), OBJ(70, 0), OBJ(70, 1), OBJ(70, 1), OBJ(70, 1), OBJ(70, 1)}}, /* BARRELP */
    {15,
     {OBJ(107, 0), OBJ(107, 1), OBJ(107, 2), OBJ(107, 3), OBJ(107, 4), OBJ(107, 5), OBJ(107, 6), OBJ(107, 7),
      OBJ(107, 8), OBJ(107, 9), OBJ(107, 10), OBJ(107, 11), OBJ(107, 13), OBJ(107, 13),
      OBJ(107, 14)}},                                                                    /* TOURNEV */
    {6, {OBJ(107, 3), OBJ(107, 3), OBJ(107, 3), OBJ(107, 3), OBJ(107, 3), OBJ(107, 3)}}, /* BLOCKSLI */
    {12,
     {OBJ(36, 0), OBJ(36, 1), OBJ(36, 2), OBJ(36, 3), OBJ(36, 4), OBJ(36, 5), OBJ(36, 6), OBJ(36, 7),
      OBJ(36, 8), OBJ(36, 9), OBJ(36, 10), OBJ(36, 11)}}, /* BIGSPLSH */
    {1, {OBJ(51, 0)}},                                    /* BOATWOOD */
    {14,
     {OBJ(61, 0), OBJ(61, 1), OBJ(61, 2), OBJ(61, 3), OBJ(61, 4), OBJ(61, 5), OBJ(61, 6), OBJ(61, 7),
      OBJ(61, 8), OBJ(61, 9), OBJ(61, 10), OBJ(61, 11), OBJ(61, 12), OBJ(61, 13)}},            /* OLDWOMAN */
    {7, {OBJ(33, 0), OBJ(33, 1), OBJ(33, 3), OBJ(33, 4), OBJ(33, 5), OBJ(33, 2), OBJ(33, 6)}}, /* PIRATE */
    {16,
     {OBJ(1, 0), OBJ(1, 1), OBJ(1, 2), OBJ(1, 3), OBJ(63, 0), OBJ(63, 1), OBJ(63, 2), OBJ(63, 3), OBJ(1, 0),
      OBJ(1, 1), OBJ(1, 2), OBJ(1, 3), OBJ(17, 3), OBJ(17, 1), OBJ(17, 1), OBJ(17, 3)}}, /* ROCKS */
    {10,
     {OBJ(76, 0), OBJ(76, 1), OBJ(76, 2), OBJ(76, 3), OBJ(76, 4), OBJ(76, 5), OBJ(76, 6), OBJ(76, 7),
      OBJ(76, 8), OBJ(76, 9)}}, /* LAMPS */
    {12,
     {OBJ(119, 0), OBJ(119, 1), OBJ(119, 21), OBJ(119, 21), OBJ(119, 21), OBJ(119, 21), OBJ(119, 20),
      OBJ(119, 16), OBJ(119, 21), OBJ(119, 9), OBJ(119, 10), OBJ(119, 11)}},                    /* CATAROMA */
    {2, {OBJ(119, 0), OBJ(119, 26)}},                                                           /* CATAROMB */
    {4, {OBJ(119, 0), OBJ(119, 1), OBJ(119, 2), OBJ(119, 3)}},                                  /* CATAPALA */
    {7, {OBJ(31, 0), OBJ(31, 2), OBJ(144, 0), OBJ(31, 1), OBJ(31, 4), OBJ(31, 5), OBJ(31, 6)}}, /* SACK */
    {19,
     {OBJ(109, 0), OBJ(109, 1), OBJ(109, 2), OBJ(109, 3), OBJ(109, 4), OBJ(109, 5), OBJ(110, 1), OBJ(110, 2),
      OBJ(110, 3), OBJ(110, 4), OBJ(110, 5), OBJ(110, 5), OBJ(110, 5), OBJ(110, 6), OBJ(110, 7), OBJ(110, 8),
      OBJ(110, 9), OBJ(110, 10), OBJ(110, 0)}},                                          /* SCULPT2 */
    {4, {OBJ(100, 0), OBJ(100, 1), OBJ(100, 2), OBJ(100, 3)}},                           /* OBSTACL */
    {4, {OBJ(96, 0), OBJ(96, 1), OBJ(96, 2), OBJ(96, 3)}},                               /* ARBITRE */
    {6, {OBJ(102, 0), OBJ(102, 1), OBJ(102, 2), OBJ(102, 3), OBJ(102, 4), OBJ(102, 5)}}, /* ASSOME */
    {16,
     {OBJ(93, 0), OBJ(93, 1), OBJ(93, 2), OBJ(93, 3), OBJ(93, 4), OBJ(93, 5), OBJ(93, 6), OBJ(93, 7),
      OBJ(93, 8), OBJ(93, 9), OBJ(93, 10), OBJ(93, 11), OBJ(93, 12), OBJ(93, 13), OBJ(93, 14),
      OBJ(93, 15)}},    /* ANGLE */
    {1, {OBJ(118, 0)}}, /* HAIE */
    {1, {OBJ(93, 0)}},  /* KICK */
    {8,
     {OBJ(98, 0), OBJ(98, 1), OBJ(98, 2), OBJ(98, 3), OBJ(96, 2), OBJ(96, 2), OBJ(96, 0),
      OBJ(96, 0)}},                /* PODIUMX */
    {2, {OBJ(92, 0), OBJ(92, 1)}}, /* READYGOX */
    {24, {OBJ(44, 0),  OBJ(44, 1),  OBJ(44, 2),  OBJ(44, 3),  OBJ(44, 4),  OBJ(44, 5),
          OBJ(44, 6),  OBJ(44, 7),  OBJ(44, 8),  OBJ(44, 9),  OBJ(44, 10), OBJ(44, 11),
          OBJ(44, 12), OBJ(44, 13), OBJ(44, 14), OBJ(44, 15), OBJ(44, 16), OBJ(44, 17),
          OBJ(44, 18), OBJ(44, 19), OBJ(44, 20), OBJ(44, 21), OBJ(44, 22), OBJ(44, 23)}}, /* RUGINFOX */
    {1, {OBJ(79, 0)}},                                                                    /* BARREL */
    {4, {OBJ(99, 0), OBJ(99, 5), OBJ(99, 4), OBJ(99, 7)}},                                /* BULL1 */
    {4, {OBJ(99, 4), OBJ(99, 5), OBJ(99, 6), OBJ(99, 7)}},                                /* BULL2 */
    {4, {OBJ(99, 11), OBJ(99, 11), OBJ(99, 2), OBJ(99, 3)}},                              /* BULL3 */
    {1, {OBJ(99, 0)}},                                                                    /* BULL4 */
    {11,
     {OBJ(40, 0), OBJ(42, 2), OBJ(40, 2), OBJ(40, 3), OBJ(40, 4), OBJ(42, 2), OBJ(40, 6), OBJ(40, 7),
      OBJ(40, 8), OBJ(40, 9), OBJ(40, 10)}},                /* RUGBY1 */
    {4, {OBJ(41, 0), OBJ(40, 11), OBJ(41, 2), OBJ(41, 3)}}, /* RUGBY2 */
    {4, {OBJ(98, 0), OBJ(98, 1), OBJ(98, 2), OBJ(98, 3)}},  /* EQUIPE */
    {8,
     {OBJ(112, 0), OBJ(112, 1), OBJ(112, 2), OBJ(112, 3), OBJ(112, 4), OBJ(112, 5), OBJ(112, 6),
      OBJ(112, 7)}}, /* ROMJAV1 */
    {8,
     {OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3), OBJ(113, 4), OBJ(113, 5), OBJ(113, 6),
      OBJ(113, 7)}},                                                               /* GRECJAV1 */
    {4, {OBJ(112, 0), OBJ(112, 1), OBJ(112, 2), OBJ(112, 3)}},                     /* ROMJAV2 */
    {4, {OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3)}},                     /* GRECJAV2 */
    {6, {OBJ(47, 0), OBJ(47, 1), OBJ(47, 2), OBJ(47, 3), OBJ(81, 0), OBJ(81, 0)}}, /* RUGTOW1 */
    {4, {OBJ(127, 2), OBJ(127, 0), OBJ(127, 1), UINT16_MAX}}, /* EFFECT */
    {3, {OBJ(45, 4), OBJ(45, 4), OBJ(45, 2)}},                                     /* LONDWALL */
};
#undef OBJ

bool rom_object_bank(SprBank *b, const u8 *rom, int slot) {
    if (slot < 50 || slot > 142) return false;
    const ObjectSet *set = objects + (slot - 50);
    if (!set->count) return false;
    /* Leave room on either side of the anchor for extended spears and whips. */
    int width = slot == 52 ? 112 : slot >= 57 && slot <= 60 ? 224 : 96;
    indexed_bank(b, set->count, width, 80);
    int last = -1;
    ObjectSource src = {0};
    u8 map[16] = {0};
    for (int i = 0; i < set->count; i++) {
        int bank = set->pose[i] >> 8, frame = set->pose[i] & 255;
        if (set->pose[i] == UINT16_MAX) continue;
        if (bank != last) {
            object_free(&src);
            last = -1;
            const u8 *ref = rom + 0x9511 + bank * 16;
            size_t pal = object_ptr(ref + 8) + 2;
            if (pal > CARTRIDGE_SIZE - 32 || !object_load(&src, rom, ref)) continue;
            /* The soldiers' legs and bodies use the same in-game palette. */
            if (bank >= 5 && bank <= 15) pal = palettes[2];
            object_colors(map, rom, pal);
            last = bank;
        }
        if (bank == 142) {
            /* The coin has one layout. Every eight PAL frames the cartridge
             * replaces its single 8x8 tile in VRAM with the next face. */
            if (src.frames.size < 7 || frame >= 5) continue;
            size_t tile = rd16le(src.frames.data + 5);
            if (tile + 32 > src.frames.size) continue;
            memcpy(src.frames.data + tile, rom + 0x1795c3 + frame * 32, 32);
            frame = 0;
        }
        /* The shared draw list places Roman torsos 10 px above the feet.
         * Cartridge layouts already include that displacement and sit one
         * pixel lower than the leg anchor. Keep full-body poses separate. */
        int shiftY = 0;
        if (bank >= 5 && bank <= 8) shiftY = 11;
        if (bank == 9 && frame == 1) shiftY = 8;
        object_render(b->data + b->frames[i].offset, width, 80, shiftY, &src, frame % src.frames.data[0], map);
    }
    object_free(&src);
    return true;
}

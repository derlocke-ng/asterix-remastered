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
        {8, {249, 250, 251, 252, 253, 254, 255, 256}},                  /* OJAVELO1 */
        {2, {39, 40}},                                                  /* OJAVELO2 */
        {4, {116, 117, 118, 119}},                                      /* OJUMPF1 */
        {5, {189, 134, 135, 127, 133}},                                 /* OJUMPS */
        {7, {207, 201, 202, 203, 204, 205, 206}},                       /* OKICK1 */
        {8, {100, 101, 102, 103, 104, 105, 106, 107}},                  /* OPUSH */
        {10, {240, 241, 242, 243, 244, 245, 246, 247, 257, 248}},       /* ORUNJAVE */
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
        {8, {236, 237, 238, 17, 18, 1, 1, 1}},  /* AJAVELO1 */
        {4, {239, 240, 241, 242}},                      /* AJAVELO2 */
        {2, {104, 105}},                                /* AJUMPF1 */
        {6, {109, 110, 111, 112, 113, 114}},            /* AJUMPS */
        {8, {192, 193, 194, 195, 196, 197, 198, 199}},  /* AKICK1 */
        {10, {84, 85, 86, 86, 87, 88, 89, 86, 90, 91}}, /* APUSH */
        {10, {227, 228, 229, 230, 231, 232, 233, 234, 239, 235}}, /* ARUNJAVE */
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

static bool object_render(u8 *out, int width, int height, int shiftX, int shiftY, const ObjectSource *s,
                          int frame, const u8 map[16]) {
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
    bool complete = true;
    for (int j = count - 1; j >= 0; j--) {
        const u8 *cmd = src->data + off + 5 * j;
        int x0 = width / 2 + shiftX + (i8)cmd[0], y0 = height + shiftY + (i8)cmd[1];
        int flags = cmd[2], dim = (flags & 1) ? 16 : 8;
        size_t start = rd16le(cmd + 3);
        if (start + dim * dim / 2 > tiles->size) return false;
        for (int y = 0; y < dim; y++)
            for (int x = 0; x < dim; x++) {
                int dx = x0 + x, dy = y0 + y;
                int u = (flags & 64) ? dim - 1 - x : x, v = (flags & 128) ? dim - 1 - y : y;
                u8 c = rom_pixel(tiles->data + start + 32 * (u / 8 + 2 * (v / 8)), u & 7, v & 7);
                if (!c) continue;
                if ((unsigned)dx >= (unsigned)width || (unsigned)dy >= (unsigned)height)
                    complete = false;
                else
                    out[dy * width + dx] = map[c];
            }
    }
    return complete;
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
    for (int i = 0; i < 16; i++)
        map[i] = base + i;
    indexed_bank(b, src.frames.data[0], 96, 64);
    for (int i = 0; i < b->numFrames; i++)
        object_render(b->data + b->frames[i].offset, 96, 64, 0, 0, &src, i, map);
    object_free(&src);
    return true;
}

/* The simulation indexes the PC draw lists. Match each entry to a cartridge
 * pose and translate its hardware origin to our bottom-centred draw point.
 * AT offsets move the entire layout, including tiles below the origin.
 * BLANK is an intentional gap in a multi-part animation. */
typedef struct {
    u8 bank, frame;
    i8 x, y;
} ObjectPose;
typedef struct {
    int count;
    ObjectPose pose[40];
} ObjectSet;
#define AT(bank, frame, x, y) {bank, frame, x, y}
#define OBJ(bank, frame)      AT(bank, frame, 0, 0)
#define BLANK                 OBJ(UINT8_MAX, 0)
static const ObjectSet objects[] = {
    {16,
     {OBJ(72, 0), OBJ(72, 1), OBJ(72, 2), OBJ(72, 3), OBJ(71, 0), OBJ(71, 1), OBJ(75, 1), OBJ(75, 0),
      OBJ(75, 3), OBJ(73, 0), OBJ(73, 1), OBJ(73, 2), OBJ(73, 1), OBJ(74, 0), OBJ(65, 1),
      OBJ(65, 0)}}, /* VILLAGE */
    {35,
     {OBJ(142, 0), OBJ(142, 1), OBJ(142, 2), OBJ(142, 3), OBJ(142, 4), OBJ(141, 0), OBJ(143, 0),
      OBJ(144, 0), OBJ(139, 0), OBJ(145, 0), OBJ(146, 0), OBJ(147, 0), OBJ(148, 0), OBJ(149, 0),
      OBJ(140, 0), OBJ(151, 0), OBJ(151, 1), OBJ(151, 0), OBJ(126, 0), OBJ(126, 1), OBJ(126, 2),
      OBJ(126, 3), OBJ(126, 4), OBJ(137, 0), OBJ(137, 1), OBJ(137, 2), OBJ(124, 0), OBJ(124, 1),
      OBJ(124, 2), OBJ(135, 0), OBJ(135, 1), OBJ(135, 2), OBJ(123, 0), OBJ(150, 0), OBJ(150, 0)}}, /* BONUS */
    {25, {OBJ(15, 6),      OBJ(15, 0),      OBJ(15, 1),      OBJ(15, 2),      OBJ(15, 3),
          OBJ(15, 4),      OBJ(15, 5),      OBJ(13, 1),      OBJ(13, 0),      OBJ(13, 2),
          AT(6, 0, 0, 11), AT(6, 1, 0, 11), AT(6, 2, 0, 11), AT(5, 0, 0, 11), AT(5, 1, 0, 11),
          AT(5, 2, 0, 11), AT(7, 1, 0, 11), AT(7, 0, 0, 11), AT(7, 2, 0, 11), AT(9, 1, 0, 8),
          OBJ(9, 0),       OBJ(9, 2),       OBJ(9, 3),       OBJ(22, 0),      OBJ(125, 0)}}, /* ROMANS1 */
    {9,
     {AT(55, 0, 0, -1), AT(55, 1, 0, -1), AT(55, 2, 0, -1), AT(55, 3, 0, -1), AT(55, 0, 0, -1),
      AT(55, 1, 0, -1), AT(55, 4, 0, -1), AT(55, 5, 0, -1), AT(55, 6, 0, -1)}}, /* BUSHY1 */
    {6,
     {AT(55, 14, 0, -1), AT(55, 8, 0, -1), AT(55, 9, 0, -1), AT(55, 10, 0, -1), AT(55, 11, 0, -1),
      OBJ(57, 0)}}, /* BUSHY2 */
    {6,
     {AT(64, 0, 0, -2), AT(64, 1, 0, -2), AT(64, 2, 0, -2), AT(64, 3, 0, -2), AT(64, 4, 0, -2),
      AT(64, 5, 0, -2)}}, /* BOAR1 */
    {9,
     {AT(64, 6, 0, -2), AT(64, 6, 0, -2), AT(64, 6, 0, -2), AT(64, 11, 0, -2), AT(64, 12, 0, -2),
      AT(64, 13, 0, -2), AT(64, 7, 0, -12), AT(64, 0, 0, -2), AT(64, 1, 0, -2)}}, /* BOAR2 */
    {3, {OBJ(25, 2), OBJ(25, 3), OBJ(25, 10)}},                                   /* WHIPPY1 */
    {3, {OBJ(25, 0), OBJ(25, 1), OBJ(25, 4)}},                                    /* WHIPPY2 */
    {3, {OBJ(25, 5), OBJ(25, 6), OBJ(25, 7)}},                                    /* WHIPPY3 */
    {2, {OBJ(25, 8), OBJ(25, 9)}},                                                /* WHIPPY4 */
    {7,
     {AT(3, 1, 0, -4), AT(0, 1, 0, -4), AT(0, 0, 0, -4), AT(0, 2, 0, -4), AT(0, 0, 0, -4), AT(0, 3, 0, -4),
      AT(3, 3, 0, -4)}}, /* BOAT */
    {6,
     {AT(30, 0, 0, -20), AT(30, 1, 0, -20), AT(30, 2, 0, -20), AT(30, 3, 0, -20), AT(30, 4, 0, -20),
      AT(30, 5, 0, -20)}},                                                        /* FISH1 */
    {4, {AT(36, 0, 0, -3), AT(36, 1, 0, -9), AT(36, 2, 0, -1), AT(36, 3, 0, 5)}}, /* SPLASH */
    {14,
     {OBJ(49, 0), OBJ(49, 1), OBJ(49, 2), OBJ(49, 3), OBJ(49, 6), OBJ(49, 4), OBJ(49, 7), OBJ(49, 8),
      OBJ(49, 9), OBJ(49, 8), OBJ(49, 0), OBJ(49, 7), OBJ(49, 9), OBJ(49, 5)}},    /* ROMBAREL */
    {6, {OBJ(35, 0), OBJ(35, 1), OBJ(35, 2), OBJ(35, 3), OBJ(35, 4), OBJ(35, 5)}}, /* BARREL1 */
    {14,
     {OBJ(24, 10), OBJ(24, 11), OBJ(24, 12), OBJ(24, 14), OBJ(24, 15), OBJ(24, 16), OBJ(24, 0), OBJ(24, 1),
      OBJ(24, 2), OBJ(24, 5), OBJ(24, 9), OBJ(24, 6), OBJ(24, 7), OBJ(24, 8)}}, /* CENT1 */
    {6,
     {AT(46, 3, 0, -2), AT(46, 4, 0, -2), AT(46, 12, 0, -2), AT(46, 5, 0, -2), AT(46, 13, 0, -2),
      AT(46, 14, 0, -2)}},                                                         /* BANDIT1 */
    {4, {AT(46, 6, 0, -2), AT(46, 3, 0, -2), AT(46, 7, 0, -2), AT(46, 3, 0, -2)}}, /* BANDIT2 */
    {5,
     {AT(46, 12, 0, -2), AT(46, 5, 0, -2), AT(46, 1, 0, -2), AT(46, 0, 0, -2),
      AT(46, 2, 0, -2)}},    /* BANDIT3 */
    {1, {AT(46, 8, 0, -2)}}, /* BANDIT5 */
    {6,
     {AT(46, 9, 0, -2), AT(46, 10, 0, -2), AT(46, 11, 0, -2), AT(46, 13, 0, -2), AT(46, 14, 0, -2),
      BLANK}},                     /* BANDIT6 */
    {2, {OBJ(58, 0), OBJ(58, 1)}}, /* TRAP1 */
    {5,
     {AT(56, 6, -22, -2), AT(56, 7, -22, -2), AT(56, 8, -22, -2), AT(56, 9, -22, -2),
      AT(56, 10, -22, -2)}},                                                                 /* TRONC1 */
    {4, {AT(56, 0, -22, -2), AT(56, 1, -22, -2), AT(56, 2, -22, -2), AT(56, 5, -22, -2)}},   /* TRONC2A */
    {4, {AT(56, 5, -22, -2), AT(56, 4, -22, -2), AT(56, 11, -22, -2), AT(56, 12, -22, -2)}}, /* TRONC2B */
    {4, {AT(56, 13, 22, -2), AT(56, 3, 22, -2), AT(56, 11, 22, -2), AT(56, 4, 22, -2)}},     /* TRONC2C */
    {4, {AT(54, 0, 8, 0), AT(54, 1, 8, 0), AT(54, 2, 8, 0), AT(54, 3, 8, 0)}},               /* HORSE */
    {8,
     {AT(53, 0, -32, 3), AT(53, 1, -32, 5), AT(53, 2, -32, 5), AT(53, 3, -32, 5), AT(53, 4, -32, 5),
      AT(53, 5, -32, 5), AT(53, 6, -32, 5), AT(53, 7, -32, 5)}},                       /* CAVALIER */
    {4, {AT(52, 0, 0, -16), AT(52, 1, 0, -16), AT(52, 2, 0, -16), AT(52, 3, 0, -16)}}, /* CHAR */
    {3, {OBJ(43, 4), OBJ(43, 3), OBJ(43, 0)}},                                         /* SPECTATE */
    {21, {OBJ(78, 0),  OBJ(78, 1),        OBJ(78, 9),  OBJ(78, 2),  OBJ(78, 3),  OBJ(78, 10),
          OBJ(78, 4),  AT(78, 11, 0, -1), OBJ(78, 12), OBJ(78, 13), OBJ(78, 14), OBJ(78, 5),
          OBJ(78, 6),  OBJ(78, 15),       OBJ(78, 7),  OBJ(78, 16), OBJ(78, 8),  OBJ(78, 17),
          OBJ(78, 18), OBJ(78, 19),       BLANK}},                                             /* SQUIRREL */
    {7, {OBJ(62, 1), OBJ(62, 0), OBJ(62, 2), OBJ(62, 3), OBJ(62, 4), OBJ(62, 0), OBJ(62, 3)}}, /* ROMSNOW */
    {13,
     {AT(23, 0, 0, -19), AT(23, 1, 0, -19), AT(23, 2, 0, -19), AT(23, 3, 0, -19), AT(23, 4, 0, -19),
      AT(23, 5, 0, -19), AT(23, 6, 0, -19), AT(23, 7, 0, -19), AT(23, 8, 0, -19), AT(23, 9, 0, -19),
      AT(23, 10, 0, -19), AT(23, 11, 0, -19), BLANK}},                                /* ROMTENT */
    {3, {AT(21, 1, 0, -6), OBJ(20, 0), AT(21, 0, 0, -6)}},                            /* PILLUM */
    {5, {OBJ(59, 0), AT(59, 1, 0, -23), AT(59, 3, 0, -16), AT(59, 4, 0, -6), BLANK}}, /* BRANCH */
    {3, {OBJ(19, 0), OBJ(19, 1), BLANK}},                                             /* ROMLAC */
    {12,
     {AT(115, 0, 0, -2), AT(115, 1, 0, -5), AT(115, 2, 0, -14), AT(115, 3, 0, -17), AT(115, 4, 0, -8),
      AT(115, 6, 0, -11), OBJ(116, 3), OBJ(116, 4), OBJ(116, 0), OBJ(116, 1), OBJ(116, 2),
      BLANK}}, /* EAGLE1 */
    {12,
     {OBJ(50, 1), OBJ(50, 3), OBJ(50, 4), OBJ(50, 5), OBJ(50, 6), OBJ(50, 7), OBJ(50, 8), OBJ(50, 2),
      OBJ(50, 9), OBJ(50, 10), OBJ(50, 11), OBJ(50, 12)}}, /* PIRATEP */
    {16,
     {AT(66, 12, 0, -16), AT(66, 13, 0, -16), AT(66, 1, 0, -16), AT(66, 0, 0, -16), AT(66, 3, 0, -16),
      AT(66, 2, 0, -16), AT(66, 4, 0, -16), AT(66, 5, 0, -16), AT(66, 6, 0, -16), AT(66, 6, 0, -16),
      AT(66, 8, 0, -16), AT(66, 9, 0, -16), AT(66, 10, 0, -16), AT(66, 11, 0, -16), AT(67, 0, 0, -4),
      AT(67, 1, 0, -4)}}, /* FISHMAN */
    {9,
     {AT(37, 0, 0, -7), AT(37, 1, 0, -7), AT(37, 2, 0, -7), AT(37, 3, 0, -7), AT(37, 4, 0, -7),
      AT(37, 5, 0, -7), OBJ(38, 0), OBJ(38, 1), OBJ(38, 2)}}, /* SEAGULL */
    {21, {AT(83, 0, -9, 0), AT(83, 1, -9, 0), AT(83, 5, -9, 0), AT(83, 6, -9, 0), AT(83, 2, -9, 0),
          AT(83, 2, -9, 0), AT(83, 6, -9, 0), AT(83, 3, -9, 0), AT(83, 4, -9, 0), OBJ(84, 0),
          OBJ(84, 1),       OBJ(84, 2),       OBJ(84, 9),       OBJ(84, 7),       OBJ(84, 1),
          OBJ(84, 9),       OBJ(84, 8),       AT(84, 3, 0, -9), OBJ(84, 4),       AT(84, 5, 0, -3),
          AT(84, 6, 0, -1)}}, /* JUG */
    {6,
     {AT(117, 0, 0, -8), AT(117, 1, 0, -8), AT(117, 2, 0, -8), AT(117, 3, 0, -8), AT(117, 4, 0, -8),
      AT(117, 5, 0, -8)}},                                                               /* BEE */
    {6, {OBJ(114, 1), OBJ(114, 2), OBJ(114, 3), OBJ(114, 4), OBJ(114, 0), OBJ(114, 5)}}, /* GUARD */
    {11,
     {OBJ(85, 0), OBJ(85, 1), OBJ(85, 2), OBJ(85, 3), OBJ(85, 4), OBJ(85, 5), OBJ(85, 6), BLANK, OBJ(85, 8),
      OBJ(85, 8), OBJ(85, 7)}}, /* RUNROMAN */
    {11,
     {OBJ(87, 0), OBJ(87, 1), OBJ(87, 2), OBJ(87, 3), OBJ(87, 4), OBJ(87, 5), OBJ(87, 6), BLANK, OBJ(87, 8),
      OBJ(87, 8), OBJ(87, 7)}}, /* RUNGREEK */
    {8,
     {AT(91, 0, 0, -3), AT(91, 3, 12, -8), AT(91, 4, 14, -14), AT(91, 6, 25, -2), AT(91, 1, -17, -10),
      AT(91, 2, -14, -14), AT(91, 6, 18, -1), AT(91, 7, 18, -1)}}, /* NORMJAV */
    {6,
     {AT(8, 2, 0, 11), AT(8, 1, 0, 11), AT(8, 0, 0, 11), AT(8, 3, 0, 11), OBJ(15, 6),
      OBJ(15, 3)}}, /* ROMANS4 */
    {19,
     {AT(27, 0, 0, 2), OBJ(27, 1), AT(27, 2, 0, -8), AT(27, 3, 0, -15), AT(27, 4, 0, -16), AT(27, 5, 0, -2),
      AT(27, 6, 0, -1), AT(29, 0, 0, 1), AT(29, 1, 0, -5), AT(29, 2, 0, -15), AT(29, 3, 0, -22),
      AT(29, 4, 0, -24), OBJ(28, 0), OBJ(26, 0), OBJ(26, 1), OBJ(26, 2), BLANK, AT(27, 0, 0, -28),
      AT(28, 0, 0, -30)}},                     /* PLATFORM */
    {3, {OBJ(32, 0), OBJ(32, 1), OBJ(32, 2)}}, /* BALANCE */
    {13,
     {OBJ(103, 0), OBJ(103, 1), OBJ(103, 2), OBJ(103, 11), OBJ(103, 3), OBJ(103, 4), OBJ(103, 10),
      OBJ(103, 5), OBJ(103, 6), OBJ(103, 7), OBJ(103, 12), OBJ(103, 8), OBJ(103, 9)}}, /* DOG */
    {17,
     {OBJ(112, 0), OBJ(112, 1), OBJ(112, 2), OBJ(112, 3), OBJ(112, 4), OBJ(112, 5), OBJ(112, 6), OBJ(112, 7),
      OBJ(112, 8), OBJ(113, 0), OBJ(113, 1), OBJ(113, 2), OBJ(113, 3), OBJ(113, 4), OBJ(113, 5), OBJ(108, 0),
      OBJ(106, 0)}}, /* BOY */
    {8,
     {OBJ(104, 0), OBJ(104, 1), OBJ(104, 6), OBJ(104, 7), OBJ(104, 10), OBJ(104, 2), OBJ(104, 3),
      OBJ(104, 4)}}, /* ROMEGYPT */
    {26, {OBJ(105, 0),  OBJ(105, 1),  OBJ(105, 2),  OBJ(105, 3),  OBJ(105, 4),  OBJ(105, 5),  OBJ(105, 6),
          OBJ(105, 7),  OBJ(105, 8),  OBJ(105, 0),  OBJ(105, 1),  OBJ(105, 2),  OBJ(105, 3),  OBJ(105, 4),
          OBJ(105, 5),  OBJ(105, 15), OBJ(105, 16), OBJ(105, 17), OBJ(105, 18), OBJ(105, 19), OBJ(105, 20),
          OBJ(105, 21), OBJ(105, 22), OBJ(105, 23), OBJ(108, 0),  OBJ(105, 25)}}, /* SCULPTER */
    {11,
     {AT(68, 5, 0, -1), AT(68, 6, 0, -1), AT(68, 0, 0, -1), AT(68, 1, 0, -1), AT(68, 7, 0, -1),
      AT(68, 8, 0, -1), AT(68, 2, 0, -1), AT(68, 9, 0, -1), AT(68, 3, 0, -1), AT(68, 4, 0, -1),
      AT(68, 10, 0, -1)}},                                                                     /* TONTO */
    {7, {OBJ(70, 5), OBJ(70, 6), OBJ(70, 0), OBJ(70, 1), OBJ(70, 2), OBJ(70, 3), OBJ(70, 4)}}, /* BARRELP */
    {15,
     {AT(118, 0, -11, 0), AT(118, 2, -8, 0), AT(118, 4, -15, 0), AT(118, 4, -15, 0), AT(118, 5, -11, 0),
      AT(118, 6, -11, 0), AT(118, 7, 8, 0), AT(118, 8, 8, 0), AT(118, 9, 8, 0), AT(107, 4, 17, -6),
      AT(107, 5, 17, -7), AT(107, 6, 17, -7), AT(107, 4, -2, -6), AT(107, 7, -16, -10),
      AT(107, 8, -21, 0)}}, /* TOURNEV */
    {6,
     {AT(107, 2, 0, -9), AT(107, 2, 0, -9), AT(107, 2, 0, -9), AT(107, 1, 0, -6), AT(107, 1, 0, -6),
      AT(107, 0, 0, -1)}}, /* BLOCKSLI */
    {12,
     {AT(36, 0, 0, -3), AT(36, 1, 0, -16), AT(36, 2, 0, -20), AT(36, 3, 0, -19), AT(36, 4, 0, -13),
      AT(127, 1, 0, -47), AT(127, 2, 0, -3), AT(36, 0, 0, -19), AT(36, 2, 0, -33), AT(36, 3, 0, -35),
      AT(36, 4, 0, -36), AT(127, 1, 0, -47)}}, /* BIGSPLSH */
    {1, {OBJ(51, 0)}},                         /* BOATWOOD */
    {14,
     {AT(60, 0, 0, -27), AT(60, 1, 0, -27), AT(60, 2, 0, -27), AT(60, 4, 0, -27), AT(60, 5, 0, -27),
      AT(60, 6, 0, -27), AT(60, 7, 0, -27), AT(60, 9, 0, -27), AT(60, 5, 0, -27), AT(61, 0, 0, -2),
      AT(61, 1, 0, -2), AT(61, 2, 0, -2), AT(61, 3, 0, -2), AT(61, 4, 0, -2)}},                /* OLDWOMAN */
    {7, {OBJ(33, 0), OBJ(33, 1), OBJ(33, 3), OBJ(33, 4), OBJ(33, 5), OBJ(33, 2), OBJ(33, 6)}}, /* PIRATE */
    {16,
     {OBJ(1, 0), OBJ(1, 1), OBJ(1, 2), OBJ(1, 3), OBJ(63, 0), OBJ(63, 1), OBJ(63, 2), OBJ(63, 3), OBJ(34, 0),
      OBJ(34, 1), OBJ(34, 2), OBJ(34, 3), OBJ(17, 0), OBJ(17, 2), OBJ(17, 1), OBJ(17, 3)}}, /* ROCKS */
    {10,
     {OBJ(76, 9), OBJ(76, 8), OBJ(76, 5), OBJ(76, 7), OBJ(76, 1), OBJ(76, 2), OBJ(76, 0), OBJ(76, 3),
      OBJ(76, 4), AT(77, 0, 0, -4)}}, /* LAMPS */
    {12,
     {OBJ(119, 0), OBJ(119, 1), OBJ(119, 2), OBJ(119, 3), OBJ(119, 4), OBJ(119, 5), OBJ(119, 6), OBJ(119, 7),
      OBJ(119, 2), OBJ(119, 8), OBJ(119, 9), OBJ(119, 8)}},                  /* CATAROMA */
    {2, {OBJ(119, 11), OBJ(119, 12)}},                                       /* CATAROMB */
    {4, {AT(2, 2, 19, -58), BLANK, AT(2, 1, -12, -58), AT(2, 0, -60, -58)}}, /* CATAPALA */
    {7,
     {AT(31, 0, 0, -1), AT(31, 2, 0, -1), AT(31, 1, 0, -1), AT(31, 1, 0, -1), AT(31, 3, 0, -1),
      AT(31, 4, 0, -1), AT(31, 5, 0, -1)}}, /* SACK */
    {19,
     {OBJ(109, 0), OBJ(109, 1), OBJ(109, 2), OBJ(109, 3), OBJ(109, 4), OBJ(109, 5), OBJ(110, 1), OBJ(110, 2),
      OBJ(110, 3), OBJ(110, 4), OBJ(110, 5), OBJ(110, 5), OBJ(110, 5), OBJ(110, 6), OBJ(110, 7), OBJ(110, 8),
      OBJ(110, 9), OBJ(110, 10), OBJ(110, 0)}},                                          /* SCULPT2 */
    {4, {OBJ(100, 0), OBJ(100, 1), OBJ(100, 2), OBJ(100, 3)}},                           /* OBSTACL */
    {4, {AT(89, 0, 0, -25), AT(89, 1, 0, -25), AT(89, 2, 0, -25), AT(89, 3, 0, -25)}},   /* ARBITRE */
    {6, {OBJ(102, 0), OBJ(102, 1), OBJ(102, 2), OBJ(102, 3), OBJ(102, 4), OBJ(102, 5)}}, /* ASSOME */
    {16,
     {AT(94, 0, 0, -8), AT(94, 1, 0, -8), AT(94, 2, 0, -8), AT(94, 3, 0, -8), AT(94, 4, 0, -8),
      AT(94, 5, 0, -8), AT(94, 6, 0, -8), AT(94, 7, 0, -8), AT(94, 8, 0, -8), AT(94, 9, 0, -8),
      AT(94, 10, 0, -8), AT(94, 11, 0, -8), AT(94, 12, 0, -8), AT(94, 13, 0, -8), AT(94, 14, 0, -8),
      AT(94, 15, 0, -8)}},   /* ANGLE */
    {1, {AT(90, 0, 0, -9)}}, /* HAIE */
    {1, {OBJ(93, 0)}},       /* KICK */
    {8,
     {AT(98, 0, 0, -1), AT(98, 1, 0, -1), OBJ(97, 0), OBJ(97, 1), OBJ(96, 2), OBJ(96, 2), OBJ(96, 0),
      OBJ(96, 0)}},                /* PODIUMX */
    {2, {OBJ(92, 0), OBJ(92, 1)}}, /* READYGOX */
    {24, {OBJ(44, 0),  OBJ(44, 1),  OBJ(44, 2),  OBJ(44, 3),  OBJ(44, 4),  OBJ(44, 5),
          OBJ(44, 6),  OBJ(44, 7),  OBJ(44, 8),  OBJ(44, 9),  OBJ(44, 10), OBJ(44, 11),
          OBJ(44, 12), OBJ(44, 13), OBJ(44, 14), OBJ(44, 15), OBJ(44, 16), OBJ(44, 17),
          OBJ(44, 18), OBJ(44, 19), OBJ(44, 20), OBJ(44, 21), OBJ(44, 22), OBJ(44, 23)}}, /* RUGINFOX */
    {1, {OBJ(79, 0)}},                                                                    /* BARREL */
    {4, {OBJ(99, 0), OBJ(99, 1), OBJ(99, 2), OBJ(99, 3)}},                                /* BULL1 */
    {4, {OBJ(99, 4), OBJ(99, 5), OBJ(99, 6), OBJ(99, 7)}},                                /* BULL2 */
    {4, {OBJ(99, 11), OBJ(99, 12), OBJ(99, 8), OBJ(99, 23)}},                             /* BULL3 */
    {1, {OBJ(99, 9)}},                                                                    /* BULL4 */
    {11,
     {OBJ(40, 0), OBJ(40, 1), OBJ(40, 2), OBJ(40, 3), OBJ(40, 4), OBJ(40, 5), OBJ(40, 6), OBJ(40, 2),
      OBJ(40, 7), AT(40, 8, 0, -15), AT(40, 9, 0, -11)}},                      /* RUGBY1 */
    {4, {AT(40, 10, 0, -6), OBJ(40, 11), AT(41, 0, 0, -4), AT(41, 1, 0, -4)}}, /* RUGBY2 */
    {4, {OBJ(42, 0), OBJ(42, 1), OBJ(42, 2), OBJ(42, 3)}},                     /* EQUIPE */
    {8,
     {OBJ(86, 1), OBJ(86, 2), OBJ(86, 3), OBJ(86, 4), OBJ(86, 5), OBJ(86, 6), OBJ(86, 2),
      OBJ(86, 1)}}, /* ROMJAV1 */
    {8,
     {OBJ(88, 1), OBJ(88, 2), OBJ(88, 3), OBJ(88, 4), OBJ(88, 5), OBJ(88, 6), OBJ(88, 2),
      OBJ(88, 1)}},                                                                      /* GRECJAV1 */
    {4, {OBJ(86, 9), OBJ(86, 7), OBJ(86, 8), OBJ(85, 8)}},                               /* ROMJAV2 */
    {4, {OBJ(88, 9), OBJ(88, 7), OBJ(88, 8), OBJ(87, 8)}},                               /* GRECJAV2 */
    {6, {OBJ(47, 0), AT(47, 1, 0, -3), OBJ(47, 2), OBJ(47, 3), OBJ(81, 0), OBJ(81, 0)}}, /* RUGTOW1 */
    {4, {OBJ(127, 2), OBJ(127, 0), OBJ(127, 1), BLANK}},                                 /* EFFECT */
    {3, {OBJ(45, 4), OBJ(45, 4), OBJ(45, 2)}},                                           /* LONDWALL */
};
#undef BLANK
#undef OBJ
#undef AT

bool rom_object_bank(SprBank *b, const u8 *rom, int slot) {
    if (slot < 50 || slot > 142) return false;
    const ObjectSet *set = objects + (slot - 50);
    if (!set->count) return false;
    int width = 96, height = 80;
    if (slot == 52 || (slot >= 136 && slot <= 139)) width = 112;
    if ((slot >= 57 && slot <= 60) || slot == 78) width = 224;
    if (slot == 77 || (slot >= 129 && slot <= 132)) width = 144;
    if (slot == 127) width = 128;
    if (slot == 132) height = 96;
    if (slot == 116) { /* catapult arm, including the vertical position */
        width = 176;
        height = 152;
    }
    indexed_bank(b, set->count, width, height);
    int last = -1;
    ObjectSource src = {0};
    u8 map[16] = {0};
    for (int i = 0; i < set->count; i++) {
        ObjectPose pose = set->pose[i];
        int bank = pose.bank, frame = pose.frame;
        if (bank == UINT8_MAX) continue;
        if (bank != last) {
            object_free(&src);
            last = -1;
            const u8 *ref = rom + 0x9511 + bank * 16;
            size_t pal = object_ptr(ref + 8) + 2;
            if (pal > CARTRIDGE_SIZE - 32 || !object_load(&src, rom, ref)) goto fail;
            /* The soldiers' legs and bodies use the same in-game palette. */
            if (bank >= 5 && bank <= 15) pal = palettes[2];
            object_colors(map, rom, pal);
            last = bank;
        }
        if (bank == 142) {
            /* The coin has one layout. Every eight PAL frames the cartridge
             * replaces its single 8x8 tile in VRAM with the next face. */
            if (src.frames.size < 7 || frame >= 5) goto fail;
            size_t tile = rd16le(src.frames.data + 5);
            if (tile + 32 > src.frames.size) goto fail;
            memcpy(src.frames.data + tile, rom + 0x1795c3 + frame * 32, 32);
            frame = 0;
        }
        if (!object_render(b->data + b->frames[i].offset, width, height, pose.x, pose.y, &src, frame, map))
            goto fail;
    }
    object_free(&src);
    return true;
fail:
    object_free(&src);
    spr_free(b);
    return false;
}

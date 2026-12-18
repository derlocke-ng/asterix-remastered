/* Native LoROM asset reader. No console code is executed. Pointers below
 * describe the European OBELIX revision verified by cartridge_read(). */
#include "cartridge.h"

typedef struct {
    const u8 *pos, *end;
    unsigned bits, mask;
    bool bad;
} Reader;

static unsigned next_byte(Reader *s) {
    if (s->pos == s->end) {
        s->bad = true;
        return 0;
    }
    return *s->pos++;
}

/* Method 2 interleaves an MSB-first control stream with whole bytes. */
static unsigned bit(Reader *s) {
    if (!s->mask) {
        s->bits = next_byte(s);
        s->mask = 128;
    }
    unsigned v = (s->bits & s->mask) != 0;
    s->mask >>= 1;
    return v;
}

static unsigned number(Reader *s, int n) {
    unsigned v = 0;
    while (n--)
        v = v * 2 + bit(s);
    return v;
}

static bool unpack(const u8 *src, size_t packed, u8 *dst, size_t size) {
    Reader in = {.pos = src, .end = src + packed};
    size_t written = 0;
    number(&in, 2);
    while (!in.bad) {
        if (!bit(&in)) {
            if (written == size) return false;
            dst[written++] = (u8)next_byte(&in);
            continue;
        }
        unsigned len = 2;
        if (!bit(&in)) {
            len = 4 + bit(&in);
            if (bit(&in)) {
                len = (len - 1) * 2 + bit(&in);
                if (len == 9) {
                    len = 4 * (3 + number(&in, 4));
                    if (len > size - written || len > (size_t)(in.end - in.pos)) return false;
                    memcpy(dst + written, in.pos, len);
                    written += len;
                    in.pos += len;
                    continue;
                }
            }
        } else if (bit(&in)) {
            len = 3;
            if (bit(&in)) {
                len = next_byte(&in);
                if (!len) {
                    if (bit(&in)) continue;
                    return !in.bad && written == size && in.pos == in.end;
                }
                len += 8;
            }
        }
        unsigned high = 0;
        if (len > 2 && bit(&in)) {
            high = bit(&in);
            if (bit(&in)) {
                high = 4 + high * 2 + bit(&in);
                if (!bit(&in)) high = high * 2 + bit(&in);
            } else if (!high)
                high = 2 + bit(&in);
        }
        unsigned distance = high * 256 + next_byte(&in) + 1;
        if (len > size - written || distance > written) return false;
        while (len--) {
            dst[written] = dst[written - distance];
            written++;
        }
    }
    return false;
}

static size_t pointer(const u8 *entry) {
    return (rd16le(entry) & 0x7fff) | ((entry[2] & 0x7fu) << 15);
}

Blob cartridge_resource(const u8 *rom, size_t address, size_t raw) {
    Blob b = {0};
    if (address > CARTRIDGE_SIZE - 18) return b;
    const u8 *p = rom + address;
    if (!memcmp(p, "RNC\002", 4)) {
        b.size = rd32be(p + 4);
        size_t packed = rd32be(p + 8);
        if (!b.size || b.size > 65536 || packed > CARTRIDGE_SIZE - address - 18) return (Blob){0};
        b.data = xmalloc(b.size);
        if (!unpack(p + 18, packed, b.data, b.size)) {
            free(b.data);
            return (Blob){0};
        }
    } else if (raw && raw <= CARTRIDGE_SIZE - address) {
        b.size = raw;
        b.data = xmalloc(raw);
        memcpy(b.data, p, raw);
    }
    return b;
}

/* Index in the ROM's contiguous 90-byte configuration table. The first
 * two Village scenes are cutscenes. The stadium boards use a separate
 * presentation routine and share the running track's tile bank. */
static int config_index(int level) {
    static const int configs[] = {18, 19, 21, 23, 25, 26, 27, 28, 29, 31, 32, 33, -1, 37, 38, 39, 40,
                                  41, 42, 43, 44, 20, 22, 24, 30, 34, 35, 36, -1, 0,  1,  2,  3,  -1,
                                  4,  5,  6,  -1, 7,  8,  9,  -1, 10, 11, 12, -1, 13, 14, 15};
    return level < 0 || (size_t)level >= sizeof configs / sizeof *configs ? -1 : configs[level];
}

int cartridge_score(const u8 *rom, int level) {
    int index = config_index(level);
    if (level == 12 || level == 28) index = 34; /* stadium and podium */
    return index < 0 ? 0 : rd16le(rom + 0x8307 + 90 * index);
}

static bool replace(Blob *to, Blob from) {
    if (!from.data) return false;
    free(to->data);
    *to = from;
    return true;
}

/* Translate the SNES slope numbers to the PC collision vocabulary.
 * The upper three bits are surface flags. Preserve PC-only adjustments
 * at seams, platform edges and breakable scenery in the wider playfield. */
static bool collision(Level *lv, Blob snes) {
    static const u8 classes[] = {2, 10, 0, 66, 34, 18, 19, 20, 21, 8, 9, 6, 25, 24, 23, 22, 13, 12, 14};
    if (!snes.data || (lv->col.data && snes.size != lv->col.size)) {
        free(snes.data);
        return false;
    }
    for (size_t i = 0; i < snes.size; i++) {
        int raw = snes.data[i], type = raw & 31;
        u8 c = raw == 255 ? 0 : (raw & 224) | (type == 31 ? 2 : type < 19 ? classes[type] : 0);
        /* The cartridge perimeter uses a flagged solid. Wall probes require
         * an unflagged block, including the vertical faces of the piers. */
        if (raw == 224) c = 2;
        if (lv->col.data && (raw == 255 || raw == 224 || raw == 1 || raw == 4) && c != lv->col.data[i])
            c = lv->col.data[i];
        snes.data[i] = c;
    }
    return replace(&lv->col, snes);
}

/* The cartridge holds ordinary enemies in 22-byte records and pickups
 * in a separate tile-coordinate stream. Use PC ordering for simultaneous
 * spawns, partner indices, and the PC-only off-grid adjustments. */
static bool placements(Level *lv, const u8 *rom, const u8 *cfg) {
    size_t off = pointer(cfg + 8), items = pointer(cfg + 12);
    if (off > CARTRIDGE_SIZE - 2 || items > CARTRIDGE_SIZE - 2 || lv->sen.size < 2) return false;
    unsigned n = rd16le(rom + off), count = rd16le(lv->sen.data);
    if (off + 2 + 22 * n > CARTRIDGE_SIZE || 2 + 22 * count > lv->sen.size) return false;
    unsigned len = 0;
    if (items + 4 <= CARTRIDGE_SIZE && memcmp(rom + items, "RNC\002", 4)) {
        while (items + len + 2 <= CARTRIDGE_SIZE && rd16le(rom + items + len) != 65535 && len < 2000)
            len += 10;
    }
    Blob list = cartridge_resource(rom, items, len + 2);
    if (!list.data || list.size < 2 || list.size % 10 != 2) {
        free(list.data);
        return false;
    }
    for (unsigned i = 0; i < count; i++) {
        u8 *p = lv->sen.data + 2 + i * 22;
        unsigned type = rd16le(p);
        if (type >= 63 && type <= 69) {
            for (size_t j = 0; j + 10 <= list.size; j += 10) {
                const u8 *item = list.data + j;
                unsigned x = rd16le(item) * 16 + 8, y = rd16le(item + 2) * 16 + 16;
                if (rd16le(p + 2) != x || rd16le(p + 4) != y) continue;
                static const u8 kinds[] = {68, 67, 69, 64};
                unsigned id = rd16le(item + 4);
                if (id < 128 && type == 63) p[7] = (u8)id;
                if (id >= 128 && id < 132) p[0] = kinds[id - 128];
                break;
            }
        } else {
            for (unsigned j = 0; j < n; j++) {
                const u8 *record = rom + off + 2 + 22 * j;
                if (!memcmp(p, record, 6)) {
                    memcpy(p, record, 16);
                    break;
                }
            }
        }
    }
    free(list.data);
    return true;
}

bool cartridge_level(Level *lv, const u8 *rom) {
    int index = config_index(lv->exeIndex);
    bool board = index < 0;
    if (board) index = 34;
    const u8 *cfg = rom + 0x8307 + 90 * index;
    /* The PC bonus rooms are sometimes wider than their console versions.
     * Keep their matching PC geometry and placements together. */
    bool sameRoom = index >= 18;
    Blob *layers[] = {&lv->tet, &lv->map, &lv->col, &lv->car, &lv->psd,
                      &lv->fcl, &lv->dfd, &lv->dav, &lv->pal};
    for (int i = 0; i < 9; i++) {
        if (board && (i < 3 || i > 5)) continue;
        if (!sameRoom && i != 3 && i != 5 && i != 6 && i != 7) continue;
        size_t off = pointer(cfg + 4 * (5 + i));
        Blob *dst = layers[i];
        size_t raw = 0;
        if (off > CARTRIDGE_SIZE - 18) return false;
        if (i == 0 && memcmp(rom + off, "RNC\002", 4)) {
            unsigned cols = rd16le(rom + off + 12), rows = rd16le(rom + off + 14);
            if (!cols || !rows || cols * rows > MAX_BLOCKS) return false;
            raw = 30 + 2 * cols * rows;
        }
        if (i == 8) raw = 1 + 33 * rom[off];
        Blob src = cartridge_resource(rom, off, raw);
        if (i == 2) {
            if (!collision(lv, src)) return false;
        } else if (!replace(dst, src))
            return false;
    }
    if (!board && sameRoom && !placements(lv, rom, cfg)) return false;
    return true;
}

/* Enemy links in the cartridge index only the first list. Append pickups
 * without changing that ordering, including when a room has no enemies. */
static void put_word(u8 *p, unsigned v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static bool standalone_spawns(Level *lv, const u8 *rom, const u8 *cfg) {
    size_t off = pointer(cfg + 8), items = pointer(cfg + 12);
    if (off > CARTRIDGE_SIZE - 2 || items > CARTRIDGE_SIZE - 2) return false;
    size_t n = rd16le(rom + off), len = 0;
    if (n > 1024 || off + 2 + 22 * n > CARTRIDGE_SIZE) return false;
    while (items + len + 2 <= CARTRIDGE_SIZE && len < 10240 && rd16le(rom + items + len) != 65535)
        len += 10;
    Blob list = cartridge_resource(rom, items, len + 2);
    if (!list.data || list.size < 2 || list.size % 10 != 2 || rd16le(list.data + list.size - 2) != 65535) {
        free(list.data);
        return false;
    }
    size_t count = n + list.size / 10;
    lv->sen.size = 2 + count * 22;
    lv->sen.data = xcalloc(1, lv->sen.size);
    put_word(lv->sen.data, (unsigned)count);
    memcpy(lv->sen.data + 2, rom + off + 2, n * 22);
    for (size_t j = 0; j < list.size / 10; j++) {
        const u8 *item = list.data + 10 * j;
        u8 *rec = lv->sen.data + 2 + 22 * (n + j);
        unsigned x = rd16le(item) * 16 + 8, y = rd16le(item + 2) * 16 + 16;
        unsigned id = rd16le(item + 4);
        static const u8 kinds[] = {68, 67, 69, 64};
        rec[0] = id >= 128 && id < 132 ? kinds[id - 128] : 63;
        /* The two Village stars on the roof route sit on inclusive
         * edges in the cartridge collision grid. Align their centres
         * with the shared player probe so the roof jump stays grounded. */
        if (lv->exeIndex == 0 && ((x == 2344 && y == 128) || (x == 2840 && y == 224))) x++;
        put_word(rec + 2, x);
        put_word(rec + 4, y);
        if (id < 128) rec[7] = (u8)id;
        put_word(rec + 8, x > 120 ? x - 120 : 0);
        put_word(rec + 10, x + 120);
        put_word(rec + 12, 256);
        put_word(rec + 16, 65535);
    }
    free(list.data);
    return true;
}

/* A $ffff TET speed selects a scanline profile. The PAL level descriptor
 * points to a bank $80 scroll routine, not directly to the profiles. Read
 * its two immediate pointer loads as data. Each run covers whole 8px rows. */
static bool scroll_rows(Blob *dst, const u8 *rom, const u8 *setup, int channel) {
    if (setup[0] != 0xa9 || setup[6] != 0xa9 || setup[12] != 0xa2 ||
        rd16le(setup + 13) != channel || setup[19] != 0x20)
        return false;
    size_t off = (rd16le(setup + 1) & 0x7fff) | ((setup[7] & 0x7f) << 15);
    u8 rows[2 * PARALLAX_ROWS];
    int n = 0;
    while (off + 2 <= CARTRIDGE_SIZE) {
        int lines = rd16le(rom + off);
        if (!lines) {
            if (n != 32 && n != 64) return false;
            dst->size = (size_t)n * 2;
            dst->data = xmalloc(dst->size);
            memcpy(dst->data, rows, dst->size);
            return true;
        }
        if (off + 4 > CARTRIDGE_SIZE || lines % 8 || n + lines / 8 > PARALLAX_ROWS) return false;
        for (int i = 0; i < lines / 8; i++) put_word(rows + 2 * n++, rd16le(rom + off + 2));
        off += 4;
    }
    return false;
}

static bool scroll_profiles(Level *lv, const u8 *rom, const u8 *cfg) {
    if (lv->tet.size < 8) return false;
    size_t setup = rd16le(cfg + 62) & 0x7fff;
    /* Crossing wraps the shared horizontal setup with a waterline effect. */
    if (rom[setup] == 0x22 && rom[setup + 3] == 0x80) setup = rd16le(rom + setup + 1) & 0x7fff;
    if (rd16le(lv->tet.data + 4) == 0xffff && !scroll_rows(&lv->hdf, rom, rom + setup, 0))
        return false;
    if (rd16le(lv->tet.data) == 0xffff && !scroll_rows(&lv->hda, rom, rom + setup + 22, 0x61))
        return false;
    return true;
}

/* Graphics, collision, palette, cycling and spawn data for the unmodified
 * European LoROM. No fallback to EPF files, even for the short bonus maps. */
bool cartridge_standalone_level(Level *lv, const u8 *rom) {
    int index = config_index(lv->exeIndex);
    bool board = lv->exeIndex == 12 || lv->exeIndex == -1;
    if (board) index = 34;
    if (index < 0) return false;
    const u8 *cfg = rom + 0x8307 + 90 * index;
    Blob *layers[] = {&lv->tet, &lv->map, &lv->col, &lv->car, &lv->psd,
                      &lv->fcl, &lv->dfd, &lv->dav, &lv->pal};
    for (unsigned i = 0; i < 9; i++) {
        size_t off = pointer(cfg + 4 * (5 + i)), raw = 0;
        if (off > CARTRIDGE_SIZE - 18) return false;
        if (i == 0 && memcmp(rom + off, "RNC\002", 4)) {
            unsigned cols = rd16le(rom + off + 12), rows = rd16le(rom + off + 14);
            if (!cols || !rows || cols * rows > MAX_BLOCKS) return false;
            raw = 30 + 2 * cols * rows;
        }
        if (i == 8) raw = 1 + 33 * rom[off];
        Blob src = cartridge_resource(rom, off, raw);
        if (i == 2) {
            if (!collision(lv, src)) return false;
        } else if (!replace(layers[i], src))
            return false;
    }
    if (!scroll_profiles(lv, rom, cfg)) return false;
    size_t cyc = pointer(cfg + 56);
    if (cyc > CARTRIDGE_SIZE - 2) return false;
    size_t end = cyc + 2;
    for (unsigned i = 0; i < rd16le(rom + cyc); i++) {
        if (end > CARTRIDGE_SIZE - 6) return false;
        end += 6 + 2 * rd16le(rom + end + 4);
    }
    if (end > CARTRIDGE_SIZE) return false;
    lv->cyc = cartridge_resource(rom, cyc, end - cyc);
    size_t pat = 0;
    switch (index) {
    case 23:
    case 24:
    case 29:
    case 30: pat = 0x15e15f; break;
    case 25: pat = 0x147697; break;
    case 34:
    case 35:
    case 36: pat = 0x146bce; break;
    case 43: pat = 0x15d70c; break;
    case 44: pat = 0x147133; break;
    }
    if (pat) lv->pat = cartridge_resource(rom, pat, 0);
    return board || standalone_spawns(lv, rom, cfg);
}

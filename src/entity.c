#include "entity.h"
#include "romrules.h"

#include <ctype.h>
#include <zlib.h>

/* ── Reading the Windows EXE by virtual address ─────────────────────────── */

typedef struct {
    const u8 *d;
    size_t size;
    u32 imageBase;
    int numSec;
    struct { u32 va, vsize, raw, rawSize; } sec[16];
} PeImage;

static bool pe_open(PeImage *pe, const u8 *d, size_t size) {
    memset(pe, 0, sizeof *pe);
    if (size < 0x40 || d[0] != 'M' || d[1] != 'Z') return false;
    u32 peo = rd32le(d + 0x3c);
    if (peo > size - 24 || memcmp(d + peo, "PE\0\0", 4) != 0) return false;
    int nsec = rd16le(d + peo + 6);
    int optsz = rd16le(d + peo + 20);
    if (optsz < 32 || (size_t)optsz + nsec * 40 > size - peo - 24) return false;
    const u8 *opt = d + peo + 24;
    pe->imageBase = rd32le(opt + 28);
    pe->d = d;
    pe->size = size;
    for (int i = 0; i < nsec && i < 16; i++) {
        const u8 *s = opt + optsz + i * 40;
        pe->sec[i].vsize = rd32le(s + 8);
        pe->sec[i].va = rd32le(s + 12);
        pe->sec[i].rawSize = rd32le(s + 16);
        pe->sec[i].raw = rd32le(s + 20);
    }
    pe->numSec = nsec < 16 ? nsec : 16;
    return true;
}

/* Watcom leaves VirtualSize 0, so section extents come from the raw size. */
static const u8 *pe_ptr(const PeImage *pe, u32 va, size_t len) {
    u32 rva = va - pe->imageBase;
    for (int i = 0; i < pe->numSec; i++) {
        u32 ext = pe->sec[i].vsize > pe->sec[i].rawSize ? pe->sec[i].vsize : pe->sec[i].rawSize;
        if (rva >= pe->sec[i].va && rva + len <= pe->sec[i].va + ext) {
            u32 off = rva - pe->sec[i].va;
            if (off + len > pe->sec[i].rawSize) return NULL;
            if ((size_t)pe->sec[i].raw + off + len > pe->size) return NULL;
            return pe->d + pe->sec[i].raw + off;
        }
    }
    return NULL;
}

/* The 1999 CD's installed EXE and the 1996 DOS EXE have the same tables
 * as the reference PE. Normalize ONLY specific pointer fields, never
 * graphics, script words or arbitrary integers that look like addresses.
 * The CRC identifies the table layout, independently of the executable
 * stub. No code from any of these files is executed. */
static void rebase(u8 *p, u32 delta) {
    u32 value = rd32le(p);
    if (!value || value == UINT32_MAX) return;
    value += delta;
    for (int i = 0; i < 4; i++) p[i] = (u8)(value >> (8 * i));
}

static bool alternate_tables(PeImage *pe, u8 *exe, size_t size, bool dos) {
    enum { START = 0x42a1d0, TABLES = 0x42c4a4, END = 0x444f00 };
    u32 bias = dos ? 0x41b960u - 0x4a000u : 0x401800u - 0xcd0u;
    if (size < END - bias || memcmp(exe, "MZ", 2) ||
        crc32(0, exe + (TABLES - bias), END - TABLES) != (dos ? 0x97a46620u : 0xcc897701u))
        return false;
    if (dos) memcpy(exe + (START - bias), exe + 0x58850, 4); /* RNG seed precedes the shared layout */
    u32 data = dos ? 0x41b960u : 0u - 0x2d0u;
    u32 code = dos ? 0x3f71b0u : 0u - 0x160u;
    static const struct { u32 va, count, stride; } pointers[] = {
        {0x432000, 132, 4}, /* level titles, including the language table */
        {0x43261c, 18, 4},  /* Olympic teams */
        {0x4326f4, 66, 4},  /* Olympic titles, tries and results */
        {0x432f4c, 45, 4},  /* player bank names */
        {0x433340, 106, 4}, /* player animation tables and scripts */
        {0x4343c3, 6, 4},  /* opening story in each PC language */
        {0x434f14, 3, 4},   /* fires */
        {0x43522c, 93, 8},  /* entity bank names */
        {0x439e28, 232, 4}, /* entity animation scripts */
        {0x43bda0, 3, 4},   /* seesaw profiles */
        {0x43c344, 4, 12},  /* PALACE catapults */
        {0x43d780, 6, 4},   /* credits */
        {0x4437c0, 12, 4},  /* world images and password tables */
        {0x443fca, 126, 4}, /* story scrolls */
        {0x4442b4, 18, 4},  /* end, game over and time up */
    };
    for (size_t i = 0; i < sizeof pointers / sizeof *pointers; i++)
        for (u32 j = 0; j < pointers[i].count; j++)
            rebase(exe + (pointers[i].va - bias) + j * pointers[i].stride, data);
    for (int lang = 0; lang < 6; lang++) {
        u8 *p = exe + (0x4437f0u - bias) + lang * 188;
        for (int i = 0; i < 29; i++) rebase(p + i * 4, data);
        for (int i = 0; i < 9; i++) rebase(p + 120 + i * 8, data);
    }
    for (int i = 0; i < 198; i++) {
        u8 *entry = exe + (0x437f38u - bias) + 40 * i;
        rebase(entry, code);
        rebase(entry + 8, code);
        rebase(entry + 12, code);
    }
    memset(pe, 0, sizeof *pe);
    pe->d = exe;
    pe->size = size;
    pe->numSec = 1;
    pe->sec[0].va = START;
    pe->sec[0].raw = START - bias;
    pe->sec[0].rawSize = END - START;
    return true;
}

i32 exe_i32(const EntityTables *t, u32 va) {
    if(t->cartridge)return (i32)rom_rule_value(va);
    if (!t->exeData || va < t->exeDataVA || va - t->exeDataVA + 4 > t->exeDataSize) return 0;
    return (i32)rd32le(t->exeData + (va - t->exeDataVA));
}

u16 exe_u16(const EntityTables *t, u32 va) {
    if(t->cartridge)return (u16)rom_rule_value(va);
    if (!t->exeData || va < t->exeDataVA || va - t->exeDataVA + 2 > t->exeDataSize) return 0;
    return rd16le(t->exeData + (va - t->exeDataVA));
}

u8 exe_u8(const EntityTables *t, u32 va) {
    if(t->cartridge)return (u8)rom_rule_value(va);
    if (!t->exeData || va < t->exeDataVA || va - t->exeDataVA + 1 > t->exeDataSize) return 0;
    return t->exeData[va - t->exeDataVA];
}

#define VA_TYPE_TABLE 0x437f38u
#define VA_ANIM_TABLE 0x439e28u
#define VA_BANK_TABLE 0x435228u
#define VA_SPD_FLAGS (0x43592au + 13)
#define VA_LEVEL_DEPTH 0x42c6ecu
#define VA_LEVEL_SPAWN 0x42c55cu
#define VA_OBELIX_BANKS 0x432f4cu
#define VA_PLAYER_ANIMS 0x433340u
#define VA_ROMAN_BODY_DX 0x435138u /* indexed by frame - 10 */
#define VA_ROMAN_BODY_DY 0x4351b0u
#define BANK_ROMANS1 0x34
#define BANK_ROMANS4 0x61

bool entity_tables_load(EntityTables *t, const Assets *a) {
    memset(t, 0, sizeof *t);
    if (rom_only(a)) {
        memcpy(t->beePath, a->rom + 0x1a461, sizeof t->beePath);
        if (t->beePath[sizeof t->beePath - 1] != 0xff) return false;
        return rom_rules(t);
    }
    size_t sz;
    u8 *exe = assets_read(a, "OBELIXW.EXE", &sz);
    PeImage pe;
    bool ok = exe && (alternate_tables(&pe, exe, sz, false) || pe_open(&pe, exe, sz));

    /* Sanity check: the Village type-1 entry must point at code. */
    const u8 *tt = ok ? pe_ptr(&pe, VA_TYPE_TABLE, ENT_MAX_TYPES * 40) : NULL;
    const char *source = "OBELIXW.EXE";
    if (!tt || rd32le(tt + 40) != 0x419e03u) {
        free(exe);
        source = "OBELIX.EXE";
        exe = assets_read(a, source, &sz);
        if (!exe || !alternate_tables(&pe, exe, sz, true)) {
            logw("entities: unsupported game tables. Use the original PC EPF or the complete PC disc.");
            free(exe);
            return false;
        }
        tt = pe_ptr(&pe, VA_TYPE_TABLE, ENT_MAX_TYPES * 40);
    }
    for (int i = 0; i < ENT_MAX_TYPES; i++) {
        const u8 *e = tt + i * 40;
        u32 *f = &t->types[i].handler;
        for (int k = 0; k < 10; k++) f[k] = rd32le(e + k * 4);
        if (t->types[i].handler != 0xffffffffu &&
            (t->types[i].handler < 0x401000 || t->types[i].handler > 0x427000))
            break;
        t->numTypes = i + 1;
    }

    const u8 *at = pe_ptr(&pe, VA_ANIM_TABLE, ENT_MAX_ANIMS * 4);
    for (int i = 0; at && i < ENT_MAX_ANIMS; i++) {
        u32 p = rd32le(at + i * 4);
        const u8 *s = pe_ptr(&pe, p, 6);
        if (!s) break;
        int n = 0;
        while (n < 256 * 3) {
            const u8 *w = pe_ptr(&pe, p + (u32)n * 2, 2);
            if (!w) break;
            u16 v = rd16le(w);
            n++;
            if ((n % 3) == 1 && (v == 0xffff || v == 0xfffe)) break;
        }
        t->animScripts[i] = xmalloc((size_t)n * 2);
        for (int k = 0; k < n; k++) t->animScripts[i][k] = rd16le(pe_ptr(&pe, p + (u32)k * 2, 2));
        t->animVA[i] = p;
        t->animLen[i] = n;
        t->numAnims = i + 1;
    }

    const u8 *bt = pe_ptr(&pe, VA_BANK_TABLE, 8);
    for (int i = 0; bt && i < ENT_MAX_BANKS; i++) {
        const u8 *e = pe_ptr(&pe, VA_BANK_TABLE + (u32)i * 8, 8);
        if (!e || (i32)rd32le(e) == -1) break;
        const u8 *name = pe_ptr(&pe, rd32le(e + 4), 16);
        if (!name) break;
        int k = 0;
        for (; k < 15 && name[k]; k++) t->bankFile[i][k] = (char)toupper(name[k]);
        t->bankFile[i][k] = 0;
        t->bankHasSpd[i] = rd32le(e) != 0;
        t->numBanks = i + 1;
    }

    const u8 *sf = pe_ptr(&pe, VA_SPD_FLAGS, 50);
    if (sf) memcpy(t->levelSpd, sf, 50);
    const u8 *ld = pe_ptr(&pe, VA_LEVEL_DEPTH, 50 * 4);
    for (int i = 0; ld && i < 50; i++) t->levelDepth[i] = (i32)rd32le(ld + i * 4);

    const u8 *sp = pe_ptr(&pe, VA_LEVEL_SPAWN, 50 * 8);
    for (int i = 0; sp && i < 50; i++) {
        t->levelSpawn[i][0] = (i32)rd32le(sp + i * 8);
        t->levelSpawn[i][1] = (i32)rd32le(sp + i * 8 + 4);
    }
    const u8 *rdx = pe_ptr(&pe, VA_ROMAN_BODY_DX, 40), *rdy = pe_ptr(&pe, VA_ROMAN_BODY_DY, 40);
    for (int i = 0; rdx && rdy && i < 10; i++) {
        t->romanBodyDx[i] = (i32)rd32le(rdx + i * 4);
        t->romanBodyDy[i] = (i32)rd32le(rdy + i * 4);
    }
    for (int i = 0; i < 64; i++) {
        const u8 *e = pe_ptr(&pe, VA_OBELIX_BANKS + (u32)i * 4, 4);
        const u8 *nm = e ? pe_ptr(&pe, rd32le(e), 16) : NULL;
        if (!nm || rd32le(e) < 0x433000 || rd32le(e) >= 0x434000) break;
        int k = 0;
        for (; k < 15 && nm[k]; k++) t->playerFiles[i][k] = (char)toupper(nm[k]);
        t->playerFiles[i][k] = 0;
        t->numPlayerFiles = i + 1;
    }
    for (int ch = 0; ch < 2; ch++) {
        const u8 *tp = pe_ptr(&pe, VA_PLAYER_ANIMS + (u32)ch * 4, 4);
        u32 tab = tp ? rd32le(tp) : 0;
        /* 52 entries per character; some are null holes (e.g. Obelix 44). */
        for (int i = 0; tab && i < 52; i++) {
            const u8 *pp = pe_ptr(&pe, tab + (u32)i * 4, 4);
            u32 sp2 = pp ? rd32le(pp) : 0;
            t->numPlayerAnims[ch] = i + 1;
            if (sp2 == 0) continue;
            if (sp2 < 0x427000 || sp2 >= 0x449000) break;
            /* copy up to the end of the script (control words included) */
            int n = 0;
            while (n < 3 * 64) {
                const u8 *w = pe_ptr(&pe, sp2 + (u32)n * 2, 6);
                if (!w) break;
                u16 v = rd16le(w);
                n += 3;
                if (v == 0xffff || v == 0xfffe || v == 0xfffd) break;
            }
            t->playerAnim[ch][i] = xmalloc((size_t)n * 2);
            for (int k = 0; k < n; k++) t->playerAnim[ch][i][k] = rd16le(pe_ptr(&pe, sp2 + (u32)k * 2, 2));
        }
    }
    const u8 *bft = pe_ptr(&pe, 0x43ba28u, 32 * 4), *bv = pe_ptr(&pe, 0x43b9f0u, 14 * 4);
    const u8 *bs = pe_ptr(&pe, 0x43b970u, 32 * 4);
    for (int i = 0; i < 32; i++) t->boatTileFrame[i] = bft ? (i32)rd32le(bft + i * 4) : -1;
    for (int i = 0; i < 14; i++) t->boatVyFrame[i / 2][i % 2] = bv ? (i32)rd32le(bv + i * 4) : 0;
    for (int i = 0; i < 32; i++) t->boatStops[i / 16][(i / 2) % 8][i % 2] = bs ? (i32)rd32le(bs + i * 4) : -1;
    const u8 *tm = pe_ptr(&pe, 0x42c53cu, 32);
    for (int i = 0; i < 16; i++) t->timerTable[i] = tm ? rd16le(tm + i * 2) : 99;
    for (int i = 0; i < pe.numSec; i++) { /* keep the data section that holds the type table */
        u32 rva = VA_TYPE_TABLE - pe.imageBase;
        if (rva < pe.sec[i].va || rva >= pe.sec[i].va + pe.sec[i].rawSize) continue;
        if ((size_t)pe.sec[i].raw + pe.sec[i].rawSize > sz) break;
        t->exeDataVA = pe.imageBase + pe.sec[i].va;
        t->exeDataSize = pe.sec[i].rawSize;
        t->exeData = xmalloc(t->exeDataSize);
        memcpy(t->exeData, exe + pe.sec[i].raw, t->exeDataSize);
    }
    const u8 *bl = pe_ptr(&pe, 0x431d38u, 29 * 4);
    for (int i = 0; i < 29; i++) t->bonusLevel[i] = bl ? (int)rd32le(bl + i * 4) : -1;
    t->numBankMemo = 0;
    for (int i = 0; i < 64; i++) {
        const u8 *m = pe_ptr(&pe, 0x434fa4u + (u32)i * 8, 8);
        if (!m || (i16)rd16le(m) == -1) break;
        t->bankMemo[i][0] = (i16)rd16le(m);
        t->bankMemo[i][1] = (i16)rd16le(m + 2);
        t->numBankMemo++;
    }
    const u8 *lia = pe_ptr(&pe, 0x43b63cu, 100);
    for (int i = 0; lia && i < 50; i++) t->levelItemAnim[i] = rd16le(lia + i * 2);
    const u8 *ps = pe_ptr(&pe, 0x43b6c8u, sizeof t->pathScript34);
    if (ps) memcpy(t->pathScript34, ps, sizeof t->pathScript34);
    const u8 *bee = pe_ptr(&pe, 0x43bbb0u, sizeof t->beePath);
    if (bee) memcpy(t->beePath, bee, sizeof t->beePath);
    else t->beePath[4] = 0xff;
    const u8 *ob = pe_ptr(&pe, VA_OBELIX_BANKS, 4);
    const u8 *obName = ob ? pe_ptr(&pe, rd32le(ob), 16) : NULL;
    snprintf(t->playerBank[1], sizeof t->playerBank[1], "%.15s", obName ? (const char *)obName : "OSTAND.SPR");
    snprintf(t->playerBank[0], sizeof t->playerBank[0], "ASTAND.SPR");

    free(exe);
    t->loaded = t->numTypes > 0 && t->numAnims > 0 && t->numBanks > 0;
    if (t->loaded)
        printf("entities: %d types, %d animations, %d sprite banks from %s\n", t->numTypes, t->numAnims,
               t->numBanks, source);
    return t->loaded;
}

bool anim_poke(EntityTables *t, u32 va, u16 value) {
    bool any = false;
    for (int i = 0; i < t->numAnims; i++) {
        if (!t->animScripts[i] || va < t->animVA[i] || va >= t->animVA[i] + (u32)t->animLen[i] * 2) continue;
        u32 off = va - t->animVA[i];
        if (off & 1) continue;
        t->animScripts[i][off / 2] = value; /* scripts overlap in the EXE: update every copy */
        any = true;
    }
    return any;
}

void entity_tables_free(EntityTables *t) {
    if (t->local) {
        entity_tables_free(t->local);
        free(t->local);
    }
    for (int i = 0; i < t->numAnims; i++) free(t->animScripts[i]);
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < t->numPlayerAnims[c]; i++) free(t->playerAnim[c][i]);
    free(t->exeData);
    memset(t, 0, sizeof *t);
}

static void parse_sen(LevelEntities *le, const Blob *b) {
    if (b->size < 2) return;
    int n = rd16le(b->data);
    if (2 + (size_t)n * 22 > b->size) n = (int)((b->size - 2) / 22);
    le->sen = xcalloc((size_t)n ? (size_t)n : 1, sizeof(SenRecord));
    for (int i = 0; i < n; i++) {
        const u8 *p = b->data + 2 + i * 22;
        SenRecord *r = &le->sen[i];
        r->type = rd16le(p);
        r->x = rd16le(p + 2);
        r->y = rd16le(p + 4);
        r->facing = p[6];
        r->difficulty = p[7];
        r->left = rd16le(p + 8);
        r->right = rd16le(p + 10);
        r->yParam = rd16le(p + 12);
        r->subType = rd16le(p + 14);
        r->link = rd16le(p + 16);
    }
    le->numSen = n;
}

/* What level_load does to the SEN records after reading them. Bit 15 of a
 * record's type is its "on screen / do not create" flag. */
static void sen_fixups(LevelEntities *le, const EntityTables *t, int level) {
    SenRecord *r = le->sen;
    int n = le->numSen;
    /* These rooms have no linked actors. Update barrel throwers before
     * patrols so a new barrel moves on the correct tick. In the stadium
     * update the far lane first, as the runners share a random stream. */
    if (t->cartridge && (level == 23 || (level >= 25 && level <= 27))) {
        int first = level == 23 ? 27 : level == 27 ? 52 : 51;
        int next = 0;
        for (int i = 0; i < n; i++) {
            if (r[i].type != first) continue;
            SenRecord thrower = r[i];
            memmove(&r[next + 1], &r[next], (size_t)(i - next) * sizeof *r);
            r[next++] = thrower;
        }
    }
    /* FUN_0040bf84: catapult Roman (89) -> helper (16) -> catapult (47): link
     * the Roman and the catapult to each other. (The EXE reuses its loop
     * counter for the helper's link, so the scan goes on for that many
     * records instead of the rest.) */
    for (int i = 0, left = n; left > 0 && i < n; i++, left--) {
        if (r[i].type != 0x59 || r[i].link >= n) continue;
        SenRecord *a = &r[r[i].link];
        if (a->type != 0x10) continue;
        int c = a->link;
        /* The ROM stores these in x order. Its first helper points to
         * record 3 and must not truncate the other three crews. */
        if (!t->cartridge) left = c;
        a->link = 0xffff;
        if (c >= n || r[c].type != 0x2f) continue;
        r[c].link = (u16)i;
        r[i].link = (u16)c;
    }
    /* FUN_0040bfeb: seesaw (13) -> its load -> a marker record: the seesaw
     * takes the marker's y as its +0xa, the load is linked back to the
     * seesaw and faces it; the marker never spawns. */
    for (int i = 0; i < n; i++) {
        if (r[i].type != 0xd || (i16)r[i].link < 0 || r[i].link >= n) continue;
        SenRecord *a = &r[r[i].link];
        if ((i16)a->link >= 0) {
            if (a->link >= n) continue;
            SenRecord *m = &r[a->link];
            if (m->type == 0xffff) continue;
            r[i].right = m->y;
            m->type |= 0x8000;
        }
        a->link = (u16)i;
        a->facing = (i16)r[i].x >= (i16)a->x ? 1 : 0;
        a->difficulty = 0; /* (the EXE writes the facing as a word) */
    }
    /* FUN_0040c07a: BONUS23's records get their types from a table in the EXE */
    const EntityTables *source = t->local ? t->local : t;
    if (level == 0x24 && !source->cartridge)
        for (int i = 0; i < n; i++) {
            r[i].type = exe_u16(source, 0x42c7c8u + (u32)i * 2);
            if (r[i].type == 0x3f) r[i].difficulty = 2;
        }
    if (t->local) {
        crossplay_spawns(le, level, source->cartridge);
        r = le->sen;
        n = le->numSen;
    }
    /* FUN_0040c0b8: what there is to collect (for the tally after the level) */
    le->totalCoins = le->totalStars = le->totalItems = 0;
    for (int i = 0; i < n; i++) {
        int ty = r[i].type, b7 = r[i].difficulty;
        if (ty == 0x40 || ty == 0x45) le->totalItems++;
        if (ty == 0x43) le->totalStars++;
        if (ty == 0x44) le->totalCoins++;
        if (ty != 0x3f) continue;
        if (b7 == 2 || b7 == 3) le->totalItems++;
        else if (b7 == 0) le->totalCoins++;
        else if (b7 == 1) le->totalStars++;
        else if (b7 == 5) le->totalCoins += 10;
    }
}

bool level_entities_load(LevelEntities *le, const EntityTables *t, const Assets *a, const Level *lv) {
    memset(le, 0, sizeof *le);
    if (!t->loaded) return false;
    int li = lv->exeIndex < 0 ? 0 : (lv->exeIndex > 49 ? 49 : lv->exeIndex);
    const EntityTables *graphics = t->local ? t->local : t;
    bool spd = graphics->levelSpd[li] != 0;
    le->depth = t->levelDepth[li];
    for (int i = 0; i < t->numBanks; i++) {
        if (rom_only(a)) {rom_object_bank(&le->banks[i],a->rom,50+i);continue;}
        char name[16];
        snprintf(name, sizeof name, "%s", graphics->bankFile[i]);
        if (spd && graphics->bankHasSpd[i]) {
            size_t l = strlen(name);
            if (l > 0) name[l - 1] = 'D';
        }
        if (!spr_load(&le->banks[i], a, name)) memset(&le->banks[i], 0, sizeof le->banks[i]);
    }
    parse_sen(le, &lv->sen);
    sen_fixups(le, t, lv->exeIndex);
    le->spawnX = t->levelSpawn[li][0];
    le->spawnY = t->levelSpawn[li][1];
    spr_load(&le->player, a, graphics->playerBank[1]);
    le->drawSpawnPlayer = true;
    return true;
}

enum { LV_CROSSING = 1, LV_LAKE = 6, LV_PIRATES = 17, LV_BONUS22 = 35 };

void camera_target(const Level *lv, int fbW, int fbH, int focusX, int focusY, int *camX, int *camY) {
    int maxX = lv->widthPx - fbW, maxY = lv->heightPx - fbH;
    int x = focusX - fbW / 2, y = focusY - 132;
    if (x < 0) x = 0;
    if (x >= maxX) x = maxX;
    if (y < 0) y = 0;
    if ((lv->exeIndex == LV_LAKE || lv->exeIndex == LV_BONUS22) && y < 0x18) y = 0x18;
    if (y >= maxY) y = maxY;
    if (lv->exeIndex == LV_CROSSING && y < 0x11) y = 0x10;
    if (lv->exeIndex == LV_BONUS22 && y < 0x1f) y = 0x1e;
    if (lv->exeIndex == LV_PIRATES && y > 0x52f) y = 0x528;
    *camX = x;
    *camY = y;
}

void level_entities_free(LevelEntities *le) {
    for (int i = 0; i < ENT_MAX_BANKS; i++) spr_free(&le->banks[i]);
    spr_free(&le->player);
    free(le->sen);
    memset(le, 0, sizeof *le);
}

static int cmp_y(const void *a, const void *b) {
    const SenRecord *const *ra = a, *const *rb = b;
    return (int)(*ra)->y - (int)(*rb)->y;
}

void entities_draw_static(Framebuffer *fb, const LevelEntities *le, const EntityTables *t, int camX, int camY,
                          int pass, int difficulty) {
    if (!le->sen || !t->loaded) return;
    const SenRecord **order = xmalloc((size_t)le->numSen * sizeof *order);
    int n = 0;
    for (int i = 0; i < le->numSen; i++) order[n++] = &le->sen[i];
    qsort(order, (size_t)n, sizeof *order, cmp_y);

    for (int i = 0; i < n; i++) {
        const SenRecord *r = order[i];
        if (r->type >= t->numTypes) continue;
        const EntityType *et = &t->types[r->type];
        if (et->handler == 0xffffffffu || et->anim >= (u32)t->numAnims) continue;
        if ((int)(r->subType & 0xff) > difficulty) continue; /* FUN_00417be4: SEN byte 14 */
        if ((pass == 0) != ((int)r->y <= le->depth)) continue;
        int sx = r->x - camX, sy = r->y - camY;
        if (sx < -160 || sx > fb->w + 160 || sy < -160 || sy > fb->h + 200) continue;
        const u16 *s = t->animScripts[et->anim];
        if (!s || s[0] == 0xffff || s[0] == 0xfffe) continue;
        int frame = s[0], bankId = s[1], bank = bankId - ENT_FIRST_BANK;
        if (bank < 0 || bank >= t->numBanks) continue;
        bool mirror = r->facing != 0;
        /* FUN_0041846e: Romans are a body sprite (the animation frame) drawn
         * 10 px up plus a legs sprite (frame = entity +0x4c, 0 at spawn) at
         * the feet. The legs sort just below the body, so they draw first. */
        if (bankId == BANK_ROMANS1 && frame >= 10 && frame < 20) {
            int dx = t->romanBodyDx[frame - 10], dy = t->romanBodyDy[frame - 10];
            spr_draw(fb, &le->banks[bank], 0, sx, sy, mirror, false);
            spr_draw(fb, &le->banks[bank], frame, sx + (mirror ? -dx : dx), sy - 10 + dy, mirror, false);
            continue;
        }
        if (bankId == BANK_ROMANS4) {
            spr_draw(fb, &le->banks[bank], 0, sx, sy, mirror, false);
            spr_draw(fb, &le->banks[bank], frame, sx, sy - 10, mirror, false);
            continue;
        }
        spr_draw(fb, &le->banks[bank], frame, sx, sy, mirror, false);
    }
    free(order);
    if (le->drawSpawnPlayer && (pass == 0) == (le->spawnY <= le->depth))
        spr_draw(fb, &le->player, 0, le->spawnX - camX, le->spawnY - camY, false, false);
}

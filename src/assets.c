#include "assets.h"
#include "disc.h"

#include <ctype.h>

/* ── EPF LZW ──────────────────────────────────────────────────────────────
 * Based on the EPFArchive / libgamearchive filter-epfs algorithm.
 */

#define LZW_MAX_BITS 14
#define LZW_DICT_SIZE (1 << LZW_MAX_BITS)
#define LZW_STACK_SIZE 4096

typedef struct {
    i32 dict[LZW_DICT_SIZE];
    i32 chr[LZW_DICT_SIZE];
    u8 stack[LZW_STACK_SIZE];
} LzwState;

static u32 lzw_read_bits(const u8 *data, size_t size, size_t bitIndex, int bitsNo) {
    size_t bytePos = bitIndex >> 3;
    int bitOff = (int)(bitIndex & 7);
    u32 val = 0;
    for (int i = 0; i < 4; i++) {
        size_t idx = bytePos + (size_t)i;
        val = (val << 8) | (idx < size ? data[idx] : 0);
    }
    val = (val << bitOff) >> (32 - bitsNo);
    return val;
}

static void lzw_reset_dict(LzwState *s) {
    for (int i = 0; i < LZW_DICT_SIZE; i++) {
        s->dict[i] = -1;
        s->chr[i] = -1;
    }
    for (int i = 0; i < 256; i++) {
        s->dict[i] = -1;
        s->chr[i] = i;
    }
}

static i32 lzw_root_char(LzwState *s, i32 code) {
    i32 c = code;
    int tries = LZW_STACK_SIZE;
    while (s->dict[c] != -1) {
        if (--tries == 0) return -1;
        c = s->dict[c];
    }
    return s->chr[c];
}

static size_t lzw_output(LzwState *s, u8 *out, size_t outPos, size_t outSize, i32 dic, i32 ch) {
    int sp = LZW_STACK_SIZE - 1;
    for (;;) {
        if (sp < 0) return 0;
        s->stack[sp--] = (u8)(ch & 0xff);
        if (dic != -1) {
            ch = s->chr[dic];
            dic = s->dict[dic];
        } else {
            break;
        }
    }
    size_t count = (size_t)(LZW_STACK_SIZE - 1 - sp);
    size_t avail = outSize - outPos;
    size_t written = count < avail ? count : avail;
    memcpy(out + outPos, s->stack + sp + 1, written);
    return written;
}

size_t epf_lzw_decompress(const u8 *in, size_t inSize, u8 *out, size_t outSize) {
    if (outSize == 0) return 0;
    LzwState *s = xmalloc(sizeof *s);
    lzw_reset_dict(s);

    i32 curpos = 256;
    int bitlen = 9;
    size_t counter = 0;
    i32 changeBits = (1 << bitlen) - 2;
    i32 finishCW = (1 << bitlen) - 1;
    size_t outPos = 0;

    i32 currCode = (i32)lzw_read_bits(in, inSize, counter, bitlen);
    counter += (size_t)bitlen;
    i32 c = lzw_root_char(s, currCode);
    outPos += lzw_output(s, out, outPos, outSize, s->dict[currCode], s->chr[currCode]);

    i32 prevCode;
    while (curpos != finishCW && outPos < outSize && counter + (size_t)bitlen <= inSize * 8) {
        prevCode = currCode;
        currCode = (i32)lzw_read_bits(in, inSize, counter, bitlen);
        counter += (size_t)bitlen;

        if (currCode == changeBits) {
            lzw_reset_dict(s);
            curpos = 256;
        } else if (curpos != finishCW) {
            if (currCode == finishCW) break;

            if (s->chr[currCode] != -1) {
                c = lzw_root_char(s, currCode);
                outPos += lzw_output(s, out, outPos, outSize, s->dict[currCode], s->chr[currCode]);
            } else {
                c = lzw_root_char(s, prevCode);
                outPos += lzw_output(s, out, outPos, outSize, prevCode, c);
            }
            if (c < 0) break;

            if (prevCode != changeBits && curpos < LZW_DICT_SIZE) {
                s->dict[curpos] = prevCode;
                s->chr[curpos] = c;
                curpos++;
            }

            if (curpos == changeBits && bitlen < LZW_MAX_BITS) {
                bitlen++;
                changeBits = (1 << bitlen) - 2;
                finishCW = (1 << bitlen) - 1;
            }
        }
    }

    free(s);
    return outPos;
}

/* ── EPF archive ────────────────────────────────────────────────────────── */

#define EPF_HEADER_SIZE 11
#define EPF_FAT_ENTRY_SIZE 22

static bool epf_parse(Epf *epf, const char *path) {
    if (!epf->data) {
        logw("cannot read %s", path);
        return false;
    }
    if (epf->size < EPF_HEADER_SIZE || memcmp(epf->data, "EPFS", 4) != 0) {
        logw("%s: bad EPF signature", path);
        epf_close(epf);
        return false;
    }
    u32 fatOffset = rd32le(epf->data + 4);
    int numFiles = rd16le(epf->data + 9);
    if (!numFiles || fatOffset < EPF_HEADER_SIZE || fatOffset > epf->size ||
        (size_t)numFiles * EPF_FAT_ENTRY_SIZE > epf->size - fatOffset) {
        logw("%s: FAT out of range", path);
        epf_close(epf);
        return false;
    }

    epf->entries = xcalloc((size_t)numFiles, sizeof(EpfEntry));
    epf->count = numFiles;
    u32 dataOffset = EPF_HEADER_SIZE;
    for (int i = 0; i < numFiles; i++) {
        const u8 *p = epf->data + fatOffset + (size_t)i * EPF_FAT_ENTRY_SIZE;
        EpfEntry *e = &epf->entries[i];
        memcpy(e->name, p, 12);
        e->name[12] = 0;
        for (int k = 0; k < 13; k++) {
            if (e->name[k] == 0) break;
            e->name[k] = (char)toupper((unsigned char)e->name[k]);
        }
        e->compressed = p[13] != 0;
        e->compSize = rd32le(p + 14);
        e->realSize = rd32le(p + 18);
        if (e->compSize > fatOffset - dataOffset || e->realSize > 16 * 1024 * 1024) {
            logw("%s: invalid entry %s", path, e->name);
            epf_close(epf);
            return false;
        }
        e->offset = dataOffset;
        dataOffset += e->compSize;
    }
    return true;
}

bool epf_open(Epf *epf, const char *path) {
    memset(epf, 0, sizeof *epf);
    epf->data = read_file(path, &epf->size);
    return epf_parse(epf, path);
}

void epf_close(Epf *epf) {
    free(epf->data);
    free(epf->entries);
    memset(epf, 0, sizeof *epf);
}

static bool name_eq_nocase(const char *a, const char *b) {
    for (;; a++, b++) {
        int ca = toupper((unsigned char)*a), cb = toupper((unsigned char)*b);
        if (ca != cb) return false;
        if (ca == 0) return true;
    }
}

const EpfEntry *epf_find(const Epf *epf, const char *name) {
    for (int i = 0; i < epf->count; i++)
        if (name_eq_nocase(epf->entries[i].name, name)) return &epf->entries[i];
    return NULL;
}

u8 *epf_read_entry(const Epf *epf, const EpfEntry *e, size_t *outSize) {
    if ((size_t)e->offset + e->compSize > epf->size) {
        logw("%s: entry data out of range", e->name);
        return NULL;
    }
    const u8 *raw = epf->data + e->offset;
    u8 *out;
    size_t size;
    if (e->compressed) {
        size = e->realSize;
        out = xmalloc(size + 1);
        size_t got = epf_lzw_decompress(raw, e->compSize, out, size);
        if (got != size) {
            logw("%s: LZW produced %zu of %zu bytes", e->name, got, size);
            free(out);
            return NULL;
        }
    } else {
        size = e->compSize;
        out = xmalloc(size + 1);
        memcpy(out, raw, size);
    }
    out[size] = 0;
    if (outSize) *outSize = size;
    return out;
}

/* ── Assets front-end ───────────────────────────────────────────────────── */

static void join_path(char *dst, size_t cap, const char *dir, const char *name) {
    snprintf(dst, cap, "%s/%s", dir, name);
}

static bool open_disc(Assets *a, const char *path) {
    DiscFiles files;
    if (!disc_read(&files, path)) return false;
    a->epf.data = files.epf;
    a->epf.size = files.epfSize;
    if (!epf_parse(&a->epf, path)) {
        free(files.win);
        return false;
    }
    a->haveEpf = true;
    a->discWin = files.win;
    a->discWinSize = files.winSize;
    return true;
}

static bool open_pc(Assets *a, const char *path) {
    memset(a, 0, sizeof *a);
    char tmp[1200];

    if (dir_exists(path)) {
        snprintf(a->dir, sizeof a->dir, "%s", path);
        a->haveDir = true;
        join_path(tmp, sizeof tmp, path, "OBELIX.EPF");
        if (!file_exists(tmp)) join_path(tmp, sizeof tmp, path, "obelix.epf");
        if (file_exists(tmp)) a->haveEpf = epf_open(&a->epf, tmp);
        else if (!assets_exists(a, "ACTEND.LBM")) {
            const char *const paths[] = {"disk1/data1.cab", "DISK1/DATA1.CAB", "data1.cab", "DATA1.CAB"};
            for (size_t i = 0; i < sizeof paths / sizeof *paths; i++) {
                join_path(tmp, sizeof tmp, path, paths[i]);
                if (file_exists(tmp)) return open_disc(a, tmp);
            }
        }
    } else if (file_exists(path)) {
        FILE *fp = open_binary(path);
        if (!fp) return false;
        u8 header[4];
        bool epf = fread(header, 1, 4, fp) == 4 && !memcmp(header, "EPFS", 4);
        fclose(fp);
        if (!epf) return open_disc(a, path);
        a->haveEpf = epf_open(&a->epf, path);
        if (!a->haveEpf) return false;
    } else {
        logw("%s: no such file or directory", path);
        return false;
    }

    if (!a->haveEpf && !assets_exists(a, "ACTEND.LBM")) {
        logw("%s: neither OBELIX.EPF nor extracted game files found", path);
        return false;
    }
    return true;
}

/* Maps and entity records come from the cartridge. Menu and character
 * sprites, animation tables and PC room corrections still need a PC copy. */
bool assets_open_game(Assets *a, const char *path, const char *pc) {
    memset(a,0,sizeof *a);
    ZipMember cart;
    CartridgeKind kind=cartridge_read(path,&cart);
    if (kind==CART_NONE) return open_pc(a,path);
    a->kind=kind;
    if (kind!=CART_OBELIX) return false;
    if (!pc || !*pc) pc=getenv("AO_PC_DATA");
    char sibling[4096];
    if (!pc || !*pc) {
        const char *tail=path+strlen(path);
        while (tail>path && tail[-1]!='/' && tail[-1]!='\\') tail--;
        snprintf(sibling,sizeof sibling,"%.*sOBELIX.EPF",(int)(tail-path),path);
        if (file_exists(sibling)) pc=sibling;
        else {
            snprintf(sibling,sizeof sibling,"%.*sAsterix.iso",(int)(tail-path),path);
            if (file_exists(sibling)) pc=sibling;
            else if (file_exists("OBELIX/OBELIX.EPF")) pc="OBELIX/OBELIX.EPF";
        }
    }
    if (!pc || !*pc || !open_pc(a,pc)) {
        free(cart.data);
        a->kind=kind;
        logw("SNES native mode also needs a PC source. Choose one first or use --pc-data.");
        return false;
    }
    a->kind=kind;
    a->rom=cart.data;
    snprintf(a->companion,sizeof a->companion,"%s",pc);
    printf("SNES native levels from %s, PC support files from %s\n",path,pc);
    return true;
}

bool assets_open(Assets *a, const char *path) {
    return assets_open_game(a,path,NULL);
}

void assets_close(Assets *a) {
    free(a->rom);
    free(a->discWin);
    if (a->haveEpf) epf_close(&a->epf);
    memset(a, 0, sizeof *a);
}

static bool loose_path(const Assets *a, const char *name, char *dst, size_t cap) {
    if (!a->haveDir) return false;
    join_path(dst, cap, a->dir, name);
    if (file_exists(dst)) return true;
    char lower[64];
    size_t n = strlen(name);
    if (n >= sizeof lower) return false;
    for (size_t i = 0; i <= n; i++) lower[i] = (char)tolower((unsigned char)name[i]);
    join_path(dst, cap, a->dir, lower);
    return file_exists(dst);
}

u8 *assets_read(const Assets *a, const char *name, size_t *outSize) {
    char p[1200];
    if (loose_path(a, name, p, sizeof p)) return read_file(p, outSize);
    if (a->discWin && name_eq_nocase(name, "OBELIXW.EXE")) {
        u8 *copy = xmalloc(a->discWinSize + 1);
        memcpy(copy, a->discWin, a->discWinSize + 1);
        if (outSize) *outSize = a->discWinSize;
        return copy;
    }
    if (a->haveEpf) {
        const EpfEntry *e = epf_find(&a->epf, name);
        if (e) return epf_read_entry(&a->epf, e, outSize);
    }
    return NULL;
}

bool assets_exists(const Assets *a, const char *name) {
    char p[1200];
    if (loose_path(a, name, p, sizeof p)) return true;
    if (a->discWin && name_eq_nocase(name, "OBELIXW.EXE")) return true;
    return a->haveEpf && epf_find(&a->epf, name) != NULL;
}

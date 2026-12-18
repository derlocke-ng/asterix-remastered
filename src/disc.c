#include "disc.h"
#include "cartridge.h"

#include <ctype.h>
#include <limits.h>
#include <zlib.h>

enum { SECTOR = 2048, MAX_DIRS = 256, MAX_DIR = 256 * 1024, MAX_MEMBER = 16 * 1024 * 1024 };

typedef struct {
    u32 sector, size;
} Extent;

static bool name_is(const u8 *name, size_t n, const char *want) {
    size_t len = strlen(want);
    if (len > n || (len < n && name[len] != ';' && name[len] != 0)) return false;
    for (size_t i = 0; i < len; i++)
        if (toupper(name[i]) != want[i]) return false;
    return true;
}

/* The 1999 disc has a single-volume InstallShield 5 cabinet. Each compressed
 * member is raw DEFLATE with a sync flush at its end, no final block. */
static u8 *unpack(const u8 *src, u32 packed, u32 size, u16 flags) {
    if (!size || size > MAX_MEMBER || !packed || (flags != 0 && flags != 4)) return NULL;
    u8 *dst = xmalloc(size + 1);
    dst[size] = 0;
    if (flags == 0) {
        if (packed != size) { free(dst); return NULL; }
        memcpy(dst, src, size);
        return dst;
    }
    z_stream z = {0};
    z.next_in = (Bytef *)src;
    z.avail_in = packed;
    z.next_out = dst;
    z.avail_out = size + 1;
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) { free(dst); return NULL; }
    int rc = inflate(&z, Z_SYNC_FLUSH);
    if (rc == Z_OK && !z.avail_in && packed >= 4 && !memcmp(src + packed - 4, "\0\0\xff\xff", 4)) {
        u8 end[] = {3, 0};
        z.next_in = end;
        z.avail_in = sizeof end;
        rc = inflate(&z, Z_FINISH);
    }
    bool ok = rc == Z_STREAM_END && !z.avail_in && z.total_out == size;
    inflateEnd(&z);
    if (!ok) { free(dst); return NULL; }
    return dst;
}

/* Standard single-volume ZIP. Use the central directory so data
 * descriptors and comments work, and skip the bundled raw CD track.
 * Names are used for matching only. Nothing is extracted to disk. */
static bool zip_entry(FILE *fp, u32 limit, const u8 *entry, ZipMember *member) {
    u32 pos = rd32le(entry + 42), packed = rd32le(entry + 20), size = rd32le(entry + 24);
    u16 method = rd16le(entry + 10);
    if (member->data || (rd16le(entry + 8) & 1) || (method != 0 && method != 8) ||
        !size || size > MAX_MEMBER || !packed || packed > MAX_MEMBER) return false;
    u8 local[30];
    if (pos > limit || limit - pos < sizeof local || fseek(fp, (long)pos, SEEK_SET) ||
        fread(local, 1, sizeof local, fp) != sizeof local || memcmp(local, "PK\003\004", 4) ||
        rd16le(local + 8) != method || rd16le(local + 26) != rd16le(entry + 28)) return false;
    u32 skip = rd16le(local + 26) + rd16le(local + 28);
    pos += sizeof local;
    if (skip > limit - pos || packed > limit - pos - skip || fseek(fp, skip, SEEK_CUR)) return false;
    u8 *buf = xmalloc(packed);
    if (fread(buf, 1, packed, fp) == packed)
        member->data = unpack(buf, packed, size, method == 8 ? 4 : 0);
    free(buf);
    member->size = size;
    return member->data && crc32(0, member->data, size) == rd32le(entry + 16);
}

static bool zip_directory(FILE *fp, long len, ZipMember *members, size_t count) {
    if (len < 22 || (uint64_t)len > UINT32_MAX) return false;
    long tail = len < 65535 + 22 ? len : 65535 + 22;
    u8 *buf = xmalloc((size_t)tail);
    if (fseek(fp, len - tail, SEEK_SET) || fread(buf, 1, tail, fp) != (size_t)tail) {
        free(buf);
        return false;
    }
    long end = tail - 22;
    while (end >= 0 && (memcmp(buf + end, "PK\005\006", 4) || end + 22 + rd16le(buf + end + 20) != tail)) end--;
    if (end < 0 || rd32le(buf + end + 4) || rd16le(buf + end + 8) != rd16le(buf + end + 10)) {
        free(buf);
        return false;
    }
    u16 files = rd16le(buf + end + 10);
    u32 bytes = rd32le(buf + end + 12), offset = rd32le(buf + end + 16);
    free(buf);
    if (!files || bytes < 46 || bytes > MAX_DIR || (uint64_t)offset + bytes != (uint64_t)(len - tail + end) ||
        fseek(fp, (long)offset, SEEK_SET)) return false;
    buf = xmalloc(bytes);
    bool ok = fread(buf, 1, bytes, fp) == bytes;
    const u8 *entry = buf;
    for (int i = 0; ok && i < files; i++) {
        if (bytes < 46 || memcmp(entry, "PK\001\002", 4)) { ok = false; break; }
        u32 n = rd16le(entry + 28);
        u32 span = 46 + n + rd16le(entry + 30) + rd16le(entry + 32);
        if (span > bytes || rd16le(entry + 34)) { ok = false; break; }
        const u8 *name = entry + 46;
        for (u32 j = n; j > 0; j--) {
            if (name[j - 1] == '/' || name[j - 1] == '\\') { name += j; n -= j; break; }
        }
        for (size_t j = 0; j < count; j++) {
            const char *want = members[j].name;
            size_t k = strlen(want);
            if (n < k || (n != k && want[0] != '.')) continue;
            if (name_is(name + n - k, k, want)) {
                ok = zip_entry(fp, offset, entry, &members[j]);
                break;
            }
        }
        bytes -= span;
        entry += span;
    }
    free(buf);
    return ok && bytes == 0;
}

bool zip_read(FILE *fp, long len, ZipMember *members, size_t count) {
    if (zip_directory(fp, len, members, count)) return true;
    for (size_t i = 0; i < count; i++) {
        free(members[i].data);
        members[i].data = NULL;
        members[i].size = 0;
    }
    return false;
}

static bool cabinet(DiscFiles *out, const u8 *cab, size_t len) {
    if (len < 20 || memcmp(cab, "ISc(", 4) || cab[4] != 4) return false;
    u32 base = rd32le(cab + 12);
    if (base > len || len - base < 44) return false;
    const u8 *desc = cab + base;
    u32 offset = rd32le(desc + 12), bytes = rd32le(desc + 20);
    u32 dirs = rd32le(desc + 28), files = rd32le(desc + 40);
    if (offset > len - base || bytes > len - base - offset ||
        dirs > bytes / 4 || files > bytes / 4 - dirs) return false;
    const u8 *table = desc + offset;
    for (u32 i = dirs; i < dirs + files; i++) {
        u32 pos = rd32le(table + i * 4);
        if (pos > bytes || bytes - pos < 42) return false;
        const u8 *entry = table + pos;
        u32 name = rd32le(entry);
        if (name >= bytes) return false;
        bool epf = name_is(table + name, bytes - name, "OBELIX.EPF");
        if (!epf && !name_is(table + name, bytes - name, "OBELIXW.EXE")) continue;
        u32 size = rd32le(entry + 10), packed = rd32le(entry + 14), data = rd32le(entry + 38);
        if (data > len || packed > len - data) return false;
        u8 **dst = epf ? &out->epf : &out->win;
        if (*dst) return false;
        *dst = unpack(cab + data, packed, size, rd16le(entry + 8));
        if (!*dst) return false;
        if (epf) out->epfSize = size;
        else out->winSize = size;
    }
    return out->epf && out->win;
}

static Extent extent(const u8 *record) {
    return (Extent){rd32le(record + 2), rd32le(record + 10)};
}

static u8 *read_extent(FILE *fp, long len, Extent e, u32 limit) {
    uint64_t start = (uint64_t)e.sector * SECTOR;
    if (!e.size || e.size > limit || start + e.size > (uint64_t)len ||
        fseek(fp, (long)start, SEEK_SET) != 0) return NULL;
    u8 *data = xmalloc(e.size + 1);
    if (fread(data, 1, e.size, fp) != e.size) { free(data); return NULL; }
    data[e.size] = 0;
    return data;
}

static bool iso_read(DiscFiles *out, FILE *fp, long len) {
    Extent dirs[MAX_DIRS], cab = {0};
    int count = 0;
    if (fseek(fp, 16 * SECTOR, SEEK_SET) != 0) return false;
    for (int i = 0; i < 32; i++) {
        u8 vd[SECTOR];
        if (fread(vd, 1, sizeof vd, fp) != sizeof vd || memcmp(vd + 1, "CD001", 5) || vd[6] != 1) return false;
        if (vd[0] == 255) break;
        if (vd[0] != 1) continue;
        if (rd16le(vd + 128) != SECTOR || vd[156] < 34) return false;
        dirs[count++] = extent(vd + 156);
        break;
    }
    for (int i = 0; i < count; i++) {
        Extent epf = {0}, win = {0};
        u8 *dir = read_extent(fp, len, dirs[i], MAX_DIR);
        if (!dir) return false;
        for (u32 pos = 0; pos < dirs[i].size;) {
            const u8 *r = dir + pos;
            u32 n = r[0];
            if (!n) { pos += SECTOR - pos % SECTOR; continue; }
            if (n < 34 || n > dirs[i].size - pos || 33u + r[32] > n) { free(dir); return false; }
            pos += n;
            if (r[1] || (r[25] & 0x80) || r[26] || r[27]) continue; /* extended/interleaved/multi-extent */
            const u8 *name = r + 33;
            if (r[25] & 2) {
                if (r[32] == 1 && name[0] <= 1) continue; /* self, parent */
                Extent child = extent(r);
                int j = 0;
                while (j < count && dirs[j].sector != child.sector) j++;
                if (j == count && count < MAX_DIRS) dirs[count++] = child;
            } else if (name_is(name, r[32], "OBELIX.EPF")) epf = extent(r);
            else if (name_is(name, r[32], "OBELIXW.EXE")) win = extent(r);
            else if (name_is(name, r[32], "DATA1.CAB")) cab = extent(r);
        }
        free(dir);
        if (epf.size) {
            out->epf = read_extent(fp, len, epf, MAX_MEMBER);
            out->epfSize = epf.size;
            if (win.size) {
                out->win = read_extent(fp, len, win, MAX_MEMBER);
                out->winSize = win.size;
            }
            return out->epf && (!win.size || out->win);
        }
    }
    u8 *buf = read_extent(fp, len, cab, MAX_MEMBER);
    bool ok = buf && cabinet(out, buf, cab.size);
    free(buf);
    return ok;
}

bool disc_read(DiscFiles *out, const char *path) {
    memset(out, 0, sizeof *out);
    FILE *fp = open_binary(path);
    if (!fp) return false;
    u8 header[4];
    bool ok = false;
    if (fread(header, 1, 4, fp) == 4 && !fseek(fp, 0, SEEK_END)) {
        long len = ftell(fp);
        if (len > 0 && len <= MAX_MEMBER && !memcmp(header, "ISc(", 4)) {
            u8 *buf = read_extent(fp, len, (Extent){0, (u32)len}, MAX_MEMBER);
            ok = buf && cabinet(out, buf, (size_t)len);
            free(buf);
        } else if (!memcmp(header, "PK\003\004", 4)) {
            ZipMember files[] = {{.name = "OBELIX.EPF"}, {.name = "OBELIXW.EXE"}};
            ok = zip_read(fp, len, files, 2) && files[0].data;
            out->epf = files[0].data;
            out->epfSize = files[0].size;
            out->win = files[1].data;
            out->winSize = files[1].size;
        } else if (len > 0) ok = iso_read(out, fp, len);
    }
    fclose(fp);
    if (!ok) {
        free(out->epf);
        free(out->win);
        memset(out, 0, sizeof *out);
        logw("%s: expected a PC ZIP or ISO with OBELIX.EPF, or the game's InstallShield data1.cab", path);
    }
    return ok;
}

/* Classify by contents, including archives whose names say nothing about
 * the platform. Discard any copier header before checking the revision.
 * PC discs are never loaded wholesale to probe them. */
CartridgeKind cartridge_read(const char *path, ZipMember *cart) {
    memset(cart, 0, sizeof *cart);
    if (!file_exists(path)) return CART_NONE;
    FILE *f = open_binary(path);
    if (!f) return CART_NONE;
    u8 sig[4];
    if (fread(sig, 1, 4, f) != 4 || fseek(f, 0, SEEK_END)) {
        fclose(f);
        return CART_NONE;
    }
    long size = ftell(f);
    if (!memcmp(sig, "PK\003\004", 4)) {
        ZipMember files[] = {{.name = ".SFC"}, {.name = ".SMC"}, {.name = ".ROM"}};
        bool valid = zip_read(f, size, files, 3);
        fclose(f);
        if (!valid) return CART_BAD_ZIP;
        int n = 0;
        for (int i = 0; i < 3; i++) if (files[i].data) {
            if (++n == 1) *cart = files[i];
            else free(files[i].data);
        }
        if (!n) return CART_NONE;
        if (n > 1) {
            free(cart->data);
            cart->data = NULL;
            return CART_BAD_ZIP;
        }
    } else {
        fclose(f);
        if (size < 32768 || size > 8389120 || (size % 32768 && size % 32768 != 512) ||
            !memcmp(sig, "EPFS", 4) || !memcmp(sig, "ISc(", 4)) return CART_NONE;
        cart->data = read_file(path, &cart->size);
        if (!cart->data) return CART_NONE;
    }
    size_t off = 0x7fc0 + (cart->size % 32768 == 512 ? 512 : 0);
    if (cart->size >= off + 21 && !memcmp(cart->data + off, "OBELIX ", 7)) {
        if (off!=0x7fc0) {
            cart->size-=512;
            memmove(cart->data, cart->data+512, cart->size);
        }
        if (cart->size == CARTRIDGE_SIZE && crc32(0,cart->data,CARTRIDGE_SIZE)==0x83af6152u)
            return CART_OBELIX;
        free(cart->data);
        cart->data = NULL;
        return CART_UNSUPPORTED;
    }
    bool other = cart->size >= off + 21 && !memcmp(cart->data + off, "ASTERIX", 7);
    free(cart->data);
    cart->data = NULL;
    return other || cart->name ? CART_WRONG_GAME : CART_NONE;
}

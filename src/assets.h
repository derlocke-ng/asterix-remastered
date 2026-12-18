#ifndef AO_ASSETS_H
#define AO_ASSETS_H

#include "disc.h"

/*
 * Game data access. Two sources are supported, checked in this order:
 *   1. A directory of loose files (e.g. extracted/epf/ from the JS tools)
 *   2. OBELIX.EPF (the shipped archive, LZW-compressed entries)
 *
 * Also accepts PC ZIP archives, ISO-9660 discs and InstallShield data1.cab (read in memory).
 */

typedef struct {
    char name[13];
    bool compressed;
    u32 offset;
    u32 compSize;
    u32 realSize;
} EpfEntry;

typedef struct {
    u8 *data;
    size_t size;
    EpfEntry *entries;
    int count;
} Epf;

typedef struct {
    u8 *rom;
    char companion[4096]; /* selected PC support file for native ROM levels */
    CartridgeKind kind;
    Epf epf;
    bool haveEpf;
    u8 *discWin;
    size_t discWinSize;
    char dir[1024];
    bool haveDir;
} Assets;

static inline bool rom_only(const Assets *a) { return a->rom && !a->companion[0]; }

bool assets_open_game(Assets *a, const char *path, const char *pc);
bool assets_open(Assets *a, const char *path);
void assets_close(Assets *a);

/* Returns malloc'd buffer or NULL if the file does not exist in any source.
 * Zero-length files return a non-NULL buffer with *outSize == 0. */
u8 *assets_read(const Assets *a, const char *name, size_t *outSize);
bool assets_exists(const Assets *a, const char *name);

/* Low-level EPF access (exposed for tools/tests). */
bool epf_open(Epf *epf, const char *path);
void epf_close(Epf *epf);
const EpfEntry *epf_find(const Epf *epf, const char *name);
u8 *epf_read_entry(const Epf *epf, const EpfEntry *e, size_t *outSize);

/* EPF LZW: 9..14-bit codes, MSB-first, reset=(1<<n)-2, eof=(1<<n)-1,
 * bit length not reset on dictionary reset. Returns bytes written. */
size_t epf_lzw_decompress(const u8 *in, size_t inSize, u8 *out, size_t outSize);

#endif

#ifndef AO_SAVE_H
#define AO_SAVE_H
#include "world.h"

typedef enum { SAVE_PC, SAVE_PAIRED, SAVE_ROM } SaveSource;
static inline SaveSource save_source(const Assets *a) {
    return rom_only(a) ? SAVE_ROM : a->rom ? SAVE_PAIRED : SAVE_PC;
}
static inline const char *save_prefix(SaveSource s) {
    return s == SAVE_ROM ? "rom" : s == SAVE_PAIRED ? "snes" : "pc";
}
enum { SAVE_SLOTS = 3 };
typedef struct {
    int hero, level, points, width, height, difficulty, behavior;
    bool exists, valid;
    int64_t modified;
} SaveInfo;

/* Slots start at 1. Save files are local to the current data platform. */
SaveInfo save_info(SaveSource cartridge, int slot);
int save_latest(SaveSource cartridge);
bool save_write(World *w, int slot, int behavior);
bool save_restore(World *w, int slot, int *behavior);
#endif

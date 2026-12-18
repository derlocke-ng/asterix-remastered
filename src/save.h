#ifndef AO_SAVE_H
#define AO_SAVE_H
#include "world.h"

enum { SAVE_SLOTS = 3 };
typedef struct {
    int hero, level, points, width, height, difficulty, behavior;
    bool exists, valid;
    int64_t modified;
} SaveInfo;

/* Slots start at 1. Save files are local to the current data platform. */
SaveInfo save_info(bool cartridge, int slot);
int save_latest(bool cartridge);
bool save_write(World *w, int slot, int behavior);
bool save_restore(World *w, int slot, int *behavior);
#endif

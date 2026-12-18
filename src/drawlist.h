#ifndef AO_DRAWLIST_H
#define AO_DRAWLIST_H

#include "common.h"

/*
 * The EXE's three sprite lists (0x42dd14 / 0x42dd20): what a frame shows of
 * the players, the entities and the overlays the game logic draws (level
 * card, scoreboards). Each is kept sorted by a key (about the feet's y); the
 * renderer draws list 2 behind everything, list 1 between the back and the
 * front tile layers (split by y at the level's depth, 0x42c534), list 0 over
 * all tile layers but the front backdrop (FUN_0040cfd6).
 *
 * Entries are in world coordinates, bottom-centre anchored (FUN_00409d1c);
 * `bank` is the sprite slot (0x42b860) with bit 30 for mirrored.
 */
#define DRAW_LISTS 3
#define DRAW_MAX 256

typedef struct {
    int x, y, frame;
    u32 bank;
    int key;
} DrawCmd;

typedef struct DrawLists {
    DrawCmd c[DRAW_LISTS][DRAW_MAX];
    int n[DRAW_LISTS];
} DrawLists;

void draw_clear(DrawLists *d);
/* FUN_0040db17: the key is y with a few bank-specific nudges */
void draw_add(DrawLists *d, int list, int x, int y, int frame, u32 bank);
/* FUN_0040dc03: with the caller's key (the players) */
void draw_add_key(DrawLists *d, int list, int x, int y, int frame, u32 bank, int key);

#endif

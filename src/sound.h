#ifndef AO_SOUND_H
#define AO_SOUND_H

#include "common.h"

/* PC calls to 0x40886f use EDX for the bank and EBX for the sample.
 * Each bank fits in 16 bits. Repeating a sound restarts the same voice. */
enum {
    FX_MENU = 0,
    FX_BULL = 1,
    FX_BIRD = 2,
    FX_COIN = 8,
    FX_JUMP_A = 12,
    FX_SKID = 16 + 8,
    FX_THROW = 16 + 10,
    FX_HURT_A = 16 + 11,
    FX_FALL = 16 + 12,
    FX_BONUS = 32 + 2,
    FX_SAFE = 32 + 3,
    FX_LIFE = 32 + 4,
    FX_STAR = 32 + 5,
    FX_JUMP_O = 32 + 6,
    FX_SWING = 32 + 7,
    FX_HIT = 32 + 8,
    FX_HURT_O = 32 + 9,
    /* Extra cartridge cues live outside the three PC banks. */
    FX_LAND = 48,
    FX_NAVIGATE = 49,
    FX_BARK = 50
};
#define SOUND(id) (UINT64_C(1) << (id))

#endif

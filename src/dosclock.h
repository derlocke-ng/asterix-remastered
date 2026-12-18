#ifndef AO_DOSCLOCK_H
#define AO_DOSCLOCK_H

#include <stdint.h>

/* OBELIX.EXE programs PIT channel 0 with divisor 0x4d58. Music and
 * the opening follow this interrupt, independent of gameplay substeps. */
#define DOS_PIT_HZ 1193182u
#define DOS_PIT_DIVISOR 19800u

static inline uint32_t dos_interrupts(uint32_t screen_ticks) {
    return (uint32_t)((uint64_t)screen_ticks * DOS_PIT_HZ / (60 * DOS_PIT_DIVISOR));
}

#endif

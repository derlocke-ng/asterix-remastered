#ifndef AO_PRACTICE_H
#define AO_PRACTICE_H
#include "world.h"

enum { NO_DAMAGE, EXTRA_LIVES, STOP_CLOCK, SLOW_MOTION, AUTO_RUN, CHEAT_COUNT };
typedef struct {
    bool enabled[CHEAT_COUNT], openDebug, snes, coop, partnerSnes;
    u16 partnerInput;
    int current, jump; /* EXE indices, -1 for no request */
} Practice;

enum { PRACTICE_COUNT = 44, HISTORY_COUNT = 300 };
extern const int practice_levels[PRACTICE_COUNT];
int practice_index(int level);
bool practice_start(World *w, int level, int difficulty, int hero);
bool practice_step(World *w, const Practice *settings, u16 input, int *time);

typedef struct {
    u8 *buffer;
    size_t stride;
    World *owner;
    int level, head, count, divider;
} History;
size_t world_snapshot(World *w, u8 *bytes, bool restore);
void history_reset(History *h);
void history_record(History *h, World *w);
bool history_back(History *h, World *w);
#endif

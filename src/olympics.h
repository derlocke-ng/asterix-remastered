#ifndef AO_OLYMPICS_H
#define AO_OLYMPICS_H

#include "entsim.h"

/*
 * The Olympic Games (OLYMPIA's stadium GAMES and its events RUNNING, SAUT =
 * hurdles, JAVELOT = javelin) and the bull run (BULL): the player is driven
 * by FUN_0041277a instead of the normal states, his speed comes from
 * hammering the run key, and the frame/bank are set directly.
 *
 * Three competitors: [0] the Greek (type 53, result 0x432454), [1] the Roman
 * (type 51, 0x432458), [2] the player (0x43245c). Times are race-clock ticks
 * (lower wins), javelin results distances in pixels past the line (higher
 * wins). Each event has three attempts; the best result of each competitor
 * gets 3/2/1 points by rank. Win the most points to go on to DESERT.
 */

enum { OLY_GREEK = 0, OLY_ROMAN = 1, OLY_PLAYER = 2 };

#define OLY_RESULT_ADDR 0x432454u /* result[k] is at 0x432454 + 4k (entities keep that address in +0x58) */

typedef struct Olympics {
    bool started;      /* 0x43bd30: the referee has started the event */
    i32 clock;         /* 0x43246c: race clock, counts while started (RUNNING, SAUT) */
    i32 result[3];     /* 0x432454 / 58 / 5c, 0 = none yet */
    i32 best[3];       /* 0x432460 / 64 / 68 */
    i32 points[3];     /* 0x4324bc / cc / dc */
    int attempts;      /* 0x432478: attempts made at the current event */
    int stage;         /* 0x432470: what the stadium (GAMES) shows next */
    bool rankByMax;    /* 0x432480: the javelin ranks the larger result first */
    bool buttonDown;   /* 0x43247c */
    bool turn;         /* 0x432474: two players take turns */
    bool timerFrozen;  /* 0x42cfdc: the level timer stands still */
    u8 hammer[2][128]; /* 0x432a78 / 0x432af8: run key newly pressed, per timer tick */
    u32 hammerIndex;   /* 0x432a74 */
    u16 hammerPrev[2]; /* 0x432a70 / 0x432a72 */
    /* BULL (FUN_00410448) */
    u32 bullFlags;     /* 0x432420: 1 the Roman is out, 2 the bull is out */
    i32 bullSide;      /* 0x432424: 0x40000000 = they come from the right */
    i32 bullDelay;     /* 0x432428 */
    bool bullStunned;  /* 0x43c038: the bull has run into a wall (cleared by the first type 61) */
    u32 bullSound;     /* 0x43c134 */
} Olympics;

/* FUN_00412e98, called by the timer interrupt (once per 60 Hz timer tick):
 * records whether the run key went down since the last call. */
void oly_hammer_sample(Olympics *o, u16 input);

struct Game;
void oly_rank(const i32 values[3], bool byMax, int order[3]);
void oly_stadium_draw(const struct Game *g, int stage, const EntityTables *t, struct DrawLists *draw);

/* FUN_0041277a: one tick of the player in BULL (0x14) and the events
 * (0x19-0x1b). Spawns the thrown javelin into `sim`. */
void oly_player_tick(struct Game *g, Player *p, const Level *lv, EntitySim *sim, const EntityTables *t);

#endif

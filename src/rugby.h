#ifndef AO_RUGBY_H
#define AO_RUGBY_H

#include "entsim.h"

/*
 * RUGBY (level 4): Obelix and Asterix are both on the pitch (the second
 * player struct is played by the computer unless two people play). The
 * ball carrier runs right towards the try line (x 0x9f2); Roman tacklers
 * (type 192) come from the right; a tackled carrier loses the ball to his
 * team mate behind him, Attack passes it back. A try is 3 points and gives a
 * conversion kick (2 more); losing the ball a third time costs a life. Win
 * with 4 / 9 / 14 points (difficulty) -> ROAD.
 */

typedef struct Rugby {
    i32 score;        /* 0x4332a0 (+0x50 = lost) */
    i32 phase;        /* 0x4332a4: 0 play, 2 after a try, 3 / 4 the conversion kick, 5 after a lost life */
    u32 power;        /* 0x4332a8 (16.16; the integer half 0x4332aa: a countdown, then the kick's power) */
    i32 powerStep;    /* 0x433280 */
    i32 humans;       /* 0x4332ae: people playing (1 or 2) */
    i32 humans2;      /* 0x4332b2 */
    bool swapCtl;     /* 0x43329c: the keys go to the other struct */
    bool swapKeys;    /* 0x434ee7 (likewise; toggled by passes) */
    int choice;       /* 0x434edf: the character the (first) player chose, 0 Obelix */
    i32 event;        /* 0x4322d4: -1 none, 0/1 "ball lost" message, 2 the try message */
    i32 lost;         /* 0x4322d8: balls lost so far */
    i32 tacklerTimer; /* 0x4322d0 */
    bool autoPass;    /* 0x432a6c: the kick-off: the carrier passes once he is 125 px ahead */
    i32 ballX;        /* 0x43b610: where the loose ball is */
    i32 msgX;         /* 0x43b60c */
    bool ballDown;    /* 0x43b614: a passed ball has hit the ground */
    int lastLoser;    /* 0x4332b8: 1 Obelix, 2 Asterix */
    bool crowdQuiet;  /* 0x42dd04: the crowd (the PAT animation) stops; off after a try or goal */
    i32 kickShown;    /* 0x431944: the power meter shown (-1 none) */
} Rugby;

struct Game;
struct World;

/* FUN_00414f50 (level start), after both structs are spawned */
void rugby_level_start(struct Game *g, Player *obe, Player *ast);

/* player_update in RUGBY: FUN_00414b70 (who is steered by the computer)
 * and the rugby state table 0x4329b0, then the usual tail. */
void rugby_player_tick(struct Game *g, Player *p, Player *obe, Player *ast, const Level *lv, EntitySim *s,
                       const EntityTables *t, int camX, int screenW);

/* FUN_0040fff0: the level routine (tacklers, the "ball lost" messages, a life
 * after the third). */
void rugby_routine(struct Game *g, Player *obe, Player *ast, EntitySim *s, const EntityTables *t, int camX);

/* camera_target (0x40b9b0): on the carrier, or the loose ball */
void rugby_camera_focus(const struct Game *g, const Player *obe, const Player *ast, int camMode, int *fx, int *fy);

/* level_main_loop, the level-end countdown ran out (0x40e72d): won -> ROAD,
 * else after a try / a lost life the match goes on from a new position.
 * Returns true when the level really ends. */
bool rugby_countdown_end(struct Game *g, Player *obe, Player *ast, EntitySim *s);

#endif

#ifndef GAME_H
#define GAME_H

#include "entity.h"
#include "player.h"
#include "olympics.h"
#include "rugby.h"

/* Level flow: which level is loaded, where the player enters it, and what
 * ends it (FUN_0040e220 / level_main_loop and the per-level exit routines). */

#define GAME_MEMO_MAX 64

typedef struct Game {
    int level;        /* 0x42c4a0: EXE level index being played */
    int prevLevel;    /* 0x42c4a4: the level played before this one (-1 at start) */
    int nextLevel;    /* 0x42c4ac: level to load when this one ends */
    int returnLevel;  /* 0x42c4a8 */
    bool trapdoorsGone; /* 0x431d34: back up a SOUTER shaft, GARDEN's trapdoors (type 32) stay open (for the game) */
    int respawnX, respawnY; /* 0x42c4bc / 0x42c4c0, -1 = the level's own start */
    int endCountdown; /* 0x431980: render frames until the level ends */
    int endKind;      /* 0x443740: how it ended: 0 completed, 2 sub-level change or life lost, 8 time up, 9 game over */
    i32 timer;        /* 0x431954, as of this tick (kept by the World) */
    int collectTotal; /* 0x42c8e0 + 0x42c8ec: coins and items in the level (a bonus stage ends when all are taken) */
    int objective;    /* 0x432c2c: vault blocks broken etc. */
    u16 vaultBroken;  /* 0x432d28: persists between trips through BANK's shafts */
    bool gameOver;
    i32 fishCounter;  /* 0x4350a8: LAKE fish spawn attempts (kept for the whole session) */
    i32 pushOff;      /* 0x43c058: how far a pushing player stands from the barrel (0 until the first push) */
    u16 rngA, rngB;   /* 0x42a1d0 / 0x42a1d2: the random generator (FUN_00408b30) */
    i32 rockIndex;    /* 0x4323cc: CROSSING: which of the four rock throws comes next */
    i32 rockOut[2];   /* a rock is in the air: [0] 0x432384 (PALACE, type 15; only the rock
                       * itself clears it, so it sticks if the rock is despawned or the level
                       * restarts), [1] 0x4323c8 (CROSSING, type 107; reset at CROSSING's start) */
    int romanCount;   /* 0x43512c: Romans (types 0-7) alive at the last entity update; the
                       * first spawn of a level still uses the last level's count */
    bool playerFound; /* 0x435970 != 0: some entity's nearest-player search has found a player
                       * (the pointer is never cleared; several handlers use it unchecked) */
    Olympics oly;     /* GAMES, the events, BULL */
    Rugby rugby;
    int character;    /* 0x434edf: 0 Obelix, 1 Asterix */
    int language;     /* 0x434ed3: 0 French, 1 English (what the recordings use), 2 German, 3 Spanish */
    u8 listedFlag[3][32]; /* bit 15 of the entries of the type-197 lists (0x434f14): on screen */
    int bonusLevel[29];
    /* BANK (0x434fa4): fixed positions whose Roman/coin/health was taken */
    int numMemo;
    i16 memo[GAME_MEMO_MAX][2];
    u8 memoTaken[GAME_MEMO_MAX];
} Game;

/* Start a new game at `level` (bonus table and BANK list from the EXE). */
void game_init(Game *g, int level, const EntityTables *t);

/* Make the next level current (FUN_0040e220 loop). Returns the spawn point
 * to use (respawn point, else the level's own start). */
void game_begin_level(Game *g, int defaultX, int defaultY, int *x, int *y);

/* After player_spawn: level-start resets (FUN_0040fba5 / FUN_004139f0). */
void game_level_started(Game *g, const Player *p);

/* FUN_0040edbc: per-level exit routine, at the end of each player_update. */
void game_check_exit(Game *g, Player *p, int levelWidthPx);

/* FUN_00411d0a (one player): outOfPlay == 3 -> lose a life, restart. */
void game_player_lost(Game *g, Player *p);

/* level_main_loop: the level timer ran out. The player loses a life and the
 * level restarts (SOUTER / COFFR: back in the parent level). Returns the new
 * timer value (0 unless the level changes). */
i32 game_timeout(Game *g, Player *p);

/* The level has ended (game_frame_end returned true): what the screens
 * between the levels do to the player (FUN_0041f710 -> FUN_0041fc83: 50
 * points per time unit left, coins into the bank, a life per 50). */
void game_level_ended(Game *g, Player *p);
bool game_shows_tally(const Game *g);
bool game_finished(const Game *g);

/* FUN_0040ec9b + the countdown in level_main_loop. Both run on every pass
 * of the main loop, also the passes that only wait for the timer (no tick,
 * no render): `spins` passes this frame. Returns true when the level has
 * ended (load g->nextLevel). */
bool game_frame_end(Game *g, const Player *p, int spins);

/* FUN_004105f7: GAMES, the stadium between the Olympic events (titles,
 * results, standings), at the start of every tick. `anyInput`: both
 * players' buttons (0x431c58). */
void game_stadium_tick(Game *g, Player *p, u16 anyInput);

/* FUN_00408b30: step the generator; returns a number in [0, range]
 * ((state * (range + 1)) >> 16, 16 bits). range 0xffff returns the state. */
u32 game_random(Game *g, u32 range);

/* FUN_00417b67 / FUN_00417bab (BANK only) */
void game_memo_take(Game *g, int x, int y);
bool game_memo_taken(const Game *g, int x, int y);

#endif

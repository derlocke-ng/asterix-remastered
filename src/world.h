#ifndef AO_WORLD_H
#define AO_WORLD_H

#include "entsim.h"
#include "game.h"
#include "drawlist.h"

/*
 * One running game: the loaded level, the player, the entities, the camera
 * and the level flow, advanced in the order of the EXE's level_main_loop.
 * The front-end and the campaign tests use the same simulation.
 */
#define WORLD_SPINS 14

typedef struct World {
    const Assets *assets;
    const BasePalette *basePal;
    /* The VGA palette as the game holds it (0x448450): a level's PAL sets
     * only some of the tile colours; the others keep what the screen before
     * left (the menu's INTRO2.LBM, then the levels'). Unseen, but the fog
     * tables (FUN_0040dd52) pick from them. */
    BasePalette dac;
    EntityTables *ent;
    Level lv;
    LevelEntities lvEnt;
    EntitySim sim;
    /* Keep the two original slots fixed. In RUGBY both are in play and
     * control follows the ball. Elsewhere only the selected one is active. */
    Player player;     /* Obelix, 0x432e90 */
    Player ast;        /* Asterix, 0x432ddc */
    /* the keys each struct gets this tick (-1: from the input as usual): a
     * trace replay sets them from the recording [0] Asterix, [1] Obelix */
    int inputOverride[2];
    /* What the real game's trace logger would have seen this tick: the player
     * after each of its updates (none while the level card shows, two on the
     * last tick of TOWER's walk-in) and whether the entities were updated. */
    Player logged[2];
    int numLogged;
    bool entTicked;
    Game game;
    int camX, camY;    /* 0x431934 / 0x431938 */
    int camTX, camTY;  /* camera target, 0x43192c / 0x431930 */
    int camBobY;       /* 0x431940: added to the camera's y for the backdrops (CROSSING's swell) */
    int fbW, fbH;
    int difficulty;    /* 0x434ed7 */
    i32 timer;         /* 0x431954: logic ticks left for the level, 0 = off */
    /* Level card (FUN_0040fbe5 / FUN_0040fd25): "LEVEL n - NAME" holds for
     * 120 ticks, then slides off to the left; nothing else moves meanwhile.
     * TOWER instead walks the player in for 60 ticks. */
    /* Render-frame counter (0x431978). The DOS game renders once per 60.26 Hz
     * timer tick and runs 1 or 2 logic ticks per frame, so the frame of a
     * tick follows from the tick count; a trace replay supplies it instead. */
    u32 frame;         /* frame counter during the current tick */
    u32 frame0;        /* ... during the level's first tick */
    u32 levelTick;     /* logic ticks since the level started */
    bool extFrame;     /* `frame` is set by the caller before each tick */
    bool coop;
    u16 partnerInput;
    int framePhase, frameOffset;
    int ghostPrevX;    /* see EntitySim.ghostPrevX */
    int introState;    /* 0x432210: 0 none, 1 holding, 2 sliding off */
    int introTimer;    /* 0x43221c */
    int introX;        /* 0x432214: world x of the card ("LEVEL n") */
    int introY;        /* 0x432218 */
    int introNameX;    /* 0x43222c: the level's name (it slides off to the right) */
    int introPuffX;    /* 0x432238: where the card started (the dust it leaves) */
    int introPuff, introPuffTimer; /* 0x43223c / 0x432240 */
    int announced;     /* 0x432234: the level whose card was shown last */
    int startLevel;    /* the level a new game starts with (0x42c4b0; after a game over too) */
    /* Passes of level_main_loop per frame: it spins (stepping the generator,
     * counting down a level's end) while it waits for the timer. That
     * depends on the machine; the recordings (DOSBox-X) show about 14 while
     * a level's end counts down. A trace replay sets it per frame. */
    int spins;
    /* The keys the level routine's button check sees (0x431c58: read by the
     * timer interrupt too, so newer than the frame's input); -1 = the input */
    int routineKeys;
    /* What the next render shows (FUN_0040db17's lists): cleared at each
     * tick, then the logic's overlays; the players and the entities are
     * added once the frame's ticks are done (world_frame_draw). */
    DrawLists draw;
    bool drawPending;  /* ticks ran since the lists were last completed */
    bool freezeClock; /* optional practice setting */
    bool loaded;
} World;

bool world_dual(const World *w);
void world_join(World *w);
static inline Player *world_partner(World *w) {return w->game.character?&w->player:&w->ast;}
static inline Player *world_player(World *w) { return w->game.character ? &w->ast : &w->player; }

/* Load `levelName` and start a new game there. */
bool world_init(World *w, const Assets *a, const BasePalette *bp, EntityTables *ent, const char *levelName, int fbW,
                int fbH, int difficulty);
bool world_init_as(World *w, const Assets *a, const BasePalette *bp, EntityTables *ent, const char *levelName, int fbW,
                   int fbH, int difficulty, int character);
void world_free(World *w);

/* level_main_loop start: load game.nextLevel, place the player (respawn
 * point or the level start), camera on target, initial entities. */
bool world_start_level(World *w);
bool world_crossplay(World *w);

/* The level's name as the level card shows it (in the game's language) */
const char *world_level_title(const World *w, int level);

/* One logic tick: camera, player, entities + spawning, level timer. */
void world_tick(World *w, u16 input);
int world_timer_display(World *w);

/* Advance one logic tick on the built-in DOS clock, including the frame
 * callbacks below. A second tick is due in this frame while drawPending.
 * On level end, return true and report the time before tallying it. */
bool world_step(World *w, u16 input, int *timeBonus);

/* Once per rendered frame (60 Hz timer tick), before its ticks: what the
 * timer interrupt does with the keys (the Olympic run-key hammering). */
void world_frame_start(World *w, u16 input);

/* After the frame's ticks, before rendering: the players and the entities
 * join the sprite lists (FUN_00413cf1, FUN_004183e8, which also counts the
 * entities' blinking down). world_frame_end does it if nobody did. */
void world_frame_draw(World *w);
/* Once per rendered frame, after its ticks. True = the level has ended. */
bool world_frame_end(World *w);

#endif

#ifndef AO_ENTSIM_H
#define AO_ENTSIM_H

#include "entity.h"
#include "player.h"

/*
 * Runtime entities, ported from OBELIXW.EXE:
 *   spawn      FUN_004178c5 (level start), FUN_00417790 (per tick), FUN_00417be4
 *   update     entities_update FUN_00418125: handler, despawn (FUN_004182f5),
 *              player collision (FUN_004181a9), animation (FUN_00418517)
 *   draw list  FUN_004183e8 (+ Roman legs FUN_0041846e)
 * Field comments give the offset in the EXE's 0x94-byte entity struct.
 */

#define ENT_SLOTS 64

typedef struct {
    i32 type;            /* +0x00, -1 = free */
    i32 x, y;            /* +0x06, +0x0c (integer pixels) */
    u16 xf, yf;          /* +0x04, +0x0a fractions (positions are 16.16) */
    i32 vx, vy;          /* +0x10, +0x14 */
    bool mirror;         /* +0x18 (0x40000000) */
    int frame, bank;     /* +0x1c, +0x20 */
    int depth;           /* +0x24 draw list */
    int animId, animCtl, animIndex, animDelay; /* +0x28, +0x2c, +0x30, +0x34 */
    i32 v38;             /* +0x38 (Olympic athletes: the ground y) */
    i32 left, right;     /* +0x3c, +0x40 patrol bounds */
    i32 state;           /* +0x44 */
    i32 v4c, v50, v54, v58, v5c; /* handler-specific (+0x4c: Roman legs frame) */
    i32 hitW, hitH;      /* +0x6c, +0x70 */
    i32 hp, score, flags; /* +0x74, +0x78, +0x88 */
    i32 blink;           /* +0x7c */
    i32 senByte7;        /* +0x80 */
    i32 spawnX, spawnY;  /* +0x8c, +0x90 */
    int sen;             /* SEN record index (+0x60 pointer in the EXE) */
    int partner;         /* +0x84, slot index or -1 */
    u32 onHit;           /* +0x68 (handlers replace it, e.g. bonus blocks) */
    u32 update, onCollide; /* +0x48, +0x64 (likewise replaceable) */
} Entity;

typedef struct {
    Entity e[ENT_SLOTS];
    bool *spawned;       /* SEN record flag bit 15 */
    int numSen;
    u32 frameCounter;    /* DAT_00431978 (render frames) */
    u32 tick;            /* logic ticks since level start */
    int framePhase, frameOffset; /* DOS: frame(tick) = (2*tick + phase)/3 + offset */
    bool externalFrame;  /* frameCounter supplied by the caller (trace replay) */
    /* frame/bank of each slot right before its animation step this tick (the
     * point the trace logger hooks); -1 = not updated this tick */
    int preAnimFrame[ENT_SLOTS], preAnimBank[ENT_SLOTS];
    int freedInUpdate[ENT_SLOTS]; /* this tick: 1 = freed during the update loop (before the edge spawns) */
    /* this tick: each slot as it was at the end of its own turn, before the
     * animation step (where the game's logger sees it; later turns may still
     * move it, e.g. a rope platform pulls its partner) */
    Entity atTurn[ENT_SLOTS];
    bool turnLogged[ENT_SLOTS];
    bool handedOver[ENT_SLOTS]; /* this tick: the turn went on with another entity (not logged itself) */
    int difficulty;      /* DAT_00434ed7: 0 easy, 1 medium, 2 hard */
    int romanCount;      /* DAT_0043512c: live types 0-7, counted by entities_update */
    /* context for callbacks from the player (attack hit test) */
    const EntityTables *t;
    const LevelEntities *le;
    Level *lv;
    int camX, camY;
    struct Game *game;   /* level flow (BANK memory list); may be NULL */
    int camMode;         /* 0x42bf60: 1 = the camera scrolls right by itself (boat), 2 = it follows camFocus */
    int camFocusX, camFocusY; /* 0x43c180 / 0x43c184: the player's javelin */
    struct Player *ast;  /* Asterix's struct (0x432ddc) when it plays too (RUGBY), else NULL */
    struct Player *obe;  /* the (first) player's struct */
    struct DrawLists *draw; /* the sprite lists of this tick (overlays the logic draws); may be NULL */
    i32 palaceFlag[4];   /* 0x432388..0x432394: PALACE's four catapults still manned */
    /* Globals of the EXE that outlast a level: kept here when there is no
     * Game (tools), else in the Game (see game.h). */
    i32 rockOutLocal[2];
    i32 pushOff;         /* 0x43c058 when there is no Game */
    bool playerFound;    /* likewise (see Game.playerFound) */
    u32 timer60;         /* 0x42a8ae: the 60 Hz timer since the level started (set by the World) */
    bool noScrollLeft;   /* 0x42cbd8: the camera no longer scrolls left (set by the chariot, type 108) */
    i32 fishCounter;     /* 0x4350a8 when there is no Game */
    u8 listedFlag[3][32]; /* likewise (see Game.listedFlag) */
    /* The second player's struct when nobody plays it: player_spawn still
     * puts it at the level's start point, and handlers that pick "the nearer
     * player" do not all check that it is in the game. */
    int ghostX, ghostY;
    int ghostPrevX;      /* its +0x4c, left over from the title screen's demo */
    int screenW;
} EntitySim;

void entsim_init(EntitySim *s, const LevelEntities *le, int difficulty);
void entsim_free(EntitySim *s);
/* FUN_004178c5: spawn everything around the start camera */
void entsim_spawn_initial(EntitySim *s, const LevelEntities *le, const EntityTables *t, const Level *lv, int camX,
                          int camY);
/* One logic tick: FUN_00418125 then FUN_00417790. */
void entsim_tick(EntitySim *s, const LevelEntities *le, EntityTables *t, const Level *lv, Player *pl,
                 int camX, int camY);
/* Draw (pass 0 = behind front tiles, 1 = in front), FUN_004183e8. */
/* Connect the player's attack to this simulation (FUN_0041368d). */
void entsim_attach_player(EntitySim *s, Player *p, const EntityTables *t, const LevelEntities *le, Level *lv);

/* FUN_00418026: create an entity that has no SEN record (NULL when all
 * slots are taken). */
Entity *entsim_spawn(EntitySim *s, const EntityTables *t, int type, int x, int y);

/* Once per rendered frame (the draw-list builder FUN_004183e8 counts the
 * blink timers down). */
void entsim_frame(EntitySim *s);

void entsim_draw(Framebuffer *fb, const EntitySim *s, const LevelEntities *le, const EntityTables *t, int camX,
                 int camY, int pass);

#endif

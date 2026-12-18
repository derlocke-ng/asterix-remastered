#ifndef AO_PLAYER_H
#define AO_PLAYER_H

#include "level.h"
#include "sound.h"

/*
 * Player physics, ported from OBELIXW.EXE. All values 16.16 fixed point, one call per logic tick
 * (DOS: 90.4 Hz = 1.5 x the 60.26 Hz IRQ0 rate).
 *
 * The normal states use EXE numbering (handler table 0x432964).
 * Rugby, the Olympic events and the bullfight use separate state tables.
 */

enum {
    IN_LEFT = 1, IN_RIGHT = 2, IN_UP = 4, IN_DOWN = 8, IN_RUN = 0x10, IN_JUMP = 0x20, IN_ATTACK = 0x40,
};

enum {
    PS_STAND = 0, PS_WALK = 1, PS_RUN = 2, PS_CROUCH = 3, PS_STANDUP = 4, PS_JUMP = 5, PS_FALL = 6, PS_PUNCH = 8, PS_SKID = 14, PS_POTION = 17, PS_CLIMB = 7, PS_DEAD = 9,
    PS_JUMP_SPECIAL = 18,
    PS_SLIDE = 13,      /* sliding down snow (class-3 tiles): 2 px/tick to the right along the ground */
    PS_SLIDE_JUMP = 15, /* jumped off the slide */
    PS_SLIDE_FALL = 16, /* ... and coming down again */
};

/* Animation script player (FUN_00415590 / FUN_004155cd): entries are
 * {frame, bank, delay}; 0xFFFF restart, 0xFFFE hold, 0xFFFD n -> anim n. */
typedef struct {
    u16 *const *scripts; /* per anim id */
    int numScripts;
    int anim, index, delay;
    int frame, bank;
    int ctl;             /* +0x2c: 0, or -1/-2/-3 for the control word hit this tick */
} AnimPlayer;

void anim_set(AnimPlayer *a, int id);
void anim_tick(AnimPlayer *a);

typedef struct Player {
    i32 x, y;       /* 16.16; integer part = feet position in world pixels */
    i32 vx, vy;     /* 16.16 per tick */
    i32 prevX;      /* integer x before this tick (+0x4c) */
    i32 prevY;      /* integer y before this tick (+0x50) */
    int state, stateFrames;
    u16 input, prevInput;
    bool facingLeft;
    int width;      /* +0x64, 0x1c */
    int lastDelta;  /* +0x38 */
    int character;  /* +0: 0 Obelix, 1 Asterix */
    u32 skidCounter; /* +0xa8, never reset */
    i32 hurtTimer;  /* +0x6c: low 16 bits countdown, 0x10000 = invulnerable */
    i32 health;     /* +0x58 */
    i32 outOfPlay;  /* +0x7c: 0 playing, 1 left the level, 2 dying, 3 lost (handled by the game) */
    int level;      /* 0x42c4a0: EXE level index */
    bool ladderJump; /* 0x4329e8: the next check_jump starts state 18 */
    bool launched;   /* 0x432dd8: thrown by a catapult, until the next landing */
    bool absent;     /* +0 == -1: taken out of the game until the next level starts (lost in a bonus stage) */
    bool camOff;     /* its bit of 0x42bf5c cleared: the camera no longer follows (tossed by the bull) */
    /* RUGBY (both structs play): +0x9c ball (0 none, 1 carrying, 4 to receive a pass, 5 lost it,
     * 6 waiting for the scrum), +0xa0 sub-state of the scrum / pass, +0xa4 */
    i32 rugbyBall, rugbyMode, rugbyA4;
    i32 rugbyOut;    /* +0xac: lost his last life in RUGBY */
    i32 sortY;       /* +0x3c: the y he is drawn in order by (kept from the ground while jumping) */
    bool immortal;  /* debug menu IMMORTALITY (0x431e32) */
    u32 animTick;
    u32 frameCounter; /* 0x431978 this tick (set by the World; the slide animation runs off it) */
    AnimPlayer anim;
    int animLock;   /* +0x70: attack overlay (1 active, 2 button released) */
    i32 score;      /* +0x5c */
    i32 lives;      /* +0x54 */
    i32 superPunch; /* +0x74: potion timer */
    i32 coins, stars, items; /* +0x8c, +0x90 (10 stars open the bonus stage), +0x94 */
    i32 timeBonus;  /* +0x80: time left when leaving the level, in units of 0x150 ticks (50 points each) */
    i32 coinBank;   /* +0x84: coins counted after the levels; every 50 give a life */
    int platDelta;  /* +0x40: ground offer from platforms this tick (100 = none) */
    /* FUN_0041368d (attack hit test), provided by the entity system */
    bool (*attack)(void *ctx, struct Player *p, bool charged); /* true = hit something */
    void *attackCtx;
    bool snes, palJump, palReleased, palSkid;
    int palAge, palBoost;
    uint64_t sounds; /* one-shot events emitted during this world tick */
} Player;

void player_init(Player *p, int x, int y, u16 *const *animScripts, int numAnims);
/* FUN_00411b33: (re)enter a level at (x, y). Score, lives and health carry
 * over; the per-level counters reset unless prevLevel <-> level is one of the
 * sub-level pairs (CROSSING/CLIFF, GARDEN/SOUTER, LONDON/TOWER, BANK/COFFR). */
void player_spawn(Player *p, int x, int y, int level, int prevLevel);
/* One logic tick (player_update). The camera is the one the EXE has this tick. */
void player_tick(Player *p, const Level *lv, int camX, int camY, int screenW);

/* Ground probe (FUN_0041582d): signed distance from (x, y) to the surface,
 * negative = surface above the feet; 100 = no ground within reach. */
int ground_delta(const Level *lv, int x, int y);
/* FUN_00415800 also leaves the probed tile's class (bits 5-7) in 0x434054 */
int ground_delta_class(const Level *lv, int x, int y, int *cls);

/* FUN_00413ca0: enter a state (its frame counter restarts) */
void player_set_state(Player *p, int state);
/* FUN_0041320c: on the ground, a wall ahead puts x back to +0x4c (prevX)
 * and stops. */
void player_wall_stop(Player *p, const Level *lv);

/* FUN_00413be7: back to last tick's x (and half the speed) when off the screen */
void player_screen_clamp(Player *p, int camX, int screenW);

/* FUN_0041ec81 (potion pickup): 900 ticks of super punch */
void player_drink_potion(Player *p);

/* FUN_00415690 ground part: tile ground, or a platform's offer if closer */
int player_ground(const Player *p, const Level *lv);

/* FUN_00413414: damage without knockback (boat against a rock) */
void player_damage(Player *p, int damage, int difficulty);

/* FUN_0041333f: hit by something at attackerX for `damage` (10 = Roman). */
void player_hit(Player *p, int attackerX, int damage);
void player_hurt(Player *p, int attackerX, int damage, int difficulty);

#endif

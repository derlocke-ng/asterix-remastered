#ifndef AO_ENTITY_H
#define AO_ENTITY_H

#include "level.h"
#include "sprite.h"

/*
 * PC entity data path. Standalone cartridges use the rules in romrules.c.
 *
 *   SEN record type --> type table 0x437f38 (40 B/type): handler, anim id,
 *                       hit/collide handlers, hitbox w/h, hp, score, flags
 *   anim id         --> script table 0x439e28: {frame, bank, delay}...,
 *                       0xFFFF = loop to start, 0xFFFE = hold
 *   bank            --> bank list 0x435228: bank 50+i = file i; files flagged
 *                       there use the .SPD variant on levels flagged in
 *                       0x43592a+13
 *
 * Milestone: draw every entity at its SEN spawn with its first animation
 * frame. No behaviour yet.
 */

#define ENT_MAX_TYPES 200
#define ENT_MAX_ANIMS 256
#define ENT_FIRST_BANK 50
#define ENT_MAX_BANKS 128

typedef struct {
    u32 handler;
    u32 anim;
    u32 onCollide, onHit;
    u32 hitW, hitH;
    u32 f6, hp, score, f9;
} EntityType;

typedef struct EntityTables {
    bool loaded;
    bool cartridge;
    struct EntityTables *local; /* Original render tables during mixed-edition play. */
    EntityType types[ENT_MAX_TYPES];
    int numTypes;
    u16 *animScripts[ENT_MAX_ANIMS]; /* malloc'd copies, terminated by 0xFFFF/0xFFFE */
    u32 animVA[ENT_MAX_ANIMS];       /* EXE address of each script (for data pokes) */
    int animLen[ENT_MAX_ANIMS];      /* words */
    u16 levelItemAnim[64];           /* 0x43b63c: per-level value poked by ent_update_64 */
    int bonusLevel[29];              /* 0x431d38: bonus stage after each level (-1 none) */
    i16 bankMemo[64][2];             /* 0x434fa4: BANK positions remembered when taken */
    int numBankMemo;
    int numAnims;
    char bankFile[ENT_MAX_BANKS][16];
    bool bankHasSpd[ENT_MAX_BANKS];
    int numBanks;
    u8 levelSpd[64];    /* per EXE level index: use .SPD variants */
    i32 levelDepth[64]; /* per EXE level index: sprite depth split (0x42c6ec) */
    i32 levelSpawn[64][2]; /* per EXE level index: player 1 start (0x42c55c) */
    i32 romanBodyDx[10], romanBodyDy[10]; /* ROMANS1 body offsets, frames 10..19 */
    char playerBank[2][16]; /* standing sprite: [0] Asterix, [1] Obelix */
    /* Player animation (char 0 = Obelix banks 0.., char 1 = Asterix banks 150..) */
    u16 *playerAnim[2][64];
    int numPlayerAnims[2];
    char playerFiles[64][16]; /* list at 0x432f4c, first letter replaced by O/A */
    int numPlayerFiles;
    u8 pathScript34[1024]; /* 0x43b6c8: path for types 34/62 (FUN_0041884e) */
    u8 beePath[260];     /* duration, 86 half-pixel steps, terminator */
    i32 boatTileFrame[32];   /* 0x43ba28: boat frame by water tile shape (-1: by vy) */
    i32 boatVyFrame[7][2];   /* 0x43b9f0: {vy threshold, frame} */
    i32 boatStops[2][8][2];  /* 0x43b970 CROSSING, 0x43b9b0 LAKE: landing spots (x/8, y/8) */
    u16 timerTable[16];      /* 0x42c53c: level time by TET byte 0x1d, in units of 0x150 ticks */
    /* The EXE's initialised data section (DGROUP), for tables that handlers
     * read by address; see exe_i32() and friends. */
    u8 *exeData;
    u32 exeDataVA;
    size_t exeDataSize;
} EntityTables;

/* Read the EXE's data by virtual address (0 when out of range). */
i32 exe_i32(const EntityTables *t, u32 va);
u16 exe_u16(const EntityTables *t, u32 va);
u8 exe_u8(const EntityTables *t, u32 va);

typedef struct {
    u16 type, x, y;
    u8 facing, difficulty;
    u16 left, right, yParam, subType, link;
} SenRecord;

typedef struct {
    SprBank banks[ENT_MAX_BANKS];
    SenRecord *sen;
    int numSen;
    int depth;
    int spawnX, spawnY;
    int totalCoins, totalStars, totalItems; /* 0x42c8e0, 0x42c8e4, 0x42c8ec: coins, stars and items in the level */
    SprBank player;
    bool drawSpawnPlayer;
} LevelEntities;

void crossplay_spawns(LevelEntities *le, int level, bool fromRom);
bool crossplay_level(Level *level, const Assets *assets, const char *name, const BasePalette *base);

bool entity_tables_load(EntityTables *t, const Assets *a);

/* Write a u16 into the (shared) animation data at an EXE address, as some
 * entity handlers do. Returns false if the address is not inside a script. */
bool anim_poke(EntityTables *t, u32 va, u16 value);

/* Camera target for a focus point (FUN_0040b69c): focus - (160, 132), clamped
 * to the level, with the game's per-level limits. */
void camera_target(const Level *lv, int fbW, int fbH, int focusX, int focusY, int *camX, int *camY);
void entity_tables_free(EntityTables *t);

bool level_entities_load(LevelEntities *le, const EntityTables *t, const Assets *a, const Level *lv);
void level_entities_free(LevelEntities *le);

/* Draw spawn-state entities. pass 0 = behind front tiles (y <= depth),
 * 1 = in front. difficulty 0..2 filters SEN records like the game. */
void entities_draw_static(Framebuffer *fb, const LevelEntities *le, const EntityTables *t, int camX, int camY,
                          int pass, int difficulty);

#endif

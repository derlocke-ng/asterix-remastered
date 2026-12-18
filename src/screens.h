#ifndef AO_SCREENS_H
#define AO_SCREENS_H

#include "world.h"
#include "lbm.h"

/* Non-level screens run on their own clock. They never tick the World or
 * award points: world_frame_end has already done the accounting. */
typedef enum {
    PLAY, TITLE, CHARACTER, PASSWORD_ENTRY, TALLY, PASSWORD_CARD, INTRO, SOUVENIR,
    CAESAR, TIME_UP, GAME_OVER, THE_END, CREDITS, ROM_LEGAL, ROM_PUBLISHER, ROM_LANGUAGE, ROM_STORY, ROM_CHASE,
    PC_LEGAL, PC_PUBLISHER, PC_LANGUAGE, PC_STORY, PC_CHASE
} Screen;
typedef enum { UI_UP, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK } UiKey;
typedef enum { UI_STAY, UI_START, UI_RESUME, UI_QUIT } UiResult;

typedef struct {
    const Assets *assets;
    const EntityTables *tables;
    const BasePalette *base;
    SprBank banks[17];
    LbmImage bg;
    u8 palette[768];
    Framebuffer page;
    Screen screen;
    u32 age; /* 60 Hz */
    int selection, difficulty, character, slot, startLevel, chapter, pageNo;
    u8 faces[4];
    bool invalid;
    struct RomIntro *opening;
    struct PcChase *chase;
    int openingDuration;
    bool flagConfirmed, animateTitle;
    int language, collected;
    int score, coins, stars, time, percent;
    bool bonus, finalTimeout;
} Screens;

void screens_init(Screens *s, const World *w);
void screens_free(Screens *s);
void screens_startup(Screens *s);
void screens_title(Screens *s);
void screens_play(Screens *s);
/* Called after world_frame_end. 'time' is the player's timeBonus before
 * the tally was applied. False means start the next level immediately. */
bool screens_after_level(Screens *s, const World *w, int time);
UiResult screens_key(Screens *s, UiKey key);
UiResult screens_tick(Screens *s);
void screens_render(Screens *s, Framebuffer *fb);

#endif

#ifndef AO_HUD_H
#define AO_HUD_H

#include "sprite.h"
#include "world.h"

/*
 * What is drawn over the level: the status (FUN_0040d387: faces, health
 * bars, scores, lives, the level timer; the Olympic events' SPEED) and
 * RUGBY's kick power meter (FUN_0040e18f), drawn straight into the screen
 * (FUN_00409db0). It also holds the sprites the game loads into fixed slots
 * (0x2d, 0x2e) for the sprite lists.
 */
typedef struct {
    SprBank font; /* GAMEFONT.SPR, sprite slot 0x2d */
    SprBank act;  /* ACT.SPR, slot 0x2e */
} Hud;

bool hud_load(Hud *h, const Assets *a);
void hud_free(Hud *h);

/* On top of everything. */
void hud_draw(Framebuffer *fb, const Hud *h, World *w);

#endif

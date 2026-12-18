#ifndef AO_PLAYER_INT_H
#define AO_PLAYER_INT_H

/* player.c internals shared with the mini-game player code (rugby.c). */

#include "player.h"

#define IPART(v) ((v) >> 16)

void pi_set_state(Player *p, int s);                 /* FUN_00413ca0 */
bool pi_friction(Player *p);                          /* FUN_00413bc2 (carry) */
void pi_air_accel(Player *p);                         /* FUN_00413b0b */
void pi_screen_clamp(Player *p, int camX, int screenW); /* FUN_00413be7 */
void pi_wall_stop(Player *p, const Level *lv);        /* FUN_0041320c */
void pi_check_jump(Player *p);                        /* FUN_004134a2 */
/* the end of player_update: attack overlay, super punch, previous input,
 * animation step, invulnerability countdown */
void pi_tail(Player *p);

#endif

#ifndef AO_PCINTRO_H
#define AO_PCINTRO_H

#include "screens.h"

enum { PC_CHASE_TICKS = 2592 }; /* INTRO2.HMP runs for 43.2 seconds. */

void pc_chase_init(Screens *s);
void pc_chase_free(Screens *s);
void pc_chase_draw(Screens *s);

#endif

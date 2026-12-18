#ifndef AO_PCINTRO_H
#define AO_PCINTRO_H

#include "screens.h"

/* 60 Hz screen ticks from INTRO2 to the forest fade and the title. */
enum { PC_FOREST_START = 90, PC_CHASE_TICKS = 2841 };

void pc_chase_init(Screens *s);
void pc_chase_free(Screens *s);
void pc_chase_draw(Screens *s);

#endif

#ifndef AO_ROMINTRO_H
#define AO_ROMINTRO_H
#include "screens.h"

void rom_intro_init(Screens *s);
void rom_intro_free(Screens *s);
int rom_story_ticks(const Screens *s);
bool rom_intro_draw(Screens *s);

#endif

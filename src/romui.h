#ifndef AO_ROM_UI_H
#define AO_ROM_UI_H
#include "screens.h"
void rom_menu_init(Screens *s);
void rom_menu_draw(Screens *s);
void rom_hud(Framebuffer *fb, World *w);
#endif

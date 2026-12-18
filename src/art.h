#ifndef AO_ART_H
#define AO_ART_H

#include <SDL3/SDL.h>
#include "common.h"

typedef enum { SMALL, BODY, HEADING, BOLD } Font;
bool art_init(SDL_Renderer *renderer);
void art_free(void);
void window_icon(SDL_Window *window);
void rect(int x, int y, int w, int h, u32 color);
void panel(int x, int y, int w, int h, int r, u32 color);
int text_width(Font font, const char *label);
void label(Font font, int x, int middle, u32 color, const char *str);
void centered(Font font, int x, int middle, u32 color, const char *str);
void landscape(void);
void media_icon(int x, int y);

#endif

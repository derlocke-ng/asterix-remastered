#ifndef AO_TOUCH_H
#define AO_TOUCH_H
#include <SDL3/SDL.h>
#include "common.h"

typedef struct {
    SDL_TouchID device;
    SDL_FingerID id;
    u16 mask;
    bool held;
} Contact;
typedef struct {
    Contact fingers[10];
    bool shown;
    u16 tapped;
} Touch;
enum { TOUCH_REWIND = 128, TOUCH_PAUSE = 256 };
void touch_clear(Touch *t);
u16 touch_held(const Touch *t);
u16 touch_buttons(Touch *t);
SDL_Keycode touch_event(Touch *t, const SDL_Event *event, float aspect, bool play);
void touch_draw(Touch *t, SDL_Renderer *r, bool play);
#endif

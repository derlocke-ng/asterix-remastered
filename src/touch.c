#include "touch.h"
#include "player.h"

/* Finger and drawing positions use the whole phone screen, including
 * letterbox space. A fixed height keeps targets round on wide phones. */
enum { HEIGHT = 270, DPAD_X = 66, DPAD_Y = 200 };
typedef struct {
    int x, y, r;
    u16 mask;
    const char *label, *menu;
} Control;
static const Control controls[] = {{48, 214, 31, IN_JUMP, "JUMP", "OK"},
                                   {46, 144, 28, IN_ATTACK, "HIT", "BACK"},
                                   {118, 218, 28, IN_RUN, "RUN", NULL},
                                   {41, 51, 21, TOUCH_PAUSE, "II", NULL},
                                   {98, 51, 21, TOUCH_REWIND, "<<", NULL}};
void touch_clear(Touch *t) {
    SDL_memset(t->fingers, 0, sizeof t->fingers);
    t->tapped = 0;
}
u16 touch_held(const Touch *t) {
    u16 m = 0;
    for (size_t i = 0; i < SDL_arraysize(t->fingers); i++)
        if (t->fingers[i].held) m |= t->fingers[i].mask;
    return m;
}
u16 touch_buttons(Touch *t) {
    u16 mask = touch_held(t) | t->tapped;
    t->tapped = 0;
    return mask;
}
static u16 target(float x, float y, float width, bool play) {
    float dx = x - DPAD_X, dy = y - DPAD_Y;
    if (dx * dx + dy * dy <= 65 * 65) {
        float ax = SDL_fabsf(dx), ay = SDL_fabsf(dy);
        u16 arrows = 0;
        if (ax > 9 && ax > ay * 0.43f) arrows |= dx < 0 ? IN_LEFT : IN_RIGHT;
        if (ay > 9 && ay > ax * 0.43f) arrows |= dy < 0 ? IN_UP : IN_DOWN;
        return arrows;
    }
    for (size_t i = 0; i < SDL_arraysize(controls); i++) {
        const Control *c = &controls[i];
        if (!play && !c->menu) continue;
        dx = x - (width - c->x);
        dy = y - c->y;
        if (dx * dx + dy * dy <= (c->r + 4) * (c->r + 4)) return c->mask;
    }
    return 0;
}
SDL_Keycode touch_event(Touch *t, const SDL_Event *e, float aspect, bool play) {
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
        touch_clear(t);
        return 0;
    }
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_KEY_DOWN) {
        if (!touch_held(t)) t->shown = false;
        return 0;
    }
    if (e->type < SDL_EVENT_FINGER_DOWN || e->type > SDL_EVENT_FINGER_CANCELED) return 0;
    const SDL_TouchFingerEvent *p = &e->tfinger;
    if (p->touchID == SDL_MOUSE_TOUCHID) return 0;
    t->shown = true;
    Contact *slot = NULL;
    for (size_t i = 0; i < SDL_arraysize(t->fingers); i++) {
        Contact *c = t->fingers + i;
        if (c->held && c->device == p->touchID && c->id == p->fingerID) {
            slot = c;
            break;
        }
        if (!c->held && !slot && e->type == SDL_EVENT_FINGER_DOWN) slot = c;
    }
    if (!slot) return 0;
    if (e->type == SDL_EVENT_FINGER_UP || e->type == SDL_EVENT_FINGER_CANCELED) {
        if (e->type == SDL_EVENT_FINGER_CANCELED) t->tapped &= ~slot->mask;
        slot->held = false;
        return 0;
    }
    u16 m = target(p->x * HEIGHT * aspect, p->y * HEIGHT, HEIGHT * aspect, play);
    *slot = (Contact){p->touchID, p->fingerID, m, true};
    if (e->type != SDL_EVENT_FINGER_DOWN) return 0;
    if (play) {
        t->tapped |= m & (IN_JUMP | IN_ATTACK | IN_RUN);
        return (m & TOUCH_PAUSE) ? SDLK_ESCAPE : 0;
    }
    if (m & IN_UP) return SDLK_UP;
    if (m & IN_DOWN) return SDLK_DOWN;
    if (m & IN_LEFT) return SDLK_LEFT;
    if (m & IN_RIGHT) return SDLK_RIGHT;
    if (m & IN_JUMP) return SDLK_RETURN;
    if (m & IN_ATTACK) return SDLK_ESCAPE;
    return 0;
}
static void disc(SDL_Renderer *r, float x, float y, int radius, bool active, const char *label) {
    if (active)
        SDL_SetRenderDrawColor(r, 255, 194, 71, 203);
    else
        SDL_SetRenderDrawColor(r, 9, 21, 45, 121);
    for (int row = -radius; row <= radius; row++) {
        float dx = SDL_sqrtf((float)(radius * radius - row * row));
        SDL_RenderLine(r, x - dx, y + row, x + dx, y + row);
    }
    if (active)
        SDL_SetRenderDrawColor(r, 12, 24, 49, 255);
    else
        SDL_SetRenderDrawColor(r, 255, 248, 213, 218);
    SDL_RenderDebugText(r, x - 4.f * SDL_strlen(label), y - 4, label);
}
void touch_draw(Touch *t, SDL_Renderer *r, bool play) {
    if (!t->shown) return;
    SDL_RendererLogicalPresentation mode;
    SDL_BlendMode blend;
    int w, h, pw, ph;
    if (!SDL_GetRenderOutputSize(r, &pw, &ph) || ph <= 0) return;
    SDL_GetRenderLogicalPresentation(r, &w, &h, &mode);
    SDL_GetRenderDrawBlendMode(r, &blend);
    int width = SDL_roundf((float)pw * HEIGHT / ph);
    SDL_SetRenderLogicalPresentation(r, width, HEIGHT, SDL_LOGICAL_PRESENTATION_STRETCH);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    u16 m = touch_held(t);
    disc(r, DPAD_X - 35, DPAD_Y, 21, m & IN_LEFT, "<");
    disc(r, DPAD_X + 35, DPAD_Y, 21, m & IN_RIGHT, ">");
    disc(r, DPAD_X, DPAD_Y - 35, 21, m & IN_UP, "^");
    disc(r, DPAD_X, DPAD_Y + 35, 21, m & IN_DOWN, "v");
    for (size_t i = 0; i < SDL_arraysize(controls); i++) {
        const Control *c = &controls[i];
        if (play || c->menu) disc(r, width - c->x, c->y, c->r, m & c->mask, play ? c->label : c->menu);
    }
    SDL_SetRenderDrawBlendMode(r, blend);
    SDL_SetRenderLogicalPresentation(r, w, h, mode);
}

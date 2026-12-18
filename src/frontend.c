#include "frontend.h"
#include "player.h"

static SDL_Gamepad *pad, *pad2;

void pad_close(void) {
    if (pad) SDL_CloseGamepad(pad);
    if (pad2) SDL_CloseGamepad(pad2);
    pad = pad2 = NULL;
}
bool pad_connected(void) {
    return pad != NULL;
}
bool pad_nintendo(void) {
    if (!pad) return false;
    SDL_GamepadType t = SDL_GetGamepadType(pad);
    return t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO || t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR ||
           t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT ||
           t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT;
}
void pad_connect(void) {
    if (pad && !SDL_GamepadConnected(pad)) {
        SDL_CloseGamepad(pad);
        pad = NULL;
    }
    if (pad2 && !SDL_GamepadConnected(pad2)) {
        SDL_CloseGamepad(pad2);
        pad2 = NULL;
    }
    if (!pad) {
        pad = pad2;
        pad2 = NULL;
    }
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count && !pad2; i++) {
        if (pad && SDL_GetGamepadID(pad) == ids[i]) continue;
        if (!pad)
            pad = SDL_OpenGamepad(ids[i]);
        else
            pad2 = SDL_OpenGamepad(ids[i]);
    }
    SDL_free(ids);
}

/* Menus are edge-triggered. Gameplay samples held buttons each tick. */
SDL_Keycode frontend_key(const SDL_Event *e, bool inGame) {
    if (e->type == SDL_EVENT_GAMEPAD_ADDED || e->type == SDL_EVENT_GAMEPAD_REMOVED) pad_connect();
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) return e->key.key;
    if (e->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN || !pad || e->gbutton.which != SDL_GetGamepadID(pad))
        return 0;
    switch (e->gbutton.button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return SDLK_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return SDLK_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return SDLK_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return SDLK_RIGHT;
    case SDL_GAMEPAD_BUTTON_BACK: return SDLK_F3;
    case SDL_GAMEPAD_BUTTON_START: return inGame ? SDLK_F1 : SDLK_RETURN;
    case SDL_GAMEPAD_BUTTON_SOUTH: return SDLK_RETURN;
    case SDL_GAMEPAD_BUTTON_EAST: return SDLK_ESCAPE;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return SDLK_PAGEUP;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SDLK_PAGEDOWN;
    default: return 0;
    }
}

/* Action order follows IN_LEFT through IN_ATTACK, followed by rewind.
 * Explicit assignments take precedence over the default alternative keys. */
static const int defaultKeys[ACTIONS] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,     SDL_SCANCODE_UP,
                                         SDL_SCANCODE_DOWN, SDL_SCANCODE_LSHIFT,    SDL_SCANCODE_SPACE,
                                         SDL_SCANCODE_X,    SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_ESCAPE};
static const int defaultButtons[ACTIONS] = {
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,    SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_WEST,          SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_EAST,      SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_START};
static const SDL_Scancode aliases[ACTIONS][2] = {{SDL_SCANCODE_A},
                                                 {SDL_SCANCODE_D},
                                                 {SDL_SCANCODE_W},
                                                 {SDL_SCANCODE_S},
                                                 {SDL_SCANCODE_C, SDL_SCANCODE_RSHIFT},
                                                 {SDL_SCANCODE_Z, SDL_SCANCODE_V},
                                                 {SDL_SCANCODE_B, SDL_SCANCODE_LCTRL},
                                                 {0}};

void bindings_default(Preferences *p) {
    memcpy(p->keys, defaultKeys, sizeof defaultKeys);
    memcpy(p->buttons, defaultButtons, sizeof defaultButtons);
}

bool bind_input(Preferences *p, int row, bool gamepad, int code) {
    if (row < 0 || row >= ACTIONS) return false;
    if (gamepad) {
        if (code < 0 || code >= SDL_GAMEPAD_BUTTON_COUNT ||
            (code == SDL_GAMEPAD_BUTTON_START && row != PAUSE_KEY) || code == SDL_GAMEPAD_BUTTON_BACK ||
            code == SDL_GAMEPAD_BUTTON_GUIDE)
            return false;
    } else {
        if (code <= 0 || code >= SDL_SCANCODE_COUNT || !*SDL_GetScancodeName(code)) return false;
        switch (code) {
        case SDL_SCANCODE_ESCAPE:
            if (row == PAUSE_KEY) break;
            return false;
        case SDL_SCANCODE_F1:
        case SDL_SCANCODE_F2:
        case SDL_SCANCODE_F3:
        case SDL_SCANCODE_F4:
        case SDL_SCANCODE_F11:
        case SDL_SCANCODE_F12:
        case SDL_SCANCODE_PAGEUP:
        case SDL_SCANCODE_PAGEDOWN: return false;
        }
    }
    int *map = gamepad ? p->buttons : p->keys;
    for (int i = 0; i < ACTIONS; i++)
        if (map[i] == code && i != row) {
            /* Never transfer Esc or Start to a gameplay action. */
            if (row == PAUSE_KEY &&
                map[row] == (gamepad ? (int)SDL_GAMEPAD_BUTTON_START : (int)SDL_SCANCODE_ESCAPE))
                return false;
            map[i] = map[row];
        }
    map[row] = code;
    return true;
}

bool key_bound(const Preferences *p, SDL_Scancode code) {
    for (int i = 0; i < ACTIONS; i++)
        if (p->keys[i] == (int)code) return true;
    return false;
}

static bool pressed(const Preferences *p, int action) {
    return SDL_GetKeyboardState(NULL)[p->keys[action]] ||
           (pad && SDL_GetGamepadButton(pad, p->buttons[action]));
}

bool pause_event(const Preferences *p, const SDL_Event *e) {
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat)
        return e->key.key == SDLK_ESCAPE || (int)e->key.scancode == p->keys[PAUSE_KEY];
    return e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad && e->gbutton.which == SDL_GetGamepadID(pad) &&
           e->gbutton.button == p->buttons[PAUSE_KEY];
}

bool frontend_rewind(const Preferences *p) {
    return pressed(p, REWIND_KEY) || (touch_held(&p->touch) & TOUCH_REWIND);
}

/* A connected but idle pad must not override a keyboard player. A new
 * action takes priority when the other device is already holding a key. */
u16 combine_input(Preferences *p, u16 keys, u16 buttons) {
    if (keys && (!buttons || (keys & ~p->lastKeys))) p->padActive = false;
    if (buttons && (!keys || (buttons & ~p->lastButtons))) p->padActive = true;
    p->lastKeys = keys;
    p->lastButtons = buttons;
    int mode = p->value[BEHAVIOR];
    p->practice.snes = mode == BEHAVIOR_SNES || (mode == BEHAVIOR_AUTO && p->padActive);
    return keys | buttons;
}

static u16 read_pad(const Preferences *p, SDL_Gamepad *device) {
    if (!device) return 0;
    u16 mask = 0;
    for (int i = 0; i < REWIND_KEY; i++)
        if (SDL_GetGamepadButton(device, p->buttons[i])) mask |= 1u << i;
    int x = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTX);
    int y = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTY);
    if (x < -16000) mask |= IN_LEFT;
    if (x > 16000) mask |= IN_RIGHT;
    if (y < -16000) mask |= IN_UP;
    if (y > 16000) mask |= IN_DOWN;
    return mask;
}
u16 frontend_buttons(Preferences *p) {
    const bool *k = SDL_GetKeyboardState(NULL);
    u16 keys = 0, buttons = touch_held(&p->touch) & 127;
    bool coop = p->practice.coop;
    if (!coop || pad2) buttons |= read_pad(p, pad);
    SDL_Gamepad *other = pad2 ? pad2 : pad;
    u16 partner = coop ? read_pad(p, other) : 0;
    static const SDL_Scancode p2keys[] = {SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_K,
                                          SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P};
    for (int i = 0; i < REWIND_KEY; i++) {
        if (coop && k[p2keys[i]] && !key_bound(p, p2keys[i])) partner |= 1u << i;
        if (k[p->keys[i]]) keys |= 1u << i;
        if (p->keys[i] == defaultKeys[i])
            for (int j = 0; j < 2; j++) {
                SDL_Scancode alias = aliases[i][j];
                if (alias && k[alias] && !key_bound(p, alias)) keys |= 1u << i;
            }
    }
    if (p->waitRelease) {
        p->waitRelease = ((keys | buttons | partner) & (IN_RUN | IN_JUMP | IN_ATTACK)) != 0;
        keys &= ~(IN_RUN | IN_JUMP | IN_ATTACK);
        buttons &= ~(IN_RUN | IN_JUMP | IN_ATTACK);
        partner &= ~(IN_RUN | IN_JUMP | IN_ATTACK);
        p->touch.tapped = 0;
    }
    p->practice.partnerInput = partner;
    p->practice.partnerSnes =
        p->value[BEHAVIOR] == BEHAVIOR_SNES || (p->value[BEHAVIOR] == BEHAVIOR_AUTO && other != NULL);
    return combine_input(p, keys, buttons);
}

void window_resolution(SDL_Window *window, int choice) {
    static const int sizes[RESOLUTIONS][2] = {{0, 0},       {640, 400},   {960, 600},
                                              {1280, 720},  {1280, 800},  {1600, 900},
                                              {1920, 1080}, {2560, 1440}, {3840, 2160}};
    if (choice <= 0 || choice >= RESOLUTIONS) return;
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(window);
    SDL_SetWindowSize(window, sizes[choice][0], sizes[choice][1]);
}
void display_apply(const Preferences *prefs, SDL_Window *window, SDL_Renderer *renderer, SDL_Texture *texture,
                   int width, int height, bool resize) {
    SDL_SetRenderVSync(renderer, prefs->value[VSYNC]);
    bool fullscreen = prefs->value[MODE] != 0;
    if (((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0) != fullscreen)
        SDL_SetWindowFullscreen(window, fullscreen);
    if (resize && !fullscreen) window_resolution(window, prefs->value[RESOLUTION]);
    SDL_SetRenderLogicalPresentation(renderer, width, height,
                                     prefs->value[SCALING] ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                                           : SDL_LOGICAL_PRESENTATION_LETTERBOX);
    if (texture)
        SDL_SetTextureScaleMode(texture, prefs->value[FILTER] == FILTER_SMOOTH ? SDL_SCALEMODE_LINEAR
                                                                               : SDL_SCALEMODE_NEAREST);
}

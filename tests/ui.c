/* Exercise the real event loop with the SDL dummy video driver. */
#include <SDL3/SDL_main.h>
#include "frontend.h"
#include "player.h"

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) die("ui.c:%d: %s (%s)", __LINE__, #expr, SDL_GetError());                               \
    } while (0)

static void key(SDL_Keycode code) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.scancode = SDL_GetScancodeFromKey(code, NULL);
    CHECK(SDL_PushEvent(&e));
}

static void controller(void) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    CHECK(id);
    SDL_Joystick *js = SDL_OpenJoystick(id);
    CHECK(js);
    pad_connect();
    CHECK(pad_connected());
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.which = id;
    e.gbutton.button = SDL_GAMEPAD_BUTTON_START;
    CHECK(frontend_key(&e, true) == SDLK_F1);
    CHECK(frontend_key(&e, false) == SDLK_RETURN);
    CHECK(SDL_SetJoystickVirtualButton(js, SDL_GAMEPAD_BUTTON_SOUTH, true));
    CHECK(SDL_SetJoystickVirtualButton(js, SDL_GAMEPAD_BUTTON_EAST, true));
    CHECK(SDL_SetJoystickVirtualButton(js, SDL_GAMEPAD_BUTTON_WEST, true));
    CHECK(SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_LEFTX, 24000));
    SDL_UpdateJoysticks();
    Preferences p;
    prefs_load(&p, true);
    CHECK(frontend_buttons(&p) == (IN_RIGHT | IN_JUMP | IN_ATTACK | IN_RUN));
    CHECK(p.practice.snes);
    CHECK(pause_event(&p, &e));
    CHECK(bind_input(&p, PAUSE_KEY, true, SDL_GAMEPAD_BUTTON_NORTH));
    CHECK(!pause_event(&p, &e));
    e.gbutton.button = SDL_GAMEPAD_BUTTON_NORTH;
    CHECK(pause_event(&p, &e));
    bindings_default(&p);
    p.waitRelease = true;
    CHECK(frontend_buttons(&p) == IN_RIGHT && p.waitRelease);
    for (int button = SDL_GAMEPAD_BUTTON_SOUTH; button <= SDL_GAMEPAD_BUTTON_WEST; button++)
        CHECK(SDL_SetJoystickVirtualButton(js, button, false));
    SDL_UpdateJoysticks();
    CHECK(frontend_buttons(&p) == IN_RIGHT && !p.waitRelease);
    CHECK(SDL_SetJoystickVirtualButton(js, SDL_GAMEPAD_BUTTON_EAST, true));
    CHECK(SDL_SetJoystickVirtualButton(js, SDL_GAMEPAD_BUTTON_WEST, true));
    SDL_UpdateJoysticks();
    CHECK(combine_input(&p, IN_JUMP, 0) == IN_JUMP && !p.practice.snes);
    CHECK(combine_input(&p, IN_JUMP, IN_RIGHT) == (IN_JUMP | IN_RIGHT) && p.practice.snes);
    p.value[BEHAVIOR] = BEHAVIOR_DOS;
    CHECK(combine_input(&p, 0, IN_JUMP) == IN_JUMP && !p.practice.snes);
    p.value[BEHAVIOR] = BEHAVIOR_SNES;
    CHECK(combine_input(&p, IN_JUMP, 0) == IN_JUMP && p.practice.snes);
    CHECK(bind_input(&p, 5, true, SDL_GAMEPAD_BUTTON_NORTH));
    CHECK(frontend_buttons(&p) == (IN_RIGHT | IN_ATTACK | IN_RUN));
    p.practice.coop = true;
    CHECK(frontend_buttons(&p) == 0 && p.practice.partnerInput == (IN_RIGHT | IN_ATTACK | IN_RUN));
    SDL_JoystickID second = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick *js2 = SDL_OpenJoystick(second);
    CHECK(js2 && SDL_SetJoystickVirtualButton(js2, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true));
    SDL_UpdateJoysticks();
    pad_connect();
    CHECK(frontend_buttons(&p) == (IN_RIGHT | IN_ATTACK | IN_RUN));
    CHECK(p.practice.partnerInput == IN_LEFT);
    SDL_CloseJoystick(js2);
    CHECK(SDL_DetachVirtualJoystick(second));
    SDL_CloseJoystick(js);
    CHECK(SDL_DetachVirtualJoystick(id));
    pad_close();
}

static void touchscreen(void) {
    Touch t = {0};
    SDL_Event e = {0};
    e.type = SDL_EVENT_FINGER_DOWN;
    e.tfinger.touchID = 1;
    e.tfinger.fingerID = 3;
    e.tfinger.x = 101.f / 480;
    e.tfinger.y = 200.f / 270;
    CHECK(touch_event(&t, &e, 480.f / 270, false) == SDLK_RIGHT);
    CHECK(touch_buttons(&t) == IN_RIGHT);
    e.tfinger.fingerID = 4;
    e.tfinger.x = 432.f / 480;
    e.tfinger.y = 214.f / 270;
    CHECK(!touch_event(&t, &e, 480.f / 270, true));
    CHECK(touch_buttons(&t) == (IN_RIGHT | IN_JUMP));
    e.tfinger.fingerID = 5;
    e.tfinger.x = 362.f / 480;
    touch_event(&t, &e, 480.f / 270, true);
    CHECK(touch_buttons(&t) == (IN_RIGHT | IN_RUN | IN_JUMP));
    e.type = SDL_EVENT_FINGER_CANCELED;
    touch_event(&t, &e, 480.f / 270, true);
    CHECK(touch_buttons(&t) == (IN_RIGHT | IN_JUMP));
    e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    touch_event(&t, &e, 480.f / 270, true);
    CHECK(!touch_buttons(&t));
    e.type = SDL_EVENT_FINGER_DOWN;
    e.tfinger.x = 439.f / 480;
    e.tfinger.y = 51.f / 270;
    CHECK(touch_event(&t, &e, 480.f / 270, true) == SDLK_ESCAPE);
}
static void relay_addresses(void) {
    char invite[INVITE_CAP];
    CHECK(peer_invite(invite, AO_DEFAULT_RELAY));
    CHECK(peer_valid_address(invite, true) && !peer_valid_address(invite, false));
    CHECK(peer_valid_server("Game-1.example.org.") && peer_valid_server("localhost"));
    CHECK(peer_valid_address("127.0.0.1", false) && peer_invite(invite, "127.0.0.1"));
    CHECK(peer_valid_address(invite, true) && !peer_valid_address(AO_DEFAULT_RELAY, false));
    CHECK(!peer_valid_address("example.org#123", true));
    CHECK(!peer_valid_address("example.org#0123456789abcdef0123456789abcdef#", true));
    CHECK(!peer_valid_address("example.org#0123456789abcdef0123456789abcdeg", true));
    static const char *invalid[] = {"", ".", ".foo", "a..b", "-relay", "relay-.example.org",
                                    "https://example.org", "example.org:29297", "example.org/path",
                                    "bad host", "relay#secret", "400.0.1.1", "0.0.0.0", "224.1.2.3",
                                    "localhost..", "192.168.1", "host_name"};
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; i++) CHECK(!peer_valid_server(invalid[i]));
    char name[256];
    memset(name, 'a', sizeof name);
    name[63] = name[127] = name[191] = name[253] = '.';
    name[254] = 0;
    CHECK(peer_invite(invite, name) && strlen(invite) == INVITE_CAP - 1);
    CHECK(peer_valid_address(invite, true));
    name[253] = 'a';
    CHECK(!peer_valid_server(name));
    name[253] = 0;
    name[63] = 'a';
    CHECK(!peer_valid_server(name));
}

int main(int argc, char **argv) {
    relay_addresses();
    touchscreen();
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    CHECK(SDL_CreateWindowAndRenderer("UI test", 1000, 640, SDL_WINDOW_RESIZABLE, &window, &renderer));
    SDL_WindowID id = SDL_GetWindowID(window);
    Preferences p;
    prefs_load(&p, true);
    CHECK(SDL_SetWindowSize(window, 1030, 660));
    const char *names[] = {"Sharp", "Smooth", "Scale3x", "Sprites 3x"};
    for (int i = 1; i <= FILTER_COUNT; i++) {
        key(SDLK_F4);
        CHECK(!launcher(&p, 1, NULL, renderer, NULL));
        CHECK(p.value[FILTER] == i % FILTER_COUNT && p.showFilter);
        CHECK(!strcmp(filter_name(p.value[FILTER]), names[i % FILTER_COUNT]));
        p.showFilter = false;
    }
    int w, h;
    display_apply(&p, window, renderer, NULL, 320, 200, false);
    CHECK(SDL_GetWindowSize(window, &w, &h) && w == 1030 && h == 660);
    p.value[RESOLUTION] = 3;
    display_apply(&p, window, renderer, NULL, 320, 200, true);
    CHECK(SDL_GetWindowSize(window, &w, &h) && w == 1280 && h == 720);
    CHECK(bind_input(&p, PAUSE_KEY, false, SDL_SCANCODE_Q));
    SessionMenu session = {0};
    key(SDLK_F4);
    key(SDLK_Q);
    CHECK(launcher(&p, 2, NULL, renderer, &session));
    CHECK(p.value[FILTER] == FILTER_SMOOTH && SDL_GetWindowID(SDL_GetRenderWindow(renderer)) == id);
    key(SDLK_ESCAPE);
    CHECK(launcher(&p, 2, NULL, renderer, &session));
    controller();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("Window, input and filter checks passed");
    return 0;
}

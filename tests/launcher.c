/* Exercise the real event loop with the SDL dummy video driver. */
#include <SDL3/SDL_main.h>
#include "frontend.h"
#include "player.h"

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) die("launcher.c:%d: %s (%s)", __LINE__, #expr, SDL_GetError());                         \
    } while (0)

static void key(SDL_Keycode code) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.scancode = SDL_GetScancodeFromKey(code, NULL);
    CHECK(SDL_PushEvent(&e));
}

static void click(int x, int y) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    CHECK(SDL_PushEvent(&e));
}

static void drop(const char *path) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_DROP_FILE;
    e.drop.data = path;
    CHECK(SDL_PushEvent(&e));
}

int main(int argc, char **argv) {
    CHECK(argc == 2 && SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    Preferences p;
    prefs_load(&p, true);
    drop(argv[1]);
    key(SDLK_RETURN);
    CHECK(launcher(&p, 2, "launcher-ready.bmp", NULL, NULL));
    CHECK(!strcmp(argv[1], p.path));
    click(295, 598);
    CHECK(!launcher(&p, 2, NULL, NULL, NULL) && p.practice.coop);
    click(295, 598);
    CHECK(!launcher(&p, 2, "launcher-host.bmp", NULL, NULL) && !p.practice.coop && p.network == 1);
    SDL_SetClipboardText("127.0.0.1");
    click(892, 505);
    click(295, 598);
    click(827, 602);
    CHECK(launcher(&p, 2, "launcher-join.bmp", NULL, NULL) && p.network == 2 &&
          !strcmp(p.address, "127.0.0.1"));
    click(295, 598);
    click(892, 505); /* No server input is needed for the default room. */
    click(827, 602);
    CHECK(launcher(&p, 2, "launcher-default.bmp", NULL, NULL) && p.network == ONLINE_HOST);
    CHECK(!strcmp(p.relay, AO_DEFAULT_RELAY) && peer_valid_address(p.address, true));
    CHECK(!strncmp(p.address, AO_DEFAULT_RELAY "#", sizeof AO_DEFAULT_RELAY));
    SDL_SetClipboardText("LocalHost");
    click(390, 505);
    key(SDLK_BACKSPACE);
    key(SDLK_RETURN);
    click(892, 505); /* Paste hostname. */
    click(892, 505); /* Copy the resulting invite. */
    click(827, 602);
    CHECK(launcher(&p, 2, "launcher-online.bmp", NULL, NULL) && p.network == ONLINE_HOST);
    CHECK(peer_valid_address(p.address, true));
    CHECK(!strcmp(p.relay, "LocalHost") && !strncmp(p.address, "LocalHost#", 10));
    char invite[INVITE_CAP];
    SDL_strlcpy(invite, p.address, sizeof invite);
    click(295, 598);
    click(892, 505);
    click(827, 602);
    CHECK(launcher(&p, 2, NULL, NULL, NULL) && p.network == ONLINE_JOIN && !strcmp(p.address, invite));
    click(295, 598);
    CHECK(!launcher(&p, 2, NULL, NULL, NULL) && p.network == OFFLINE && !p.practice.coop && !*p.address);
    click(808, 385); /* Find game */
    key(SDLK_ESCAPE);
    CHECK(!launcher(&p, 2, NULL, NULL, NULL) && p.network == OFFLINE);
    click(808, 385);
    click(850, 600); /* Open lobby is an explicit action. */
    CHECK(launcher(&p, 2, "launcher-public.bmp", NULL, NULL) && p.network == PUBLIC_HOST);
    p.network = OFFLINE;
    click(221, 220);
    click(887, 287);
    key(SDLK_DOWN);
    key(SDLK_LEFT);
    CHECK(!launcher(&p, 2, "launcher-settings.bmp", NULL, NULL));
    CHECK(p.value[HERO] == 1 && p.value[DIFFICULTY] == 0);
    key(SDLK_TAB);
    key(SDLK_TAB);
    CHECK(!launcher(&p, 2, "launcher-controls.bmp", NULL, NULL));
    drop("missing-game.iso");
    CHECK(!launcher(&p, 2, "launcher-error.bmp", NULL, NULL));
    CHECK(!strcmp(argv[1], p.path));
    SDL_SetClipboardText(argv[1]);
    click(892, 505);
    click(827, 602);
    CHECK(launcher(&p, 2, NULL, NULL, NULL));
    key(SDLK_TAB);
    key(SDLK_TAB);
    click(410, 424);
    key(SDLK_E);
    CHECK(!launcher(&p, 2, NULL, NULL, NULL));
    CHECK(p.keys[5] == SDL_SCANCODE_E);
    CHECK(!bind_input(&p, 2, false, SDL_SCANCODE_F3));
    key(SDLK_F3);
    click(137, 492);
    click(854, 490);
    CHECK(!launcher(&p, 2, "launcher-debug.bmp", NULL, NULL));
    CHECK(p.practice.enabled[NO_DAMAGE] && p.practice.enabled[AUTO_RUN]);
    key(SDLK_F3);
    click(368, 275);
    click(539, 313);
    CHECK(launcher(&p, 2, NULL, NULL, NULL));
    CHECK(p.practice.jump == 26);
    p.practice.jump = -1;
    key(SDLK_F3);
    click(528, 275);
    click(784, 442);
    CHECK(launcher(&p, 2, NULL, NULL, NULL) && p.practice.jump == 48);
    p.practice.jump = -1;
    SDL_Window *w = NULL;
    SDL_Renderer *r = NULL;
    CHECK(SDL_CreateWindowAndRenderer("pause test", 960, 600, 0, &w, &r));
    key(SDLK_RIGHT);
    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_RIGHT);
    key(SDLK_F1);
    CHECK(launcher(&p, 2, NULL, r, &(SessionMenu){0}));
    CHECK(p.value[MODE] == 1 && p.value[BEHAVIOR] == BEHAVIOR_SNES);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
#ifdef __linux__
    /* CTest redirects the Linux preference directory into the build tree. */
    if (getenv("XDG_DATA_HOME") && strstr(getenv("XDG_DATA_HOME"), "test-config")) {
        SDL_strlcpy(p.address, invite, sizeof p.address);
        CHECK(prefs_save(&p));
        Preferences saved;
        prefs_load(&saved, false);
        CHECK(!strcmp(saved.path, p.path) && !strcmp(saved.pc, p.pc));
        CHECK(!strcmp(saved.relay, "LocalHost") && !*saved.address);
        char *dir = SDL_GetPrefPath("AsterixRemastered", "Launcher");
        char file[4096];
        SDL_snprintf(file, sizeof file, "%ssettings.txt", dir);
        SDL_free(dir);
        char *data = SDL_LoadFile(file, NULL);
        CHECK(data && !strstr(data, strchr(invite, '#') + 1));
        SDL_free(data);
        CHECK(!memcmp(p.value, saved.value, sizeof p.value));
        CHECK(!memcmp(p.keys, saved.keys, sizeof p.keys));
        CHECK(!memcmp(p.buttons, saved.buttons, sizeof p.buttons));
        CHECK(!saved.practice.enabled[AUTO_RUN]);
    }
#endif
    SDL_Quit();
    puts("Launcher checks passed");
    return 0;
}

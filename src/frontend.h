#ifndef AO_FRONTEND_H
#define AO_FRONTEND_H

#include <SDL3/SDL.h>
#include "common.h"
#include "practice.h"
#include "touch.h"
#include "peer.h"

enum { OFFLINE, LAN_HOST, LAN_JOIN, ONLINE_HOST, ONLINE_JOIN, NETWORK_MODES, PUBLIC_HOST, PUBLIC_JOIN };

/* Saved settings keep their original order. */
enum {
    MODE,
    RESOLUTION,
    SCALING,
    FILTER,
    HERO,
    DIFFICULTY,
    WIDE,
    VSYNC,
    MUSIC_VOLUME,
    EFFECT_VOLUME,
    BEHAVIOR,
    N_SETTINGS
};
enum { FILTER_SHARP, FILTER_SMOOTH, FILTER_SCALE3X, FILTER_SPRITES, FILTER_COUNT };
enum { BEHAVIOR_AUTO, BEHAVIOR_SNES, BEHAVIOR_DOS };
enum { ACTIONS = 9, REWIND_KEY = 7, PAUSE_KEY = 8, RESOLUTIONS = 9 };
typedef struct {
    World *world;
    bool canSave, openPause, loaded, leave;
} SessionMenu;
typedef struct {
    char path[4096], pc[4096];
    int value[N_SETTINGS];
    int keys[ACTIONS], buttons[ACTIONS];
    u16 lastKeys, lastButtons;
    bool padActive, waitRelease;
    int continueSlot;
    bool showFilter;
    int network;
    u8 lobbyId[LOBBY_ID];
    char relay[RELAY_HOST_CAP]; /* Host preference, never taken from a guest invite. */
    char address[INVITE_CAP]; /* Session only. Never persist an invite. */
    Touch touch;
    Practice practice; /* session only */
} Preferences;

bool prefs_path(char dest[4096], const char *path);
void prefs_load(Preferences *prefs, bool defaults);
bool prefs_save(const Preferences *prefs);
bool launcher(Preferences *prefs, int frames, const char *shot, SDL_Renderer *renderer, SessionMenu *session);
const char *filter_name(int index);
void cycle_filter(Preferences *prefs);
bool pause_event(const Preferences *prefs, const SDL_Event *event);
void window_resolution(SDL_Window *window, int choice);

void pad_connect(void);
void pad_close(void);
bool pad_connected(void);
bool pad_nintendo(void);
SDL_Keycode frontend_key(const SDL_Event *event, bool inGame);
void bindings_default(Preferences *p);
bool bind_input(Preferences *p, int row, bool pad, int code);
u16 frontend_buttons(Preferences *p);
u16 combine_input(Preferences *p, u16 keys, u16 buttons);
bool frontend_rewind(const Preferences *p);
bool key_bound(const Preferences *p, SDL_Scancode code);
void display_apply(const Preferences *prefs, SDL_Window *window, SDL_Renderer *renderer, SDL_Texture *texture,
                   int width, int height, bool resize);

#endif

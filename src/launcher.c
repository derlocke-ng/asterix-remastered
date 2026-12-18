#include "art.h"
#include "save.h"
#include "version.h"
#include "frontend.h"
#include "disc.h"
#include "entity.h"

enum { GAME, SETTINGS, CONTROLS, DEBUG_PAGE, PAGES };
enum { EMPTY, PC, SNES, INVALID };
enum {
    NONE,
    TAB_GAME,
    TAB_SETTINGS,
    TAB_CONTROLS,
    TAB_DEBUG,
    FIND_GAME,
    LOBBY_BACK,
    PREVIOUS_PAGE,
    NEXT_PAGE,
    REFRESH_GAMES,
    OPEN_LOBBY,
    JOIN_LOBBY,
    LOBBY_END = JOIN_LOBBY + LOBBY_ROWS,
    BROWSE,
    PATH_FIELD,
    PASTE,
    LAUNCH,
    EXIT_BUTTON,
    PLAYERS,
    CONTINUE_GAME,
    RESUME_RUN,
    SLOT,
    SAVE_RUN,
    LOAD_RUN,
    RETURN_GAME,
    QUIT_GAME,
    RESET_KEYS,
    BIND,
    GROUP = BIND + 2 * ACTIONS,
    STAGE = GROUP + 3,
    CHEAT = STAGE + 16,
    OPTION = CHEAT + CHEAT_COUNT
};
enum {
    INK = 0x10182c,
    NAVY = 0x0b1121,
    CARD = 0x182642,
    OUTLINE = 0x324462,
    HOVER = 0x263957,
    WHITE = 0xf3f6ff,
    MUTED = 0xa6b6d2,
    GOLD = 0xffc653,
    GREEN = 0x6ce1b2,
    RED = 0xff9185
};

typedef struct {
    const char *name;
    int count, initial;
    const char *choices[RESOLUTIONS];
} Option;

static const Option options[N_SETTINGS] = {
    [MODE] = {"Display", 2, 0, {"Windowed", "Fullscreen"}},
    [RESOLUTION] = {"Resolution",
                    RESOLUTIONS,
                    0,
                    {"Keep size", "640 x 400", "960 x 600", "1280 x 720", "1280 x 800", "1600 x 900",
                     "1920 x 1080", "2560 x 1440", "3840 x 2160"}},
    [SCALING] = {"Scaling", 2, 0, {"Fit window", "Integer"}},
    [FILTER] = {"Filter  /  F4", FILTER_COUNT, 0, {"Sharp", "Smooth", "Scale3x", "Sprites 3x"}},
    [HERO] = {"Character", 2, 0, {"Obelix", "Asterix"}},
    [DIFFICULTY] = {"Difficulty", 3, 1, {"Easy", "Medium", "Hard"}},
    [WIDE] = {"Playfield", 2, 0, {"Original", "16:9 (test)"}},
    [VSYNC] = {"Vertical sync", 2, 1, {"Off", "On"}},
    [MUSIC_VOLUME] = {"Music", 6, 4, {"Off", "20%", "40%", "60%", "80%", "100%"}},
    [EFFECT_VOLUME] = {"Sound effects", 6, 5, {"Off", "20%", "40%", "60%", "80%", "100%"}},
    [BEHAVIOR] = {"Behavior", 3, 0, {"Auto", "SNES", "DOS"}}};

const char *filter_name(int index) {
    return options[FILTER].choices[index];
}
void cycle_filter(Preferences *p) {
    p->value[FILTER] = (p->value[FILTER] + 1) % FILTER_COUNT;
    p->showFilter = true;
}

static char *config_path(void) {
    char *dir = SDL_GetPrefPath("AsterixRemastered", "Launcher");
    char *path = NULL;
    if (dir) SDL_asprintf(&path, "%ssettings.txt", dir);
    SDL_free(dir);
    return path;
}

bool prefs_path(char dest[4096], const char *path) {
    char *cwd = NULL;
    if (*path && path[0] != '/' && path[0] != '\\' && path[1] != ':') cwd = SDL_GetCurrentDirectory();
    int n = snprintf(dest, 4096, "%s%s", cwd ? cwd : "", path);
    SDL_free(cwd);
    return n >= 0 && n < 4096;
}

void prefs_load(Preferences *p, bool defaults) {
    memset(p, 0, sizeof *p);
    for (int i = 0; i < N_SETTINGS; i++)
        p->value[i] = options[i].initial;
    bindings_default(p);
    SDL_strlcpy(p->relay, AO_DEFAULT_RELAY, sizeof p->relay);
    p->practice.jump = -1;
    p->practice.enabled[NO_DAMAGE] = getenv("AO_IMMORTAL") && atoi(getenv("AO_IMMORTAL"));
    if (defaults) return;
    char *path = config_path();
    char *data = path ? SDL_LoadFile(path, NULL) : NULL;
    SDL_free(path);
    if (!data) return;
    char *line = strchr(data, '\n');
    if (line && (!strncmp(data, "v1 ", 3) || !strncmp(data, "v2 ", 3) || !strncmp(data, "v3 ", 3))) {
        *line++ = 0;
        char *pos = data + 3;
        for (int i = 0; i < (data[1] == '1' ? BEHAVIOR : N_SETTINGS); i++) {
            char *end;
            long value = strtol(pos, &end, 10);
            if (end == pos) break;
            if (value >= 0 && value < options[i].count) p->value[i] = (int)value;
            pos = end;
        }
        int actions = data[1] == '3' ? ACTIONS : 8;
        if (actions == 8) {
            static const int legacy[] = {0, 1, 2, 4, 5, 6};
            int old = p->value[RESOLUTION];
            p->value[RESOLUTION] = old < 6 ? legacy[old] : 0;
        }
        for (int i = 0; i < 2 * actions; i++) {
            char *end;
            long code = strtol(pos, &end, 10);
            if (end == pos) break;
            if (code >= 0 && code < SDL_SCANCODE_COUNT) bind_input(p, i % actions, i >= actions, (int)code);
            pos = end;
        }
        char *pc = strchr(line, '\n');
        if (pc) {
            *pc++ = 0;
            char *server = strchr(pc, '\n');
            if (server) {
                server++;
                server[strcspn(server, "\r\n")] = 0;
                if (peer_valid_server(server)) SDL_strlcpy(p->relay, server, sizeof p->relay);
            }
            pc[strcspn(pc, "\r\n")] = 0;
            SDL_strlcpy(p->pc, pc, sizeof p->pc);
        }
        line[strcspn(line, "\r\n")] = 0;
        SDL_strlcpy(p->path, line, sizeof p->path);
    }
    SDL_free(data);
}

bool prefs_save(const Preferences *p) {
    char *path = config_path();
    if (!path) return false;
    char data[sizeof p->path + sizeof p->pc + sizeof p->relay + 512] = "v3";
    size_t n = 2;
    for (int i = 0; i < N_SETTINGS; i++)
        n += snprintf(data + n, sizeof data - n, " %d", p->value[i]);
    for (int i = 0; i < 2 * ACTIONS; i++)
        n += snprintf(data + n, sizeof data - n, " %d", i < ACTIONS ? p->keys[i] : p->buttons[i - ACTIONS]);
    const char *server = peer_valid_server(p->relay) && strcmp(p->relay, AO_DEFAULT_RELAY) ? p->relay : "";
    n += snprintf(data + n, sizeof data - n, "\n%s\n%s\n%s\n", p->path, p->pc, server);
    bool ok = n < sizeof data && SDL_SaveFile(path, data, n);
    if (!ok) logw("Unable to save %s: %s", path, SDL_GetError());
    SDL_free(path);
    return ok;
}

typedef struct {
    SDL_Window *window;
    Preferences *prefs;
    int page, focus, hot, kind;
    bool paused, dragging, editing, selectAll, pending;
    int cursor, capture, group;
    bool conflict;
    SessionMenu *session;
    SaveInfo slots[SAVE_SLOTS];
    int slot, confirm;
    const char *notice;
    LobbyBrowser *browser;
    LobbyPage games;
    u32 media;
    SaveSource edition;
    char path[sizeof(((Preferences *)0)->path)];
    const char *error;
} Launcher;

static void close_browser(Launcher *l) {
    lobby_close(l->browser);
    l->browser = NULL;
    l->hot = NONE;
    l->focus = FIND_GAME;
}

static void stop_edit(Launcher *l) {
    if (l->editing) SDL_StopTextInput(l->window);
    l->editing = l->selectAll = false;
}

static void check_path(Launcher *l) {
    stop_edit(l);
    l->error = NULL;
    l->kind = EMPTY;
    l->slot = 0;
    if (!*l->path) return;
    Assets assets;
    BasePalette base;
    EntityTables tables = {0};
    if (assets_open_game(&assets, l->path, l->prefs->pc) &&
        (rom_only(&assets) || assets_exists(&assets, "VILLAGE.TET")) && base_palette_load(&base, &assets) &&
        entity_tables_load(&tables, &assets)) {
        l->kind = assets.rom ? SNES : PC;
        l->media = peer_media(&assets, &tables);
        l->edition = save_source(&assets);
        l->slot = save_latest(save_source(&assets));
        if (assets.rom) prefs_path(l->prefs->pc, assets.companion);
    } else {
        l->kind = INVALID;
        switch (assets.kind) {
        case CART_OBELIX: l->error = "Cannot read cartridge or selected PC files."; break;
        case CART_WRONG_GAME: l->error = "Different game. Choose Asterix & Obelix."; break;
        case CART_UNSUPPORTED: l->error = "Use the original European Asterix & Obelix ROM."; break;
        case CART_BAD_ZIP: l->error = "Use an intact ZIP with one game and no encryption."; break;
        default:
            l->error = file_exists(l->path) || dir_exists(l->path)
                           ? "Choose a complete PC disc, game archive or SNES ROM."
                           : "File not found. Browse to its new location.";
            break;
        }
    }
    entity_tables_free(&tables);
    assets_close(&assets);
    l->focus = l->error ? BROWSE : LAUNCH;
}

static void choose(Launcher *l, const char *path) {
    close_browser(l);
    stop_edit(l);
    l->page = GAME;
    if (!path || SDL_strlcpy(l->path, path, sizeof l->path) >= sizeof l->path) {
        l->kind = INVALID;
        l->error = path ? "This path is too long." : "Picker unavailable. Drop a file or paste its path.";
        l->focus = BROWSE;
        return;
    }
    check_path(l);
}

static bool ready(const Launcher *l) {
    return l->kind == PC || l->kind == SNES || l->paused;
}

static void remember(Launcher *l, bool persist) {
    if (ready(l)) {
        if (!l->paused) prefs_path(l->prefs->path, l->path);
    } else if (persist) {
        /* A rejected command-line path must not replace the last usable file. */
        Preferences last;
        prefs_load(&last, false);
        SDL_strlcpy(l->prefs->path, last.path, sizeof last.path);
        l->prefs->pc[0] = 0;
    }
    if (persist) prefs_save(l->prefs);
}

/* The native picker may finish on another thread. Transfer its path to the
 * event loop without retaining references to the window or launcher stack. */
static Uint32 picked;
static void SDLCALL file_picked(void *unused, const char *const *files, int filter) {
    SDL_Event e;
    SDL_zero(e);
    e.type = picked;
    e.user.code = files == NULL ? -1 : files[0] != NULL;
    if (e.user.code == 1) e.user.data1 = SDL_strdup(files[0]);
    if (!SDL_PushEvent(&e)) SDL_free(e.user.data1);
}

#ifdef SDL_PLATFORM_ANDROID
/* The permission on content: URIs can expire after the picker closes.
 * Stream to private storage, then validate on the main thread and replace
 * the previous copy only once the new one has opened successfully. */
static int SDLCALL import_document(void *uri) {
    char *temp = NULL;
    const char *root = SDL_GetAndroidInternalStoragePath();
    if (root) SDL_asprintf(&temp, "%s/selection.part", root);
    SDL_IOStream *src = SDL_IOFromFile(uri, "rb");
    SDL_IOStream *dst = src && temp ? SDL_IOFromFile(temp, "wb") : NULL;
    SDL_free(uri);
    bool ok = false;
    if (dst) {
        u8 buf[32768];
        size_t count = 0;
        for (;;) {
            size_t n = SDL_ReadIO(src, buf, sizeof buf);
            if (!n) {
                ok = count && SDL_GetIOStatus(src) == SDL_IO_STATUS_EOF;
                break;
            }
            count += n;
            if (count > 1024u * 1024u * 1024u || SDL_WriteIO(dst, buf, n) != n) break;
        }
        if (!SDL_CloseIO(dst)) ok = false;
    }
    if (src) SDL_CloseIO(src);
    SDL_Event e = {0};
    e.type = picked;
    e.user.code = ok ? 2 : -1;
    e.user.data1 = ok ? temp : NULL;
    if (!SDL_PushEvent(&e) || !ok) {
        if (temp) SDL_RemovePath(temp);
        SDL_free(temp);
    }
    return 0;
}
#endif
static void browse(Launcher *l) {
#ifndef SDL_PLATFORM_ANDROID
    static const SDL_DialogFileFilter filters[] = {{"Game files", "iso;zip;epf;cab;sfc;smc;rom"},
                                                   {"All files", "*"}};
#endif
    if (l->pending) return;
    l->pending = true;
#ifdef SDL_PLATFORM_ANDROID
    /* Many document providers return application/octet-stream for ROMs. */
    SDL_ShowOpenFileDialog(file_picked, NULL, l->window, NULL, 0, NULL, false);
#else
    SDL_ShowOpenFileDialog(file_picked, NULL, l->window, filters, 2, NULL, false);
#endif
}

static bool net_field(const Launcher *l) {
    return l->prefs->network && ready(l) && !l->paused;
}
static char *field(Launcher *l) {
    if (!net_field(l)) return l->path;
    return l->prefs->network == ONLINE_HOST ? l->prefs->relay : l->prefs->address;
}
static bool online(const Launcher *l) {
    return net_field(l) && l->prefs->network >= ONLINE_HOST;
}
static bool make_room(const Launcher *l) {
    return net_field(l) && l->prefs->network == ONLINE_HOST;
}
static void paste(Launcher *l) {
    char *text = SDL_GetClipboardText();
    if (text && *text) {
        text[strcspn(text, "\r\n")] = 0;
        size_t n = strlen(text);
        if (net_field(l)) {
            if (make_room(l) ? peer_valid_server(text) : peer_valid_address(text, l->prefs->network == ONLINE_JOIN)) {
                if (make_room(l)) {
                    SDL_strlcpy(l->prefs->relay, text, sizeof l->prefs->relay);
                    SDL_memset(l->prefs->address, 0, sizeof l->prefs->address);
                } else SDL_strlcpy(l->prefs->address, text, sizeof l->prefs->address);
                l->cursor = (int)strlen(text);
                l->selectAll = false;
                l->notice = NULL;
            } else l->notice = make_room(l) ? "Use a hostname or IPv4 address."
                               : online(l) ? "Paste the complete invite." : "Use an IPv4 address.";
        } else if (n >= 2 && (*text == '"' || *text == '\'') && *text == text[n - 1]) {
            text[n - 1] = 0;
            choose(l, text + 1);
        } else
            choose(l, text);
    }
    SDL_free(text);
}

static void edit(Launcher *l, SDL_Keycode key, const char *text) {
    char *s = field(l);
    int n = (int)strlen(s);
    if (text || key == SDLK_BACKSPACE || key == SDLK_DELETE) {
        if (l->selectAll) l->cursor = n = *s = 0;
        if (make_room(l)) SDL_memset(l->prefs->address, 0, sizeof l->prefs->address);
        l->notice = NULL;
    }
    l->selectAll = false;
    const char *left = s + l->cursor, *right = left;
    if (l->cursor) SDL_StepBackUTF8(s, &left);
    if (*right) SDL_StepUTF8(&right, NULL);
    if (text) {
        int added = (int)strlen(text);
        size_t cap = make_room(l) ? sizeof l->prefs->relay : net_field(l) ? sizeof l->prefs->address : sizeof l->path;
        if (added + n >= (int)cap) return;
        if (net_field(l)) {
            const char *allowed = online(l) ? ".-0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ#"
                                            : ".0123456789";
            if (strspn(text, allowed) != (size_t)added || (make_room(l) && strchr(text, '#'))) return;
        }
        memmove(s + l->cursor + added, s + l->cursor, n - l->cursor + 1);
        memcpy(s + l->cursor, text, added);
        l->cursor += added;
    } else if (key == SDLK_HOME)
        l->cursor = 0;
    else if (key == SDLK_END)
        l->cursor = n;
    else if (key == SDLK_LEFT)
        l->cursor = (int)(left - s);
    else if (key == SDLK_RIGHT)
        l->cursor = (int)(right - s);
    else if (key == SDLK_DELETE)
        memmove(s + l->cursor, right, strlen(right) + 1);
    else if (key == SDLK_BACKSPACE) {
        memmove(s + (left - s), s + l->cursor, n - l->cursor + 1);
        l->cursor = (int)(left - s);
    }
}

static void button(int x, int y, int w, int h, const char *text, bool hot, bool gold, bool disabled) {
    u32 bg = disabled ? 0x26324a : gold ? (hot ? 0xffdb82 : GOLD) : (hot ? HOVER : CARD);
    u32 fg = disabled ? 0x8293af : gold ? NAVY : WHITE;
    panel(x, y, w, h, 9, gold && !disabled ? 0xda8c26 : hot ? GOLD : OUTLINE);
    panel(x + 1, y + 1, w - 2, h - (gold ? 4 : 2), 8, bg);
    centered(BOLD, x + w / 2 + (gold ? 10 : 0), y + h / 2 - (gold ? 1 : 0), fg, text);
    if (gold)
        for (int i = -7; i <= 7; i++)
            rect(x + (w - text_width(BODY, text)) / 2 - 14, y + h / 2 - 1 + i, 12 - SDL_abs(i) * 3 / 2, 1,
                 fg);
}

static bool highlight(const Launcher *l, int id) {
    return (l->hot ? l->hot : l->focus) == id;
}

static void path_field(Launcher *l) {
    label(SMALL, 48, 461, MUTED,
          make_room(l) ? "RELAY SERVER   /   COPY A PRIVATE INVITE, THEN LAUNCH"
          : online(l) ? "PRIVATE INVITE   /   PASTE FROM YOUR HOST"
          : net_field(l) ? (l->prefs->network == LAN_HOST ? "YOUR LOCAL IPV4 ADDRESS   /   TRUSTED NETWORK ONLY"
                                                 : "HOST IPV4 ADDRESS   /   TRUSTED NETWORK ONLY")
                       : "FILE PATH");
    panel(48, 480, 778, 48, 8, l->editing || highlight(l, PATH_FIELD) ? GOLD : OUTLINE);
    panel(49, 481, 776, 46, 7, NAVY);
    char *s = field(l);
    int width = text_width(BODY, s);
    int caret = width;
    if (l->editing) {
        char c = s[l->cursor];
        s[l->cursor] = 0;
        caret = text_width(BODY, s);
        s[l->cursor] = c;
    }
    int start = 65 - SDL_max(0, caret - 742);
    SDL_Renderer *ren = SDL_GetRenderer(l->window);
    SDL_Rect clip = {64, 482, 746, 44};
    SDL_SetRenderClipRect(ren, &clip);
    if (l->selectAll) rect(start, 490, width, 28, OUTLINE);
    if (!*s && !l->editing)
        label(BODY, 65, 504, 0x8293af,
              make_room(l) ? "Relay hostname or IPv4 address"
              : online(l) ? "Paste the invite here"
              : net_field(l) ? "Enter address, e.g. 192.168.1.15" : "Type or paste a file or folder path");
    else
        label(BODY, start, 504, WHITE, online(l) && !l->editing && strchr(s, '#') ? "Private invite ready" : s);
    if (l->editing && !l->selectAll && SDL_GetTicks() % 1000 < 600) rect(start + caret, 492, 2, 24, GOLD);
    SDL_SetRenderClipRect(ren, NULL);
    bool copy = make_room(l) && *field(l);
    button(840, 480, 112, 48, copy ? "Invite" : "Paste", highlight(l, PASTE), false, false);
}

static void game_page(Launcher *l) {
    bool active = highlight(l, BROWSE) || l->dragging;
    u32 edge = l->kind == INVALID ? RED : active ? GOLD : ready(l) ? 0x396a70 : OUTLINE;
    panel(48, 280, 904, 146, 14, edge);
    panel(50, 282, 900, 142, 12, l->dragging ? HOVER : CARD);
    media_icon(84, 310);
    char companion[128];
#ifdef SDL_PLATFORM_ANDROID
    const char *title = "Choose your game file";
#else
    const char *title = "Drop your game file here";
#endif
    const char *info = "PC disc (.iso), SNES ROM (.sfc, .smc) or ZIP archive";
    if (l->dragging)
        title = "Release to check this game";
    else if (l->editing && !net_field(l)) {
        title = "Enter the game path below";
        info = "Press Enter to check the file.";
    } else if (l->kind == INVALID) {
        title = "Could not load this file";
        info = l->error;

    } else if (l->kind == SNES) {
        title = "Asterix & Obelix  /  SNES";
        const char *pc = l->prefs->pc + strlen(l->prefs->pc);
        while (pc > l->prefs->pc && pc[-1] != '/' && pc[-1] != '\\')
            pc--;
        if (!*pc)
            info = "ROM only  /  Cartridge graphics and audio";
        else if (text_width(SMALL, pc) > 235)
            info = "Using PC support files";
        else {
            snprintf(companion, sizeof companion, "PC support from %s", pc);
            info = companion;
        }
    } else if (l->kind == PC) {
        title = "Asterix & Obelix  /  PC";
        info = "Select Change file to use another copy";
    }
    if (net_field(l))
        info = l->notice ? l->notice : online(l) ? "Use the same game files and version. UDP 29297."
                                                : "Use matching game data. Esc leaves the session.";
    else if (ready(l) && l->prefs->practice.coop)
        info = "P2 uses a gamepad or IJKL + U / O / P";
    label(HEADING, 230, 336, WHITE, title);
    label(text_width(BODY, info) > 505 ? SMALL : BODY, 230, 374, l->kind == INVALID ? RED : MUTED, info);
    button(754, ready(l) ? 298 : 329, 168, 48,
           l->pending ? "Opening..."
           : ready(l) ? "Change file"
                      : "Browse files",
           active, false, false);
    if (ready(l)) button(754, 359, 168, 48, "Find game", highlight(l, FIND_GAME), false, false);
    path_field(l);
}

static void lobby_page(Launcher *l) {
    l->games = *lobby_poll(l->browser);
    const LobbyPage *g = &l->games;
    if (l->focus >= JOIN_LOBBY + g->count && l->focus < LOBBY_END)
        l->focus = g->count ? JOIN_LOBBY : REFRESH_GAMES;
    char text[96];
    const char *edition = l->edition == SAVE_ROM ? "SNES" : l->edition == SAVE_PAIRED ? "SNES + PC" : "PC";
    snprintf(text, sizeof text, "Public lobbies  /  %s", edition);
    label(HEADING, 48, 286, GOLD, text);
    const char *server = l->prefs->relay;
    label(SMALL, 48, 317, MUTED, text_width(SMALL, server) < 510 ? server : "Custom relay");
    button(804, 273, 148, 48, "Refresh", highlight(l, REFRESH_GAMES), false, false);
    if (g->pages > 1) {
        button(558, 273, 65, 48, "Prev", highlight(l, PREVIOUS_PAGE), false, false);
        snprintf(text, sizeof text, "%d / %d", g->page + 1, g->pages);
        centered(SMALL, 677, 298, WHITE, text);
        button(730, 273, 65, 48, "Next", highlight(l, NEXT_PAGE), false, false);
    }
    if (g->status) {
        panel(48, 348, 904, 176, 12, CARD);
        centered(BODY, 500, 416, WHITE, g->status);
        centered(SMALL, 500, 454, MUTED, "Only games with matching files and version appear here.");
    }
    for (int i = 0; i < g->count; i++) {
        const LobbyRow *r = &g->row[i];
        int y = 344 + i * 51;
        bool hot = highlight(l, JOIN_LOBBY + i);
        panel(48, y, 904, 45, 8, hot ? GOLD : OUTLINE);
        panel(49, y + 1, 902, 43, 7, hot ? HOVER : CARD);
        panel(70, y + 18, 9, 9, 4, GREEN);
        snprintf(text, sizeof text, "Village  /  %02X%02X%02X", r->id[0], r->id[1], r->id[2]);
        label(BOLD, 98, y + 22, WHITE, text);
        label(SMALL, 380, y + 22, MUTED, "1 / 2 PLAYERS");
        snprintf(text, sizeof text, "Waiting %d:%02d", r->seconds / 60, r->seconds % 60);
        label(SMALL, 545, y + 22, MUTED, text);
        centered(BOLD, 838, y + 22, GOLD, "Join as Asterix");
    }
    rect(0, 560, 1000, 80, NAVY);
    button(48, 575, 130, 50, "Back", highlight(l, LOBBY_BACK), false, false);
    label(SMALL, 206, 591, WHITE, "Host as Obelix. Anyone with matching files can join.");
    label(SMALL, 206, 612, MUTED, "For friends only, use Online host on the Game tab.");
    button(733, 575, 219, 50, "Open lobby", highlight(l, OPEN_LOBBY), true, false);
}

/* Preserve the v1 settings order in saved files. */
static const int optionOrder[N_SETTINGS] = {
    MODE, RESOLUTION, SCALING, FILTER, MUSIC_VOLUME, HERO, DIFFICULTY, WIDE, VSYNC, EFFECT_VOLUME, BEHAVIOR};

static void settings_page(Launcher *l) {
    for (int row = 0; row < N_SETTINGS; row++) {
        int i = optionOrder[row];
        int x = 48 + (row / 5) * 472, y = 255 + (row % 5) * 50;
        if (i == BEHAVIOR) {
            x = 48;
            y = 505;
        }
        int n = SDL_clamp(l->prefs->value[i], 0, options[i].count - 1);
        bool active = highlight(l, OPTION + row);
        label(BODY, x, y + 26, WHITE, options[i].name);
        panel(x + 195, y + 4, 237, 44, 8, active ? GOLD : OUTLINE);
        panel(x + 196, y + 5, 235, 42, 7, active ? HOVER : CARD);
        centered(BODY, x + 313, y + 26, WHITE, options[i].choices[n]);
        for (int j = -5; j <= 5; j++) {
            rect(x + 213 + SDL_abs(j), y + 26 + j, 3, 1, GOLD);
            rect(x + 411 - SDL_abs(j), y + 26 + j, 3, 1, GOLD);
        }
    }
    static const char *const tips[] = {"Gamepad uses SNES. Keyboard uses DOS.",
                                       "Hold Jump for height and to aim the javelin.",
                                       "Fixed jump height. Hold Punch to aim the javelin."};
    label(SMALL, 520, 519, GOLD, tips[l->prefs->value[BEHAVIOR]]);
    label(SMALL, 520, 540, MUTED,
          l->prefs->value[WIDE] ? "Widescreen can change enemy spawns."
                                : "Hero, difficulty and playfield apply at launch.");
}

static const char *button_name(int code) {
    if (pad_nintendo()) {
        switch (code) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return "South / B";
        case SDL_GAMEPAD_BUTTON_EAST: return "East / A";
        case SDL_GAMEPAD_BUTTON_WEST: return "West / Y";
        case SDL_GAMEPAD_BUTTON_NORTH: return "North / X";
        case SDL_GAMEPAD_BUTTON_START: return "Plus";
        }
    }
    switch (code) {
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-pad left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-pad right";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-pad up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-pad down";
    case SDL_GAMEPAD_BUTTON_SOUTH: return "South / A";
    case SDL_GAMEPAD_BUTTON_EAST: return "East / B";
    case SDL_GAMEPAD_BUTTON_WEST: return "West / X";
    case SDL_GAMEPAD_BUTTON_NORTH: return "North / Y";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "Left shoulder";
    case SDL_GAMEPAD_BUTTON_START: return "Start";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "Right shoulder";
    default: {
        const char *name = SDL_GetGamepadStringForButton(code);
        return name ? name : "Unknown";
    }
    }
}

static void controls_page(Launcher *l) {
    static const char *const names[] = {"Left", "Right", "Up",     "Down",      "Run",
                                        "Jump", "Punch", "Rewind", "Pause menu"};
    label(SMALL, 62, 272, GOLD, "ACTION");
    label(SMALL, 324, 272, GOLD, "KEYBOARD");
    label(SMALL, 646, 272, GOLD, pad_nintendo() ? "GAMEPAD  /  SWITCH" : "GAMEPAD  /  XBOX");
    for (int i = 0; i < ACTIONS; i++) {
        int y = 299 + i * 25;
        if (!(i % 2)) panel(48, y - 12, 904, 25, 5, CARD);
        label(BODY, 62, y, WHITE, names[i]);
        for (int p = 0; p < 2; p++) {
            int id = BIND + i + p * ACTIONS, x = 308 + p * 322;
            bool capture = l->capture == id;
            const char *value =
                p ? button_name(l->prefs->buttons[i]) : SDL_GetScancodeName(l->prefs->keys[i]);
            if (capture) value = p ? "Press a button..." : "Press a key...";
            if (highlight(l, id) || capture) panel(x, y - 12, 298, 25, 5, capture ? GOLD : HOVER);
            label(BODY, x + 16, y, capture ? NAVY : highlight(l, id) ? GOLD : WHITE, value);
        }
    }
    label(SMALL, 48, 536, l->conflict ? RED : MUTED,
          l->conflict  ? "Reserved shortcut. Choose another input or press Esc."
          : l->capture ? "Esc cancels. An existing binding will swap places."
                       : "Select a binding to change it. The left stick also moves your hero.");
    button(760, 518, 192, 36, "Reset controls", highlight(l, RESET_KEYS), false, false);
}

static const int groupStart[] = {0, 16, 28, 44};
static int group_size(Launcher *l) {
    return groupStart[l->group + 1] - groupStart[l->group];
}
static void select_group(Launcher *l, int group) {
    l->group = (group + 3) % 3;
    l->focus = STAGE;
    int index = practice_index(l->prefs->practice.current);
    if (index >= groupStart[l->group] && index < groupStart[l->group + 1])
        l->focus += index - groupStart[l->group];
}

static void debug_page(Launcher *l) {
    static const char *const groups[] = {"Adventure", "Games & finale", "Bonus rooms"};
    static const char *const cheats[] = {"No damage", "Extra lives", "Stop clock", "Half speed",
                                         "Auto sprint"};
    static const char *const hints[] = {"Ignore enemy attacks. Pits and crushing can still cost a life.",
                                        "Keep at least three lives in reserve.",
                                        "Freeze the level countdown. Race times still advance.",
                                        "Play at half speed for precise jumps and punches.",
                                        "Tap Run automatically in the Olympic events and bullfight."};
    static const char *const names[] = {
        "Village",  "Crossing",    "Garden", "London",  "Rugby",    "Road",       "Lake",
        "Mountain", "Bank",        "Port",   "Country", "Olympia",  "Stadium",    "Desert",
        "Nile",     "Desert camp", "Palace", "Pirates", "Pyrenees", "Roman camp", "Bullfight",
        "Cliff",    "Underground", "Tower",  "Vault",   "Running",  "Hurdles",    "Javelin"};
    Practice *p = &l->prefs->practice;
    for (int i = 0; i < 3; i++) {
        int x = 48 + 218 * i;
        bool active = l->group == i;
        panel(x, 259, 208, 34, 6, active ? HOVER : highlight(l, GROUP + i) ? CARD : INK);
        centered(BODY, x + 104, 276, active ? GOLD : WHITE, groups[i]);
    }
    label(SMALL, 736, 276, MUTED, "F3   /   Debug menu");
    for (int i = 0; i < group_size(l); i++) {
        int x = 48 + i % 4 * 228, y = 302 + i / 4 * 41;
        int level = practice_levels[groupStart[l->group] + i];
        bool active = highlight(l, STAGE + i);
        panel(x, y, 220, 36, 6, active ? GOLD : CARD);
        if (p->current == level && l->paused) panel(x + 10, y + 14, 8, 8, 4, active ? NAVY : GREEN);
        centered(BODY, x + 110, y + 18, active ? NAVY : WHITE,
                 level < 28 ? names[level] : level_exe_name(level));
    }
    for (int i = 0; i < CHEAT_COUNT; i++) {
        int x = 48 + i * 182;
        bool on = p->enabled[i], active = highlight(l, CHEAT + i);
        panel(x, 477, 174, 38, 7, active ? GOLD : on ? GREEN : OUTLINE);
        panel(x + 2, 479, 170, 34, 6, on ? 0x153b39 : active ? HOVER : CARD);
        centered(BODY, x + 87, 496, on ? GREEN : active ? GOLD : WHITE, cheats[i]);
    }
    int id = l->hot ? l->hot : l->focus;
    const char *hint = ready(l) ? "Select a level to start fresh. PgUp / PgDn skip levels during play."
                                : "Choose a game file on the Game tab first.";
    if (id >= STAGE && id < STAGE + group_size(l) && practice_levels[groupStart[l->group] + id - STAGE] == 12)
        hint = "Stadium starts the full tournament. Running is the first of three events.";
    if (id >= CHEAT && id < CHEAT + CHEAT_COUNT) hint = hints[id - CHEAT];
    label(SMALL, 48, 537, MUTED, hint);
}

static void pause_page(Launcher *l) {
    World *w = l->session->world;
    SaveInfo *slot = &l->slots[l->slot - 1];
    char line[128];
    panel(48, 270, 488, 264, 12, CARD);
    label(SMALL, 74, 299, GOLD, l->session->canSave ? "GAME PAUSED" : "GAME MENU");
    snprintf(line, sizeof line, "%s   /   %s", w->game.character ? "Asterix" : "Obelix", w->lv.name);
    label(HEADING, 74, 335, WHITE, line);
    Player *p = world_player(w);
    snprintf(line, sizeof line, "Score  %d      Lives  %d      Stars  %d", p->score, p->lives, p->stars);
    label(BODY, 74, 371, MUTED, line);
    rect(74, 397, 428, 1, OUTLINE);
    SaveSource source = save_source(w->assets);
    const char *group = source == SAVE_ROM ? "SNES" : source == SAVE_PAIRED ? "SNES + PC" : "PC";
    snprintf(line, sizeof line, "SAVE SLOT %d     /     %s", l->slot, group);
    label(SMALL, 74, 422, GOLD, line);
    if (slot->valid)
        snprintf(line, sizeof line, "%s  /  %s  /  %d pts", slot->hero ? "Asterix" : "Obelix",
                 level_exe_name(slot->level), slot->points);
    else
        snprintf(line, sizeof line, "%s", slot->exists ? "Incompatible or damaged save" : "Empty slot");
    label(BODY, 74, 457, WHITE, line);
    const char *hint = l->notice ? l->notice : "Choose a slot with Left or Right.";
    if (l->confirm)
        hint = l->confirm == SAVE_RUN   ? "Confirm again to replace this save."
               : l->confirm == LOAD_RUN ? "Confirm again to load and lose progress."
                                        : "Confirm again to leave this run.";
    label(SMALL, 74, 503, l->notice ? GREEN : MUTED, hint);
    char select[32];
    snprintf(select, sizeof select, "<     Slot %d of %d     >", l->slot, SAVE_SLOTS);
    const char *labels[] = {"Resume", select, "Save game", "Load game", "Back to launcher", "Quit game"};
    for (int i = 0; i < 6; i++) {
        int id = RESUME_RUN + i;
        bool disabled = (id == SAVE_RUN && !l->session->canSave) || (id == LOAD_RUN && !slot->valid);
        button(560, 267 + i * 46, 392, 40, labels[i], highlight(l, id), id == RESUME_RUN, disabled);
    }
}

static void draw(Launcher *l) {
    rect(0, 0, 1000, 640, INK);
    landscape();
    rect(0, 249, 1000, 1, OUTLINE);
    static const char *const tabs[] = {"Game", "Settings", "Controls", "Debug"};
    for (int i = 0; i < PAGES; i++) {
        int x = 48 + 122 * i;
        bool selected = l->page == i;
        centered(HEADING, x + 54, 220,
                 selected                     ? GOLD
                 : highlight(l, TAB_GAME + i) ? WHITE
                                              : MUTED,
                 l->paused && i == GAME ? "Paused" : tabs[i]);
        if (selected) rect(x, 246, 108, 4, GOLD);
    }
    label(SMALL, 580, 220, MUTED, "v" AO_VERSION);
    const char *status = pad_connected() ? "Gamepad connected" : "Keyboard";
    int left = 952 - text_width(SMALL, status);
    panel(left - 19, 216, 9, 9, 4, pad_connected() ? GREEN : MUTED);
    label(SMALL, left, 220, MUTED, status);
    if (l->browser) {
        lobby_page(l);
        return;
    }
    if (l->page == GAME && l->paused)
        pause_page(l);
    else if (l->page == GAME)
        game_page(l);
    else if (l->page == SETTINGS)
        settings_page(l);
    else if (l->page == CONTROLS)
        controls_page(l);
    else
        debug_page(l);
    rect(0, 560, 1000, 80, NAVY);
    rect(0, 560, 1000, 1, OUTLINE);
    bool active = highlight(l, EXIT_BUTTON);
    panel(48, 586, 46, 28, 5, active ? HOVER : OUTLINE);
    centered(SMALL, 71, 600, WHITE, "Esc");
    label(SMALL, 105, 600, active ? WHITE : MUTED, l->paused ? "Resume" : "Quit");
    if (l->page == GAME && ready(l) && !l->paused) {
        button(220, 575, 222, 50,
               l->prefs->network == LAN_HOST ? "2P  /  LAN host"
               : l->prefs->network == LAN_JOIN ? "2P  /  LAN join"
               : l->prefs->network == ONLINE_HOST ? "2P  /  Online host"
               : l->prefs->network == ONLINE_JOIN ? "2P  /  Online join"
               : l->prefs->practice.coop ? "2P  /  Local co-op"
                                         : "1P  /  Solo",
               highlight(l, PLAYERS), false, false);
        if (net_field(l)) {
            label(SMALL, 480, 600, MUTED, (l->prefs->network == LAN_HOST || make_room(l)) ? "P1  /  Obelix" : "P2  /  Asterix");
        } else if (l->slot)
            button(470, 575, 240, 50, "Continue last save", highlight(l, CONTINUE_GAME), false, false);
        else {
            panel(536, 595, 10, 10, 5, GREEN);
            label(BODY, 558, 600, GREEN, "Ready to play");
        }
    } else if (l->page != GAME)
        label(SMALL, 244, 600, MUTED, "Tab switches pages");
    if (l->paused && l->page == GAME) {
        label(SMALL, 245, 600, MUTED, "Tab or shoulder buttons switch pages");
        return;
    }
    button(733, 575, 219, 50, l->paused ? "Resume" : "Launch game", highlight(l, LAUNCH), true,
           !ready(l) && !l->editing);
}

static int hit(Launcher *l, int x, int y) {
    if (x < 48 || x >= 952) return NONE;
    if (y >= 192 && y < 250 && (x - 48) / 122 < PAGES) return TAB_GAME + (x - 48) / 122;
    if (l->browser) {
        if (y >= 575 && y < 625) return x < 178 ? LOBBY_BACK : x >= 733 ? OPEN_LOBBY : NONE;
        if (y >= 273 && y < 321) {
            if (x >= 804) return REFRESH_GAMES;
            if (l->games.pages > 1 && x >= 558 && x < 623) return PREVIOUS_PAGE;
            if (l->games.pages > 1 && x >= 730 && x < 795) return NEXT_PAGE;
        }
        if (y >= 344 && (y - 344) % 51 < 45 && (y - 344) / 51 < l->games.count)
            return JOIN_LOBBY + (y - 344) / 51;
        return NONE;
    }
    if (l->page == GAME && ready(l) && !l->paused && x >= 220 && x < 442 && y >= 575 && y < 625)
        return PLAYERS;
    if (!l->paused && !net_field(l) && l->page == GAME && l->slot && x >= 470 && x < 710 && y >= 575 &&
        y < 625)
        return CONTINUE_GAME;
    if (y >= 575 && y < 625) return x >= 733 ? LAUNCH : x < 180 ? EXIT_BUTTON : NONE;
    if (l->page == GAME && l->paused)
        return x >= 560 && y >= 267 && y < 543 && (y - 267) % 46 < 40 ? RESUME_RUN + (y - 267) / 46 : NONE;
    if (l->page == GAME) {
        if (ready(l) && x >= 754 && x < 922 && y >= 359 && y < 407) return FIND_GAME;
        if (y >= 280 && y < 426) return BROWSE;
        if (y >= 480 && y < 528) return x < 826 ? PATH_FIELD : x >= 840 ? PASTE : NONE;
    }
    if (l->page == CONTROLS) {
        if (x >= 760 && y >= 518 && y < 554) return RESET_KEYS;
        if (x >= 308 && y >= 287 && y < 512 && (x - 308) % 322 < 298)
            return BIND + (y - 287) / 25 + (x - 308) / 322 * ACTIONS;
    }
    if (l->page == DEBUG_PAGE) {
        if (y >= 259 && y < 293 && x < 702) return GROUP + (x - 48) / 218;
        if (y >= 302 && y < 466 && (y - 302) % 41 < 36 && (x - 48) % 228 < 220) {
            int slot = (y - 302) / 41 * 4 + (x - 48) / 228;
            if (slot < group_size(l)) return STAGE + slot;
        }
        if (y >= 477 && y < 515) return CHEAT + (x - 48) / 182;
    }
    if (l->page == SETTINGS && y >= 505 && y < 555 && x < 480) return OPTION + 10;
    if (l->page == SETTINGS && y >= 255 && y < 505 && (x - 48) % 472 < 432)
        return OPTION + (x - 48) / 472 * 5 + (y - 255) / 50;
    return NONE;
}

static void switch_tab(Launcher *l, int page) {
    if (l->browser) close_browser(l);
    if (l->editing) {
        if (net_field(l))
            stop_edit(l);
        else
            check_path(l);
    }
    l->confirm = 0;
    l->page = (page + PAGES) % PAGES;
    l->focus = l->page == SETTINGS ? OPTION : ready(l) ? LAUNCH : BROWSE;
    if (l->page == GAME && l->paused) l->focus = RESUME_RUN;
    if (l->page == CONTROLS) l->focus = BIND;
    if (l->page == DEBUG_PAGE) {
        int i = practice_index(l->prefs->practice.current);
        select_group(l, i < 16 ? 0 : i < 28 ? 1 : 2);
    }
    l->hot = NONE;
}

static void change(Launcher *l, int index, int delta) {
    int count = options[index].count;
    int *v = &l->prefs->value[index];
    *v = (*v + count + delta) % count;
}

enum { STAY, PLAY_GAME, CLOSE };
static int activate(Launcher *l, int id, int x) {
    if (l->browser && !(id >= TAB_GAME && id <= TAB_DEBUG)) {
        if (id == LOBBY_BACK) {
            close_browser(l);
        } else if (id == OPEN_LOBBY || (id >= JOIN_LOBBY && id < JOIN_LOBBY + l->games.count)) {
            Preferences *p = l->prefs;
            p->network = id == OPEN_LOBBY ? PUBLIC_HOST : PUBLIC_JOIN;
            p->practice.coop = false;
            if (id != OPEN_LOBBY) memcpy(p->lobbyId, l->games.row[id - JOIN_LOBBY].id, LOBBY_ID);
            return PLAY_GAME;
        } else if (id == REFRESH_GAMES && !l->games.pages) {
            close_browser(l);
            return activate(l, FIND_GAME, -1);
        } else if (id == REFRESH_GAMES || id == PREVIOUS_PAGE || id == NEXT_PAGE) {
            int n = SDL_max(1, l->games.pages);
            int delta = id == PREVIOUS_PAGE ? -1 : id == NEXT_PAGE ? 1 : 0;
            lobby_refresh(l->browser, (l->games.page + n + delta) % n);
            l->focus = REFRESH_GAMES;
        }
        return STAY;
    }
    if (id == CONTINUE_GAME && !net_field(l) && l->slot && ready(l) && !l->paused) {
        l->prefs->continueSlot = l->slot;
        return PLAY_GAME;
    }
    if (l->paused && id >= RESUME_RUN && id <= QUIT_GAME) {
        l->focus = id;
        l->notice = NULL;
        if (id == RESUME_RUN) return PLAY_GAME;
        if (id == SLOT) {
            l->slot = 1 + (l->slot - 1 + (x >= 0 && x < 756 ? -1 : 1) + SAVE_SLOTS) % SAVE_SLOTS;
            l->confirm = 0;
            return STAY;
        }
        SessionMenu *s = l->session;
        SaveInfo *slot = &l->slots[l->slot - 1];
        if ((id == SAVE_RUN && !s->canSave) || (id == LOAD_RUN && !slot->valid)) return STAY;
        if (l->confirm != id && ((id == SAVE_RUN && slot->exists) || (id >= LOAD_RUN && s->canSave))) {
            l->confirm = id;
            return STAY;
        }
        l->confirm = 0;
        if (id == QUIT_GAME) return CLOSE;
        if (id == RETURN_GAME) {
            s->leave = true;
            return PLAY_GAME;
        }
        if (id == SAVE_RUN) {
            bool ok = save_write(s->world, l->slot, l->prefs->value[BEHAVIOR]);
            *slot = save_info(save_source(s->world->assets), l->slot);
            l->notice = ok ? "Game saved." : "Could not write save.";
        }
        if (id == LOAD_RUN) {
            if (slot->width != s->world->fbW || slot->height != s->world->fbH) {
                l->notice = "Use Continue with the saved playfield.";
            } else if (save_restore(s->world, l->slot, &l->prefs->value[BEHAVIOR])) {
                s->loaded = true;
                return PLAY_GAME;
            } else
                l->notice = "Save does not match these files.";
        }
        return STAY;
    }
    if (id == PATH_FIELD) {
        if (!l->editing) {
            SDL_StartTextInput(l->window);
            l->editing = l->selectAll = true;
            l->cursor = (int)strlen(field(l));
            if (!net_field(l)) l->kind = EMPTY;
        }
        l->focus = PATH_FIELD;
        return STAY;
    }
    if (l->editing) {
        if (net_field(l))
            stop_edit(l);
        else
            check_path(l);
    }
    if (id == EXIT_BUTTON) return l->paused ? PLAY_GAME : CLOSE;
    if (id == FIND_GAME && ready(l) && !l->paused) {
        l->browser = lobby_find(l->prefs->relay, l->media);
        if (!l->browser) {
            l->prefs->network = ONLINE_HOST;
            l->prefs->practice.coop = false;
            SDL_memset(l->prefs->address, 0, sizeof l->prefs->address);
            l->notice = "Check your relay hostname before searching.";
            l->focus = PATH_FIELD;
        } else {
            l->games = (LobbyPage){0};
            l->focus = REFRESH_GAMES;
            l->hot = NONE;
        }
        return STAY;
    }
    if (id == LAUNCH && net_field(l) && !peer_valid_address(l->prefs->address, online(l))) {
        if (make_room(l) && peer_valid_server(l->prefs->relay)) {
            l->notice = "Press Invite to copy a private code before launching.";
            l->focus = PASTE;
            return STAY;
        }
        l->notice = make_room(l) ? "Use a hostname or IPv4 address."
                    : online(l) ? "Paste the complete invite." : "Use an IPv4 address.";
        switch_tab(l, GAME);
        return activate(l, PATH_FIELD, -1);
    }
    if (id == LAUNCH) {
        if (ready(l)) return PLAY_GAME;
        switch_tab(l, GAME);
        return STAY;
    }
    if (id >= TAB_GAME && id <= TAB_DEBUG) switch_tab(l, id - TAB_GAME);
    if (id == BROWSE) browse(l);
    if (id == PLAYERS) {
        Preferences *p = l->prefs;
        if (p->practice.coop) {
            p->network = LAN_HOST;
            p->practice.coop = false;
        } else if (p->network) {
            if (p->network != LAN_HOST) SDL_memset(p->address, 0, sizeof p->address);
            p->network = (p->network + 1) % NETWORK_MODES;
        } else p->practice.coop = true;
        l->notice = NULL;
        l->focus = PLAYERS;
    }
    if (id == PASTE && make_room(l) && *field(l)) {
        char *addr = l->prefs->address;
        if (!peer_valid_address(addr, true)) {
            if (!peer_invite(addr, l->prefs->relay)) {
                l->notice = "Check the relay hostname or IPv4 address.";
                return STAY;
            }
        }
        l->notice = SDL_SetClipboardText(addr) ? "Invite copied. Share privately, then launch."
                                              : "Clipboard unavailable. Allow clipboard access and retry.";
    } else if (id == PASTE) paste(l);
    if (id == RESET_KEYS) bindings_default(l->prefs);
    if (id >= BIND && id < GROUP) l->capture = l->focus = id;
    if (id >= GROUP && id < STAGE) select_group(l, id - GROUP);
    if (id >= STAGE && id < CHEAT) {
        if (!ready(l)) {
            switch_tab(l, GAME);
            return STAY;
        }
        l->prefs->network = 0;
        l->prefs->practice.jump = practice_levels[groupStart[l->group] + id - STAGE];
        return PLAY_GAME;
    }
    if (id >= CHEAT && id < OPTION) {
        int i = id - CHEAT;
        l->prefs->practice.enabled[i] = !l->prefs->practice.enabled[i];
        l->focus = id;
    }
    if (id >= OPTION) {
        l->focus = id;
        change(l, optionOrder[id - OPTION], x >= 0 && (x - 48) % 472 < 313 ? -1 : 1);
    }
    return STAY;
}

static int handle_key(Launcher *l, SDL_Keycode key, SDL_Keymod mod) {
    l->hot = NONE;
    if (key == SDLK_TAB || key == SDLK_PAGEDOWN || key == SDLK_PAGEUP) {
        switch_tab(l, l->page + ((mod & SDL_KMOD_SHIFT) || key == SDLK_PAGEUP ? -1 : 1));
        return STAY;
    }
    if (l->browser) {
        if (key == SDLK_ESCAPE) return activate(l, LOBBY_BACK, -1);
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)
            return activate(l, l->focus, -1);
        if (key == SDLK_F5) return activate(l, REFRESH_GAMES, -1);
        if (key == SDLK_LEFT || key == SDLK_RIGHT) {
            if (l->games.pages > 1) return activate(l, key == SDLK_LEFT ? PREVIOUS_PAGE : NEXT_PAGE, -1);
        }
        if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_LEFT || key == SDLK_RIGHT) {
            int entries[LOBBY_ROWS + 3] = {REFRESH_GAMES};
            int n = 1, row = 0;
            for (int i = 0; i < l->games.count; i++) entries[n++] = JOIN_LOBBY + i;
            entries[n++] = OPEN_LOBBY;
            entries[n++] = LOBBY_BACK;
            while (row < n && entries[row] != l->focus) row++;
            l->focus = entries[(row + (key == SDLK_UP || key == SDLK_LEFT ? -1 : 1) + n) % n];
        }
        return STAY;
    }
    if (!l->paused && mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
        if (key == SDLK_V) {
            paste(l);
            return STAY;
        }
        if (key == SDLK_O) {
            browse(l);
            return STAY;
        }
        if (key == SDLK_L || (l->editing && key == SDLK_A)) {
            switch_tab(l, GAME);
            return activate(l, PATH_FIELD, -1);
        }
    }
    bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if (l->editing) {
        if (net_field(l) && (enter || key == SDLK_ESCAPE))
            stop_edit(l);
        else if (enter)
            check_path(l);
        else if (key == SDLK_ESCAPE)
            choose(l, l->prefs->path);
        else
            edit(l, key, NULL);
        return STAY;
    }
    if (key == SDLK_F4) {
        cycle_filter(l->prefs);
        switch_tab(l, SETTINGS);
        l->focus = OPTION + 3;
        return STAY;
    }
    if (l->confirm && key == SDLK_ESCAPE) {
        l->confirm = 0;
        return STAY;
    }
    if (key == SDLK_ESCAPE) return l->paused ? PLAY_GAME : CLOSE;
    if (l->paused && l->page == GAME &&
        (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_LEFT || key == SDLK_RIGHT)) {
        l->confirm = 0;
        l->notice = NULL;
        if (key == SDLK_LEFT || key == SDLK_RIGHT) return activate(l, SLOT, key == SDLK_LEFT ? 560 : 951);
        l->focus = RESUME_RUN + (l->focus - RESUME_RUN + 6 + (key == SDLK_UP ? -1 : 1)) % 6;
        return STAY;
    }
    if (key == SDLK_F1) {
        if (l->paused) return PLAY_GAME;
        switch_tab(l, SETTINGS);
    }
    if (key == SDLK_F3) {
        if (l->paused && l->page == DEBUG_PAGE) return PLAY_GAME;
        switch_tab(l, DEBUG_PAGE);
        return STAY;
    }
    if (l->page == DEBUG_PAGE &&
        (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_DOWN || key == SDLK_UP)) {
        int dir = (key == SDLK_LEFT || key == SDLK_UP) ? -1 : 1;
        bool vertical = key == SDLK_DOWN || key == SDLK_UP;
        if (l->focus >= CHEAT) {
            if (vertical)
                l->focus = STAGE + (dir < 0 ? group_size(l) - 4 : 0) + (l->focus - CHEAT) % 4;
            else
                l->focus = CHEAT + (l->focus - CHEAT + dir + CHEAT_COUNT) % CHEAT_COUNT;
        } else {
            int i = l->focus - STAGE + (vertical ? dir * 4 : dir);
            if (i >= 0 && i < group_size(l))
                l->focus = STAGE + i;
            else if (vertical)
                l->focus = CHEAT + (l->focus - STAGE) % 4;
            else {
                select_group(l, l->group + dir);
                l->focus = STAGE + (dir < 0 ? group_size(l) - 1 : 0);
            }
        }
        return STAY;
    }
    if (l->page == CONTROLS &&
        (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_DOWN || key == SDLK_UP)) {
        int row = l->focus == RESET_KEYS ? ACTIONS : (l->focus - BIND) % ACTIONS;
        int col = l->focus >= BIND + ACTIONS;
        if (key == SDLK_UP || key == SDLK_DOWN)
            row = (row + (key == SDLK_DOWN ? 1 : -1) + ACTIONS + 1) % (ACTIONS + 1);
        else
            col = !col;
        l->focus = row == ACTIONS ? RESET_KEYS : BIND + col * ACTIONS + row;
        return STAY;
    }
    if (enter || key == SDLK_SPACE) return activate(l, l->focus, -1);
    if (key == SDLK_LEFT || key == SDLK_RIGHT) {
        int dir = key == SDLK_LEFT ? -1 : 1;
        if (l->focus >= OPTION)
            change(l, optionOrder[l->focus - OPTION], dir);
        else
            switch_tab(l, l->page + dir);
    }
    if (key == SDLK_UP || key == SDLK_DOWN) {
        int dir = key == SDLK_UP ? -1 : 1;
        if (l->page == SETTINGS) {
            int row = l->focus == LAUNCH ? N_SETTINGS : l->focus - OPTION;
            row = (row + dir + N_SETTINGS + 1) % (N_SETTINGS + 1);
            l->focus = row == N_SETTINGS ? LAUNCH : OPTION + row;
        } else if (l->page == GAME) {
            int entries[] = {BROWSE, PATH_FIELD, PASTE, LAUNCH, CONTINUE_GAME, PLAYERS, FIND_GAME};
            int n = ready(l) ? 4 : 3;
            if (l->slot && !net_field(l)) entries[n++] = CONTINUE_GAME;
            if (ready(l)) entries[n++] = PLAYERS;
            if (ready(l)) entries[n++] = FIND_GAME;
            int row = 0;
            while (row < n && entries[row] != l->focus)
                row++;
            l->focus = entries[(row + dir + n) % n];
        } else
            switch_tab(l, l->page + dir);
    }
    return STAY;
}

static int event(Launcher *l, SDL_Renderer *renderer, SDL_Event *e) {
    if (e->type == SDL_EVENT_QUIT) return CLOSE;
    if (e->type == picked) {
#ifdef SDL_PLATFORM_ANDROID
        if (e->user.code == 1 && e->user.data1 && SDL_strncmp(e->user.data1, "content://", 10) == 0) {
            SDL_Thread *thread = SDL_CreateThread(import_document, "game import", e->user.data1);
            if (thread) {
                SDL_DetachThread(thread);
                return STAY;
            }
            SDL_free(e->user.data1);
            e->user.data1 = NULL;
            e->user.code = -1;
        }
        if (e->user.code == 2) {
            l->pending = false;
            choose(l, e->user.data1);
            char dest[4096];
            SDL_snprintf(dest, sizeof dest, "%s/%s", SDL_GetAndroidInternalStoragePath(),
                         l->kind == SNES ? "cartridge.dat" : "pc-game.dat");
            if (ready(l) && SDL_RenamePath(e->user.data1, dest)) {
                prefs_path(l->path, dest);
            } else {
                SDL_RemovePath(e->user.data1);
                if (ready(l)) {
                    l->kind = INVALID;
                    l->error = "Could not store imported game.";
                }
            }
            SDL_free(e->user.data1);
            return STAY;
        }
#endif
        l->pending = false;
        if (e->user.code && !l->paused) {
            choose(l, e->user.data1);
        }
        SDL_free(e->user.data1);
        return STAY;
    }
    if (l->pending) return STAY;
    if (l->capture) {
        bool button = l->capture >= BIND + ACTIONS;
        int row = (l->capture - BIND) % ACTIONS;
        if ((e->type == SDL_EVENT_KEY_DOWN && e->key.key == SDLK_ESCAPE) ||
            e->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button == SDL_GAMEPAD_BUTTON_BACK)) {
            l->capture = 0;
        } else if ((button && e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ||
                   (!button && e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat)) {
            int code = button ? e->gbutton.button : e->key.scancode;
            if (bind_input(l->prefs, row, button, code))
                l->capture = 0;
            else
                l->conflict = true;
        } else if (e->type == SDL_EVENT_GAMEPAD_ADDED || e->type == SDL_EVENT_GAMEPAD_REMOVED)
            pad_connect();
        if (!l->capture) l->conflict = false;
        return STAY;
    }
    if (!l->paused) {
        if (e->type == SDL_EVENT_DROP_BEGIN) {
            switch_tab(l, GAME);
            l->dragging = true;
        }
        if (e->type == SDL_EVENT_DROP_COMPLETE) l->dragging = false;
        if (e->type == SDL_EVENT_DROP_FILE) {
            l->dragging = false;
            choose(l, e->drop.data);
        }
        if (e->type == SDL_EVENT_TEXT_INPUT && l->editing) edit(l, 0, e->text.text);
    }
    if (e->type == SDL_EVENT_MOUSE_MOTION || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        SDL_ConvertEventToRenderCoordinates(renderer, e);
        bool motion = e->type == SDL_EVENT_MOUSE_MOTION;
        int x = (int)(motion ? e->motion.x : e->button.x), y = (int)(motion ? e->motion.y : e->button.y);
        l->hot = hit(l, x, y);
        if (!motion && e->button.button == SDL_BUTTON_LEFT) return activate(l, l->hot, x);
    }
    SDL_Keycode key = frontend_key(e, l->paused);
    if (key == SDLK_AC_BACK) key = SDLK_ESCAPE;
    /* Rebinding pause to a menu control must leave navigation and confirmation usable. */
    if (l->paused && pause_event(l->prefs, e) && key != SDLK_ESCAPE && key != SDLK_RETURN &&
        key != SDLK_KP_ENTER && key != SDLK_SPACE && key != SDLK_TAB && key != SDLK_LEFT &&
        key != SDLK_RIGHT && key != SDLK_UP && key != SDLK_DOWN && key != SDLK_PAGEUP && key != SDLK_PAGEDOWN)
        return PLAY_GAME;
    if (l->editing && e->type == SDL_EVENT_KEY_DOWN && e->key.repeat) key = e->key.key;
    if (key) return handle_key(l, key, e->type == SDL_EVENT_KEY_DOWN ? e->key.mod : 0);
    return STAY;
}

bool launcher(Preferences *prefs, int frames, const char *shot, SDL_Renderer *renderer,
              SessionMenu *session) {
    bool persist = !frames && !shot;
    Launcher l = {.prefs = prefs, .paused = session != NULL, .session = session};
    SDL_Renderer *r = renderer;
    if (!picked) picked = SDL_RegisterEvents(1);
    if (renderer)
        l.window = SDL_GetRenderWindow(r);
    else if (!SDL_CreateWindowAndRenderer(
                 AO_TITLE, 1000, 640, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &l.window, &r)) {
        logw("Launcher: %s", SDL_GetError());
        return false;
    } else {
        window_icon(l.window);
    }
    SDL_SetRenderLogicalPresentation(r, 1000, 640, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    int action = STAY;
    if (!art_init(r)) {
        logw("Launcher graphics: %s", SDL_GetError());
        action = CLOSE;
    }
    if (!session)
        choose(&l, prefs->path);
    else {
        SaveSource cart = session->world ? save_source(session->world->assets) : SAVE_PC;
        for (int i = 0; i < SAVE_SLOTS; i++)
            l.slots[i] = save_info(cart, i + 1);
        l.slot = SDL_max(1, save_latest(cart));
    }
    switch_tab(&l, prefs->practice.openDebug ? DEBUG_PAGE : session && !session->openPause ? SETTINGS : GAME);
    prefs->practice.openDebug = false;
    while (action == STAY) {
        SDL_Event e;
        while (action == STAY && SDL_PollEvent(&e))
            action = event(&l, r, &e);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        draw(&l);
        if (action == STAY && frames && --frames == 0) action = CLOSE;
        if (shot && action != STAY) {
            SDL_Surface *s = SDL_RenderReadPixels(r, NULL);
            if (!s || !SDL_SaveBMP(s, shot)) logw("Launcher capture: %s", SDL_GetError());
            if (s) SDL_DestroySurface(s);
        }
        SDL_RenderPresent(r);
        if (!action) SDL_Delay(16);
    }
    stop_edit(&l);
    close_browser(&l);
    remember(&l, persist);
    art_free();
    if (!renderer) {
        SDL_DestroyRenderer(r);
        SDL_DestroyWindow(l.window);
    }
    return action == PLAY_GAME;
}

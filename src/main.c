/*
 * asterix — native reimplementation of Asterix & Obelix (1996, East Point /
 * Infogrames). SDL front-end for the game, campaign screens and viewer.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "assets.h"
#include "version.h"
#include "save.h"
#include "frontend.h"
#include "audio.h"
#include "scale.h"
#include "disc.h"
#include "entity.h"
#include "player.h"
#include "game.h"
#include "entsim.h"
#include "world.h"
#include "view.h"
#include "screens.h"
#include "lbm.h"
#include "level.h"
#include "render.h"

/* DOS timing (OBELIX.EXE): IRQ0 divisor 0x4D58 -> 60.26 Hz; the main loop
 * runs 1.5 logic ticks per timer tick -> 90.4 Hz logic. */
#define PIT_HZ          1193182ull
#define GAME_FRAME_NS   (1000000000ull * 19800ull / PIT_HZ)
#define FREECAM_TICK_NS (1000000000ull / 50)
#define SCREEN_TICK_NS  (1000000000ull / 60)
#define DEFAULT_FB_W    320
#define DEFAULT_FB_H    200

typedef struct {
    const char *dataPath, *pcPath;
    const char *levelName;
    const char *imageName;
    int fbW, fbH;
    int scale;
    bool list, launcher, setCharacter, setScale, setSize;
    bool menu, setBehavior;
    int behavior;
    int filter;
    bool setFilter;
    int character;
    int frames;     /* exit after N frames (0 = run until closed) */
    int camX, camY; /* initial camera override (--cam) */
    bool haveCam;
    int layers;         /* --layers bitmask: 1 DAV, 2 DFD, 4 MAP, 8 sprites */
    int preTicks;       /* --ticks N: advance level animation N frames before starting */
    const char *script; /* --script: scripted input, run before the first frame */
    const char *shot;   /* write a screenshot here before exiting */
} Options;

static void usage(void) {
    puts("usage: asterix [options] [PC.iso | PC.zip | data1.cab | OBELIX.EPF | game dir | "
         "SNES.sfc/.smc/.zip]\n"
         "  --version        print version and exit\n"
         "  --launcher       show the launcher (default without a file)\n"
         "  --filter STYLE   sharp, smooth, scale3x, sprites (F4 to switch)\n"
         "  --behavior MODE  auto (gamepad SNES, keyboard DOS), snes or dos\n"
         "  --pc-data PATH   supply PC support files for native SNES levels\n"
         "  --disc PATH      open a file directly, like dropping it on the executable\n"
         "  F1               pause and open settings during play\n"
         "  --menu           open the title menu (interactive default)\n"
         "  --character NAME obelix (default) or asterix\n"
         "  --level NAME     start directly in this level\n"
         "  --fb WxH         internal framebuffer size (default 320x200; try 356x200 for 16:9)\n"
         "  --scale N        initial window scale (default 3)\n"
         "  --image FILE     show an LBM image (e.g. MAIN.LBM) instead of a level\n"
         "  --list           list known levels and exit\n"
         "  --frames N       exit after N frames (for testing)\n"
         "  --cam X,Y        start camera at X,Y instead of the TET position\n"
         "  --ticks N        advance fog/colour-cycle animation by N frames first\n"
         "  --script S       play: run logic ticks with scripted input first, e.g. R:181,_:271,RJ:10\n"
         "                   (L R U D run=S jump=J attack=A, _ = nothing; count = logic ticks)\n"
         "  --layers MASK    1 = DAV, 2 = DFD, 4 = MAP, 8 = entities (default 15)\n"
         "  --shot FILE.bmp  save a screenshot before exiting\n"
         "\nmenu: arrows/WASD select, Enter/Space confirm, Esc back\n"
         "play: arrows/WASD move, Shift/C run, Space/Z/V jump, X/B punch, F2 free camera\n"
         "F1 settings, F3 debug and level select, PgUp/PgDn skip, hold Backspace to rewind\n"
         "Olympics and bullfight: tap Run repeatedly. Javelin uses Punch on DOS and Jump on SNES.\n"
         "free camera: arrows/WASD move, shift fast, PgDn/PgUp or N/P change level, Home reset camera,\n"
         "      1/2/3 toggle DAV/DFD/MAP, E entities, O draw all DFD above MAP (ignore priority bit),\n"
         "      I integer scaling, F11 fullscreen, F12 screenshot, Esc pause");
}

static bool parse_args(int argc, char **argv, Options *o) {
    memset(o, 0, sizeof *o);
    o->fbW = DEFAULT_FB_W;
    o->fbH = DEFAULT_FB_H;
    o->scale = 3;
    o->layers = 15;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--menu") == 0)
            o->menu = true;
        else if (strcmp(a, "--launcher") == 0)
            o->launcher = true;
        else if (strcmp(a, "--pc-data") == 0 && i + 1 < argc)
            o->pcPath = argv[++i];
        else if (strcmp(a, "--disc") == 0 && i + 1 < argc && !o->dataPath)
            o->dataPath = argv[++i];
        else if (!strcmp(a, "--filter") && i + 1 < argc) {
            const char *style = argv[++i];
            o->setFilter = true;
            if (!SDL_strcasecmp(style, "sharp"))
                o->filter = FILTER_SHARP;
            else if (!SDL_strcasecmp(style, "smooth"))
                o->filter = FILTER_SMOOTH;
            else if (!SDL_strcasecmp(style, "scale3x"))
                o->filter = FILTER_SCALE3X;
            else if (!SDL_strcasecmp(style, "sprites"))
                o->filter = FILTER_SPRITES;
            else
                return false;
        } else if (strcmp(a, "--behavior") == 0 && i + 1 < argc) {
            const char *mode = argv[++i];
            o->setBehavior = true;
            if (!SDL_strcasecmp(mode, "auto"))
                o->behavior = BEHAVIOR_AUTO;
            else if (!SDL_strcasecmp(mode, "snes"))
                o->behavior = BEHAVIOR_SNES;
            else if (!SDL_strcasecmp(mode, "dos") || !SDL_strcasecmp(mode, "pc"))
                o->behavior = BEHAVIOR_DOS;
            else
                return false;
        } else if (strcmp(a, "--character") == 0 && i + 1 < argc) {
            o->setCharacter = true;
            const char *name = argv[++i];
            if (SDL_strcasecmp(name, "asterix") == 0)
                o->character = 1;
            else if (SDL_strcasecmp(name, "obelix") == 0)
                o->character = 0;
            else
                return false;
        } else if (strcmp(a, "--level") == 0 && i + 1 < argc)
            o->levelName = argv[++i];
        else if (strcmp(a, "--image") == 0 && i + 1 < argc)
            o->imageName = argv[++i];
        else if (strcmp(a, "--scale") == 0 && i + 1 < argc) {
            o->setScale = true;
            o->scale = atoi(argv[++i]);
        } else if (strcmp(a, "--fb") == 0 && i + 1 < argc) {
            o->setSize = true;
            if (sscanf(argv[++i], "%dx%d", &o->fbW, &o->fbH) != 2 || o->fbW < 64 || o->fbH < 64) {
                fprintf(stderr, "bad --fb value\n");
                return false;
            }
        } else if (strcmp(a, "--list") == 0)
            o->list = true;
        else if (strcmp(a, "--frames") == 0 && i + 1 < argc)
            o->frames = atoi(argv[++i]);
        else if (strcmp(a, "--layers") == 0 && i + 1 < argc)
            o->layers = atoi(argv[++i]);
        else if (strcmp(a, "--ticks") == 0 && i + 1 < argc)
            o->preTicks = atoi(argv[++i]);
        else if (strcmp(a, "--script") == 0 && i + 1 < argc)
            o->script = argv[++i];
        else if (strcmp(a, "--cam") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%d,%d", &o->camX, &o->camY) != 2) {
                fprintf(stderr, "bad --cam value\n");
                return false;
            }
            o->haveCam = true;
        } else if (strcmp(a, "--shot") == 0 && i + 1 < argc)
            o->shot = argv[++i];
        else if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0)
            return false;
        else if (a[0] == '-') {
            fprintf(stderr, "unknown option %s\n", a);
            return false;
        } else if (o->dataPath)
            return false;
        else
            o->dataPath = a;
    }
    if (o->scale < 1) o->scale = 1;
    if (!o->levelName && !o->script && !o->haveCam && !o->frames) o->menu = true;
    if (!o->levelName) o->levelName = "VILLAGE";
    if (!o->dataPath && !o->list) o->launcher = true;
    return true;
}

static int level_index(const char *name) {
    for (int i = 0; i < LEVEL_COUNT; i++)
        if (SDL_strcasecmp(LEVEL_NAMES[i], name) == 0) return i;
    return -1;
}

typedef struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    Framebuffer fb;
    u32 *rgb, *scaled;
    SDL_Texture *large;
    bool useLarge, spritesOnly, scaledFrame;
    int rewindMeter;
    Uint64 filterUntil;
    int filter;
} Video;

static bool video_init(Video *v, SDL_Renderer *renderer, int fbW, int fbH) {
    memset(v, 0, sizeof *v);
    v->ren = renderer;
    v->win = SDL_GetRenderWindow(renderer);
    SDL_SetRenderLogicalPresentation(v->ren, fbW, fbH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    v->tex = SDL_CreateTexture(v->ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, fbW, fbH);
    if (!v->tex) {
        logw("SDL_CreateTexture: %s", SDL_GetError());
        return false;
    }
    SDL_SetTextureScaleMode(v->tex, SDL_SCALEMODE_NEAREST);
    fb_init(&v->fb, fbW, fbH);
    v->rgb = xcalloc((size_t)fbW * fbH, sizeof(u32));
    return true;
}

static void video_apply(Video *v, Preferences *prefs, bool resize) {
    if (prefs->showFilter) {
        v->filterUntil = SDL_GetTicks() + 1800;
        v->filter = prefs->value[FILTER];
        prefs->showFilter = false;
    }
    display_apply(prefs, v->win, v->ren, v->tex, v->fb.w, v->fb.h, resize);
    v->spritesOnly = prefs->value[FILTER] == FILTER_SPRITES;
    bool enlarge = v->spritesOnly || prefs->value[FILTER] == FILTER_SCALE3X;
    if (enlarge && !v->large) {
        v->large = SDL_CreateTexture(v->ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                     v->fb.w * 3, v->fb.h * 3);
        if (v->large) {
            v->scaled = xcalloc((size_t)v->fb.w * v->fb.h * 9, sizeof(u32));
            SDL_SetTextureScaleMode(v->large, SDL_SCALEMODE_LINEAR);
        } else
            logw("Scale3x unavailable: %s", SDL_GetError());
    }
    v->useLarge = enlarge && v->large;
}

static void video_present(Video *v, const u8 pal[768], bool level) {
    fb_to_xrgb(&v->fb, pal, v->rgb);
    /* Full-screen illustrations have a different palette layout. */
    v->scaledFrame = v->useLarge && (level || !v->spritesOnly);
    SDL_Texture *frame = v->scaledFrame ? v->large : v->tex;
    if (v->scaledFrame) scale3x(v->rgb, v->scaled, v->fb.w, v->fb.h, v->spritesOnly ? v->fb.px : NULL);
    SDL_UpdateTexture(frame, NULL, v->scaledFrame ? v->scaled : v->rgb,
                      v->fb.w * (v->scaledFrame ? 3 : 1) * (int)sizeof(u32));
    SDL_SetRenderDrawColor(v->ren, 0, 0, 0, 255);
    SDL_RenderClear(v->ren);
    SDL_RenderTexture(v->ren, frame, NULL, NULL);
    if (v->rewindMeter) {
        float x = v->fb.w / 2.f - 53, y = v->fb.h - 16;
        SDL_FRect backing = {x, y, 106, 12},
                  bar = {x + 22, y + 5, 80.f * (v->rewindMeter - 1) / HISTORY_COUNT, 2};
        SDL_SetRenderDrawColor(v->ren, 11, 17, 33, 255);
        SDL_RenderFillRect(v->ren, &backing);
        SDL_SetRenderDrawColor(v->ren, 255, 198, 83, 255);
        SDL_RenderFillRect(v->ren, &bar);
        for (int i = 0; i < 2; i++)
            for (int j = -3; j <= 3; j++) {
                SDL_FRect line = {x + 4 + 7 * i + SDL_abs(j), y + 6 + j, 5 - SDL_abs(j), 1};
                SDL_RenderFillRect(v->ren, &line);
            }
    }
    if (SDL_GetTicks() < v->filterUntil) {
        char label[56];
        SDL_snprintf(label, sizeof label, "F4  %d/%d  %s", v->filter + 1, FILTER_COUNT,
                     filter_name(v->filter));
        float w = 8.f * SDL_strlen(label) + 16, x = (v->fb.w - w) / 2.f, y = v->fb.h - 30;
        SDL_FRect r = {x, y, w, 20};
        SDL_SetRenderDrawColor(v->ren, 16, 24, 44, 255);
        SDL_RenderFillRect(v->ren, &r);
        SDL_SetRenderDrawColor(v->ren, 255, 203, 97, 255);
        SDL_RenderDebugText(v->ren, x + 8, y + 6, label);
    }
    SDL_RenderPresent(v->ren);
}

static void video_screenshot(Video *v, const char *explicitPath) {
    static int n = 0;
    char path[1024];
    if (!explicitPath)
        snprintf(path, sizeof path, "screenshot%03d.bmp", n++);
    else
        snprintf(path, sizeof path, "%s", explicitPath);
    int scale = v->scaledFrame ? 3 : 1;
    SDL_Surface *s =
        SDL_CreateSurfaceFrom(v->fb.w * scale, v->fb.h * scale, SDL_PIXELFORMAT_XRGB8888,
                              v->scaledFrame ? v->scaled : v->rgb, v->fb.w * scale * (int)sizeof(u32));
    if (s && SDL_SaveBMP(s, path))
        printf("saved %s\n", path);
    else
        logw("screenshot: %s", SDL_GetError());
    if (s) SDL_DestroySurface(s);
}

static void video_quit(Video *v) {
    free(v->scaled);
    if (v->large) SDL_DestroyTexture(v->large);
    free(v->rgb);
    fb_free(&v->fb);
    if (v->tex) SDL_DestroyTexture(v->tex);
}

static EntityTables g_ent;
static int g_difficulty = 1;
static World g_w; /* the running game (see world.h) */
static bool g_play = true;
static View g_view;

static UiResult menu_key(Screens *s, SDL_Keycode key) {
    switch (key) {
    case SDLK_UP:
    case SDLK_W: return screens_key(s, UI_UP);
    case SDLK_DOWN:
    case SDLK_S: return screens_key(s, UI_DOWN);
    case SDLK_LEFT:
    case SDLK_A: return screens_key(s, UI_LEFT);
    case SDLK_RIGHT:
    case SDLK_D: return screens_key(s, UI_RIGHT);
    case SDLK_ESCAPE: return screens_key(s, UI_BACK);
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
    case SDLK_C:
    case SDLK_V:
    case SDLK_B:
    case SDLK_X:
    case SDLK_Z: return screens_key(s, UI_OK);
    default: return UI_STAY;
    }
}

/* level_main_loop start for game.nextLevel */
static bool start_level(void) {
    if (g_w.game.gameOver) printf("game over\n");
    if (!world_start_level(&g_w)) return false;
    g_w.lvEnt.drawSpawnPlayer = !g_play;
    const Player *p = world_player(&g_w);
    printf("level %s (%d) at %d,%d  lives %d score %d\n", g_w.lv.name, g_w.game.level, p->x >> 16, p->y >> 16,
           p->lives, p->score);
    return true;
}

static void clamp_camera(const Level *lv, const Framebuffer *fb, int *camX, int *camY) {
    int maxX = lv->widthPx - fb->w, maxY = lv->heightPx - fb->h;
    if (maxX < 0) maxX = 0;
    if (maxY < 0) maxY = 0;
    if (*camX < 0) *camX = 0;
    if (*camY < 0) *camY = 0;
    if (*camX > maxX) *camX = maxX;
    if (*camY > maxY) *camY = maxY;
}

/* Start camera as the game computes it from the player spawn (FUN_00411aba). */
static void reset_camera(const Level *lv, const Framebuffer *fb, int *camX, int *camY) {
    if (g_ent.loaded) {
        camera_target(lv, fb->w, fb->h, g_w.lvEnt.spawnX, g_w.lvEnt.spawnY, camX, camY);
        return;
    }
    *camX = lv->scrollX == 0xffff ? 0 : lv->scrollX;
    *camY = lv->scrollY == 0xffff ? 0 : lv->scrollY;
}

static void update_title(Video *v, const Level *lv, int camX, int camY) {
    char t[256];
    if (g_play)
        snprintf(t, sizeof t, "%s", AO_TITLE);
    else
        snprintf(t, sizeof t, AO_TITLE " - %s   cam %d,%d", lv->name, camX, camY);
    if (strcmp(SDL_GetWindowTitle(v->win), t)) SDL_SetWindowTitle(v->win, t);
}

static int run_image_viewer(Video *v, const Assets *a, const char *name, const Options *opt) {
    size_t sz;
    u8 *d = assets_read(a, name, &sz);
    if (!d) die("%s not found", name);
    LbmImage img;
    if (!lbm_parse(d, sz, &img) || !img.pixels) die("%s: cannot decode", name);
    free(d);
    u8 pal[768];
    memcpy(pal, img.cmap, 768);
    printf("%s: %dx%d %s planes=%d comp=%d\n", name, img.width, img.height, img.isPBM ? "PBM" : "ILBM",
           img.numPlanes, img.compression);

    bool running = true;
    int frame = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = false;
            if (e.type == SDL_EVENT_KEY_DOWN) {
                if (e.key.key == SDLK_ESCAPE) running = false;
                if (e.key.key == SDLK_F12) video_screenshot(v, NULL);
            }
        }
        fb_clear(&v->fb, 0);
        render_indexed_image(&v->fb, img.pixels, img.width, img.height);
        video_present(v, pal, false);
        if (opt->frames && ++frame >= opt->frames) running = false;
    }
    if (opt->shot) video_screenshot(v, opt->shot);
    lbm_free(&img);
    return 0;
}

static int run_source(Options opt, Preferences *prefs, bool *quit, SDL_Renderer *renderer, bool resize,
                      bool *home) {
    opt.dataPath = prefs->path;
    int slot = prefs->continueSlot;
    prefs->continueSlot = 0;
    opt.character = prefs->value[HERO];
    if (!opt.setSize && prefs->value[WIDE]) opt.fbW = 356;
    g_difficulty = prefs->value[DIFFICULTY];
    Assets assets;
    if (!assets_open_game(&assets, opt.dataPath, prefs->pc)) {
        if (assets.kind == CART_WRONG_GAME) logw("Wrong game. Use Asterix & Obelix.");
        if (assets.kind == CART_UNSUPPORTED)
            logw("Unsupported cartridge revision. Use the European OBELIX ROM.");
        if (assets.kind == CART_BAD_ZIP) logw("Unsupported or damaged ZIP.");
        assets_close(&assets);
        return 1;
    }
    printf("data: %s (%s%s)\n", opt.dataPath, assets.haveEpf ? "EPF" : "", assets.haveDir ? " +dir" : "");

    BasePalette basePal;
    if (!base_palette_load(&basePal, &assets)) {
        logw("no base palette: need OBELIXW.EXE/OBELIX.EXE or ACTEND.LBM");
        assets_close(&assets);
        return 1;
    }
    printf("base palette: %s\n", basePal.fromExe ? "EXE (exact)" : "ACTEND.LBM (fallback)");

    prefs_path(prefs->pc, assets.rom ? assets.companion : opt.dataPath);
    if (slot) {
        SaveInfo info = save_info(assets.rom != NULL, slot);
        if (info.valid) {
            opt.fbW = info.width;
            opt.fbH = info.height;
        }
    }
    Video video;
    if (!video_init(&video, renderer, opt.fbW, opt.fbH)) {
        video_quit(&video);
        assets_close(&assets);
        *quit = true;
        return 1;
    }

    video_apply(&video, prefs, resize);
    if (opt.imageName) {
        int rc = run_image_viewer(&video, &assets, opt.imageName, &opt);
        video_quit(&video);
        assets_close(&assets);
        return rc;
    }

    int levelIdx = level_index(opt.levelName);
    if (levelIdx < 0) die("unknown level %s (use --list)", opt.levelName);

    if ((!entity_tables_load(&g_ent, &assets) && !opt.haveCam && (opt.layers & 8)) ||
        !world_init_as(&g_w, &assets, &basePal, &g_ent, LEVEL_NAMES[levelIdx], video.fb.w, video.fb.h,
                       g_difficulty, opt.character)) {
        logw("Cannot start %s with this data", opt.levelName);
        world_free(&g_w);
        entity_tables_free(&g_ent);
        video_quit(&video);
        assets_close(&assets);
        return 1;
    }
    Level *lv = &g_w.lv;
    int *camX = &g_w.camX, *camY = &g_w.camY;
    view_load(&g_view, &assets, &g_ent);
    g_play = g_ent.loaded && !opt.haveCam;
    g_w.lvEnt.drawSpawnPlayer = !g_play;
    Practice *practice = &prefs->practice;
    History history = {0};
    combine_input(prefs, 0, 0);
    if (practice->jump >= 0) {
        if (!practice_start(&g_w, practice->jump, g_difficulty, opt.character))
            die("Could not start practice");
        practice->jump = -1;
        opt.menu = false;
    }
    world_player(&g_w)->immortal = practice->enabled[NO_DAMAGE];
    if (slot) {
        if (save_restore(&g_w, slot, &prefs->value[BEHAVIOR])) {
            opt.menu = false;
            g_difficulty = g_w.difficulty;
        } else {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, AO_TITLE,
                                     "This save needs the original game data and a compatible build.",
                                     video.win);
        }
    }
    prefs->waitRelease = true;
    Screens ui;
    screens_init(&ui, &g_w);
    if (opt.menu && g_play) screens_title(&ui);

    ViewLayers flags = {.showBg = (opt.layers & 1) != 0,
                        .showFg = (opt.layers & 2) != 0,
                        .showMap = (opt.layers & 4) != 0,
                        .fgAboveMap = false,
                        .showEntities = (opt.layers & 8) != 0};
    const ViewLayers gameLayers = flags;
    if (opt.haveCam) {
        *camX = opt.camX;
        *camY = opt.camY;
    }
    if (opt.script && g_play) {
        const Player *p = world_player(&g_w);
        const char *sp = opt.script;
        long total = 0;
        /* smoke-test statistics */
        int startLevel = g_w.game.level, startWidth = lv->widthPx, maxX = 0, lost = 0, levelsSeen = 0;
        char seen[256] = "";
        bool finished = false;
        while (*sp && !finished) {
            u16 in = 0;
            for (; *sp && *sp != ':'; sp++) {
                switch (*sp) {
                case 'L': in |= IN_LEFT; break;
                case 'R': in |= IN_RIGHT; break;
                case 'U': in |= IN_UP; break;
                case 'D': in |= IN_DOWN; break;
                case 'S': in |= IN_RUN; break;
                case 'J': in |= IN_JUMP; break;
                case 'A': in |= IN_ATTACK; break;
                default: break;
                }
            }
            if (*sp != ':') break;
            int n = (int)strtol(sp + 1, (char **)&sp, 10);
            for (int k = 0; k < n; k++) {
                int time;
                bool ended = practice_step(&g_w, practice, in, &time);
                total++;
                if (g_w.game.level == startLevel && (p->x >> 16) > maxX) maxX = p->x >> 16;
                if (ended) {
                    if (game_finished(&g_w.game)) {
                        screens_after_level(&ui, &g_w, time);
                        finished = true;
                        break;
                    }
                    if (g_w.game.nextLevel == g_w.game.level)
                        lost++;
                    else if (levelsSeen++ < 8)
                        snprintf(seen + strlen(seen), sizeof seen - strlen(seen), "%s%d", *seen ? "," : "",
                                 g_w.game.nextLevel);
                    if (!start_level()) die("could not load level %d", g_w.game.nextLevel);
                }
            }
            if (*sp == ',') sp++;
        }
        /* A script may stop halfway through a two-tick frame. */
        world_frame_draw(&g_w);
        printf("script: %ld ticks, player %d,%d state %d, camera %d,%d\n", total, p->x >> 16, p->y >> 16,
               p->state, *camX, *camY);
        printf("stats: maxx %d width %d lost %d next %s\n", maxX, startWidth, lost, *seen ? seen : "-");
    }
    clamp_camera(lv, &video.fb, camX, camY);
    update_title(&video, lv, *camX, *camY);

    Audio *audio = opt.frames ? NULL : audio_open(&assets);
    const bool *keys = SDL_GetKeyboardState(NULL);
    Uint64 tickNs = g_play ? GAME_FRAME_NS : FREECAM_TICK_NS;
    Uint64 last = SDL_GetTicksNS();
    Uint64 acc = 0;
    bool running = true;
    int frame = 0;
    u32 tick = 0;
    for (int i = 0; i < opt.preTicks; i++)
        level_tick(lv, tick++);

    while (running) {
        SDL_Event e;
        int levelDelta = 0;
        UiResult action = UI_STAY;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) {
                *quit = true;
                running = false;
            }
            bool pause = ui.screen == PLAY && pause_event(prefs, &e);
            SDL_Keycode key = frontend_key(&e, ui.screen == PLAY);
            if (!pause && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && ui.screen == PLAY && key != SDLK_F3)
                continue;
            if (!key && !pause) continue;
            if (pause || key == SDLK_F1 || key == SDLK_F3) {
                SessionMenu session = {.world = &g_w,
                                       .canSave = g_play && ui.screen == PLAY && !g_w.drawPending,
                                       .openPause = pause};
                int resolution = prefs->value[RESOLUTION], mode = prefs->value[MODE];
                practice->current = g_w.game.level;
                practice->openDebug = key == SDLK_F3;
                audio_pause(audio, true);
                if (!launcher(prefs, 0, NULL, video.ren, &session)) {
                    *quit = true;
                    running = false;
                    break;
                }
                if (session.leave) {
                    *home = true;
                    running = false;
                    break;
                }
                if (session.loaded) {
                    history_reset(&history);
                    ui.character = g_w.game.character;
                    ui.difficulty = g_difficulty = g_w.difficulty;
                    screens_play(&ui);
                    flags = gameLayers;
                    g_play = true;
                    video.rewindMeter = 0;
                    action = UI_STAY;
                }
                prefs->waitRelease = true;
                video_apply(&video, prefs,
                            resolution != prefs->value[RESOLUTION] || mode != prefs->value[MODE]);
                audio_pause(audio, video.rewindMeter != 0);
                last = SDL_GetTicksNS();
                acc = 0;
                if (practice->jump >= 0) break;
                continue;
            }
            if (ui.screen != PLAY && key != SDLK_F4 && key != SDLK_F11 && key != SDLK_F12) {
                if (key == SDLK_RETURN || key == SDLK_SPACE || key == SDLK_KP_ENTER)
                    audio_trigger(audio, SOUND(FX_MENU));
                action = menu_key(&ui, key);
                if (action != UI_STAY) break;
                continue;
            }
            /* Pad face buttons are gameplay input here, never a quit or level shortcut. */
            if (e.type != SDL_EVENT_KEY_DOWN) continue;
            if (g_play && key_bound(prefs, e.key.scancode)) continue;
            /* Keep layer toggles confined to the viewer. Level skips also
             * work in play unless the shortcut has been rebound. */
            if (g_play && key != SDLK_ESCAPE && key != SDLK_F2 && key != SDLK_F4 && key != SDLK_I &&
                key != SDLK_F11 && key != SDLK_F12 && key != SDLK_N && key != SDLK_P && key != SDLK_PAGEUP &&
                key != SDLK_PAGEDOWN)
                continue;
            switch (key) {
            case SDLK_ESCAPE: running = false; break;
            case SDLK_PAGEDOWN:
            case SDLK_N: levelDelta = 1; break;
            case SDLK_PAGEUP:
            case SDLK_P: levelDelta = -1; break;
            case SDLK_HOME: reset_camera(lv, &video.fb, camX, camY); break;
            case SDLK_1: flags.showBg = !flags.showBg; break;
            case SDLK_2: flags.showFg = !flags.showFg; break;
            case SDLK_3: flags.showMap = !flags.showMap; break;
            case SDLK_O: flags.fgAboveMap = !flags.fgAboveMap; break;
            case SDLK_E: flags.showEntities = !flags.showEntities; break;
            case SDLK_F2:
                g_play = !g_play && g_ent.loaded;
                if (g_play) flags = gameLayers;
                g_w.lvEnt.drawSpawnPlayer = !g_play;
                break;
            case SDLK_F4:
                cycle_filter(prefs);
                video_apply(&video, prefs, false);
                break;
            case SDLK_I:
                prefs->value[SCALING] ^= 1;
                video_apply(&video, prefs, false);
                break;
            case SDLK_F11:
                prefs->value[MODE] ^= 1;
                SDL_SetWindowFullscreen(video.win, prefs->value[MODE] != 0);
                break;
            case SDLK_F12: video_screenshot(&video, NULL); break;
            default: break;
            }
        }

        if (!running) break;
        if (levelDelta) {
            int idx = practice_index(g_w.game.level);
            practice->jump = practice_levels[(idx + levelDelta + PRACTICE_COUNT) % PRACTICE_COUNT];
        }
        if (practice->jump >= 0) {
            history_reset(&history);
            g_difficulty = ui.difficulty;
            if (!practice_start(&g_w, practice->jump, g_difficulty, ui.character))
                die("Could not load level");
            practice->jump = -1;
            prefs->waitRelease = true;
            screens_play(&ui);
            g_play = true;
            flags = gameLayers;
            acc = GAME_FRAME_NS;
            last = SDL_GetTicksNS();
        }
        bool rewinding =
            g_play && frontend_rewind(prefs) &&
            (ui.screen == PLAY || ((ui.screen == GAME_OVER || ui.screen == TIME_UP) && history.count));
        if (rewinding) {
            if (!video.rewindMeter) {
                audio_pause(audio, true);
                acc = SCREEN_TICK_NS;
            }
            Uint64 now = SDL_GetTicksNS();
            acc += now - last;
            last = now;
            while (acc >= SCREEN_TICK_NS) {
                acc -= SCREEN_TICK_NS;
                if (history_back(&history, &g_w) && ui.screen != PLAY) screens_play(&ui);
            }
            video.rewindMeter = history.count + 1;
            view_render(&g_view, &video.fb, &g_w, &flags, true, g_difficulty);
            video_present(&video, lv->palette, true);
            SDL_Delay(1);
            continue;
        }
        if (video.rewindMeter) {
            video.rewindMeter = 0;
            audio_pause(audio, false);
            acc = 0;
            last = SDL_GetTicksNS();
        }

        if (ui.screen != PLAY) {
            Uint64 now = SDL_GetTicksNS();
            acc += now - last;
            last = now;
            while (acc >= SCREEN_TICK_NS && action == UI_STAY) {
                acc -= SCREEN_TICK_NS;
                action = screens_tick(&ui);
            }
            if (action == UI_STAY) {
                audio_update(audio, prefs, ui.screen, g_w.game.level);
                screens_render(&ui, &video.fb);
                video_present(&video, ui.palette, false);
                if (opt.frames && ++frame >= opt.frames) running = false;
                continue;
            }
        }
        if (action == UI_QUIT) break;
        if (action == UI_START || action == UI_RESUME) {
            if (action == UI_START) {
                history_reset(&history);
                world_free(&g_w);
                g_difficulty = ui.difficulty;
                if (!world_init_as(&g_w, &assets, &basePal, &g_ent, level_exe_name(ui.startLevel), video.fb.w,
                                   video.fb.h, g_difficulty, ui.character))
                    die("could not start game");
                world_player(&g_w)->immortal = practice->enabled[NO_DAMAGE];
            } else if (!start_level())
                die("could not load level %d", g_w.game.nextLevel);
            last = SDL_GetTicksNS();
            acc = GAME_FRAME_NS;
        }
        Uint64 now = SDL_GetTicksNS();
        acc += now - last;
        last = now;
        if (acc > tickNs * 10) acc = tickNs * 10;
        tickNs = g_play ? GAME_FRAME_NS : FREECAM_TICK_NS;
        if (g_play && practice->enabled[SLOW_MOTION]) tickNs *= 2;
        u16 in = frontend_buttons(prefs);
        bool ended = false;
        int time = 0;
        while (acc >= tickNs) {
            acc -= tickNs;
            if (g_play) {
                do {
                    ended = practice_step(&g_w, practice, in, &time);
                    audio_trigger(audio, g_w.player.sounds | g_w.ast.sounds);
                } while (g_w.drawPending);
                if (!ended && !opt.frames) history_record(&history, &g_w);
                if (ended) break;
            } else {
                int step = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) ? 8 : 2;
                if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) *camX -= step;
                if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) *camX += step;
                if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) *camY -= step;
                if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) *camY += step;
                clamp_camera(lv, &video.fb, camX, camY);
            }
            if (!g_play && !opt.frames) level_tick(lv, tick++);
        }

        audio_update(audio, prefs, ui.screen, g_w.game.level);
        view_render(&g_view, &video.fb, &g_w, &flags, g_play, g_difficulty);
        video_present(&video, lv->palette, true);
        if (ended) {
            if (!screens_after_level(&ui, &g_w, time)) {
                if (!start_level()) die("could not load level %d", g_w.game.nextLevel);
            }
            acc = 0;
            last = SDL_GetTicksNS();
        }
        update_title(&video, lv, *camX, *camY);
        if (opt.frames && ++frame >= opt.frames) running = false;
    }
    if (opt.shot) video_screenshot(&video, opt.shot);

    history_reset(&history);
    audio_close(audio);
    screens_free(&ui);
    world_free(&g_w);
    view_free(&g_view);
    entity_tables_free(&g_ent);
    video_quit(&video);
    assets_close(&assets);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts(AO_TITLE);
        return 0;
    }
    Options opt;
    if (!parse_args(argc, argv, &opt)) {
        usage();
        return 2;
    }
    if (opt.list) {
        for (int i = 0; i < LEVEL_COUNT; i++) {
            const char *p = level_tileset_parent(LEVEL_NAMES[i]);
            printf("%-10s%s%s\n", LEVEL_NAMES[i], p ? "  tiles: " : "", p ? p : "");
        }
        if (!opt.dataPath) return 0;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        logw("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    if (!opt.frames && SDL_InitSubSystem(SDL_INIT_GAMEPAD)) pad_connect();
    Preferences prefs;
    /* Recorded runs, screenshots and tools must not inherit user settings. */
    bool automated = opt.frames || opt.script || opt.haveCam || opt.imageName;
    prefs_load(&prefs, automated);
    if (opt.setFilter) prefs.value[FILTER] = opt.filter;
    if (opt.setBehavior) prefs.value[BEHAVIOR] = opt.behavior;
    if (opt.setCharacter) prefs.value[HERO] = opt.character;

    if ((opt.dataPath && !prefs_path(prefs.path, opt.dataPath)) ||
        (opt.pcPath && !prefs_path(prefs.pc, opt.pcPath))) {
        logw("Path is too long");
        SDL_Quit();
        return 1;
    }
    int result = 0;
    bool quit = false;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    int zoom = SDL_min(opt.scale, 32);
    int width = opt.launcher ? 1000 : opt.fbW * zoom, height = opt.launcher ? 640 : opt.fbH * zoom;
    if (!SDL_CreateWindowAndRenderer(AO_TITLE, width, height,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window,
                                     &renderer)) {
        logw("Window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (!opt.setScale) window_resolution(window, prefs.value[RESOLUTION]);
    do {
        bool home = false;
        int previous = prefs.value[RESOLUTION];
        if (opt.launcher) {
            SDL_SetWindowTitle(window, AO_TITLE);
            if (!launcher(&prefs, opt.frames, opt.shot, renderer, NULL)) break;
        }
        result = run_source(opt, &prefs, &quit, renderer, previous != prefs.value[RESOLUTION], &home);
        if (home) {
            opt.launcher = true;
            opt.menu = true;
            opt.haveCam = false;
            opt.levelName = "VILLAGE";
        }
        /* Also keep hotkey changes when the game window closes directly. */
        if (!result && !automated) prefs_save(&prefs);
        if (result && !automated && strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
            opt.launcher = true;
        }
    } while (opt.launcher && !quit && !automated);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    pad_close();
    SDL_Quit();
    return result;
}

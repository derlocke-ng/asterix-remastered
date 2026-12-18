/* Exercise the campaign boundaries without a window or a copy of DOSBox.
 * Supply a path to the PC data or a cartridge, optionally a directory for BMPs. */
#include "screens.h"
#include "view.h"
#include "routes.h"
#include "practice.h"

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) die("campaign.c:%d: %s", __LINE__, #expr);                                              \
    } while (0)

static World w;
static Screens ui;
static EntityTables tables;
static View view;
static Framebuffer fb;
static const char *output;
static int character;

static void save(const char *name, const u8 *palette) {
    if (!output) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s%s.bmp", output, character ? "a-" : "", name);
    CHECK(fb_save_bmp(&fb, palette, path));
}

static void page(Screen expected, const char *name, int age) {
    CHECK(ui.screen == expected);
    for (int i = 0; i < age; i++)
        CHECK(screens_tick(&ui) == UI_STAY);
    screens_render(&ui, &fb);
    int pixels = 0;
    for (int i = 0; i < fb.w * fb.h; i++)
        pixels += fb.px[i] != 0;
    CHECK(pixels > 100);
    save(name, ui.palette);
}

static void next_page(void) {
    CHECK(screens_key(&ui, UI_OK) == UI_STAY);
}

static bool step(u16 keys, int *time) {
    bool ended;
    do {
        ended = world_step(&w, keys, time);
    } while (w.drawPending);
    return ended;
}

/* New game or a focused test. The playthrough starts only once. */
static void start(const char *level) {
    world_free(&w);
    CHECK(world_init_as(&w, ui.assets, ui.base, &tables, level, 320, 200, ui.difficulty, ui.character));
    CHECK(!world_player(&w)->immortal && world_player(&w)->character == character);
}

static void snapshot(const char *name) {
    ViewLayers layers = {.showBg = true, .showFg = true, .showMap = true, .showEntities = true};
    view_render(&view, &fb, &w, &layers, true, w.difficulty);
    save(name, w.lv.palette);
}

/* Fixed controller inputs for VILLAGE and CROSSING on Medium. One
 * character holds the buttons for 12 DOS frames, stopping on level exit.
 * r = run right, j/p/b add jump/punch/both. Capitals omit movement.
 * Stage changes and menu time never consume inputs from the next route. */
static const char *const routes[2][2] = {
    {
        /* Obelix */
        "rrrrrrrrrrrrrrrrprpbrrprrrrprpjrrrrrrrrrprrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr"
        "rrrrrrrrrrrrrrrrrrrr",
        "rrrrrrrrr_pjrPPjrrrrrrrrrrrrrrrrrrrrjrrrjrrrrrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrrr"
        "rrrrrrrrrrrrrrjrrjrrrrrrrrrrrrrrrrrrrrrrrrjrrrjrrrrrrrrrrrrrrrrrrrrrrrrjppjrrrrr"
        "rrrrrrrrrrrrrrrrrrrrrr_rrrjjrrpbrrprrrrrrrrrrrrrrrrpbrrrrrrrrrrrrrrrrrrrrrrjrrrr"
        "rrrrrrrrrrrrrrrrrrrjrrrrjrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrjrrrrrrr_rjrjrrrpbrrpr"
        "rrrrrrrjprr_prpbrrprrrrrrrjrrprrpppppprrpppppprrpppppprrjrrrrrrrrrrrrrrrjrrrjrrr"
        "rrrrrrrjrrrrrrrrjrrrrrrrrrrrrrrrrrrjppjrrrrrrrrrrrrrrrrrjrrrrrrjrrrjrrrrrrrrrrrr"
        "jrrrjrrrrrrrr_rrrrrrr",
    },
    {
        /* Asterix */
        "rrrrrrrrrrrrrrrrrpbprrrrrrrrrrrrrrrrrrrrrpbpprrpbpprrrrpbprrrrrprrrrrrrrrrrrrrrr"
        "rrrrrpbppprrrrrrrrr",
        "rrrrrrrrrrr_JPppjrrrrrrrrrrrrrrrrrrrrrrrjrrjrrrrrrrrrjrrrrrrjrrrrrrrrrrrrrrrrrrr"
        "rrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrjrrrrrrrjrrrrrrrrrrrrrrrrrrrjrrrrrrrr"
        "jrrrrrrrrrrrrrrrrrrrrrr_rjrjrrrrjrrrrrrrrrrrrrrrrrrpbpppprrrrrrrrrrrrrrrjrrrrrrr"
        "rrrrrrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr_rrrj_jrr__rpbpppr"
        "_pbpprrrrrjpr_prpbpprprrrrr_pbprprpppprrpppppprrpppppprrpjrrrrrrrrrrrrrrrrjrrrrr"
        "rrjrrrrrjrrrrrrrjrrrrrrrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrrrrrrrrrrjrrrrrrrjrrrrrr"
        "rjrrrjrrrrrrrrrrrrrrrr",
    },
};

static u16 route_button(char c) {
    const u16 r = IN_RUN | IN_RIGHT, l = IN_RUN | IN_LEFT;
    switch (c) {
    case 'r': return r;
    case 'j': return r | IN_JUMP;
    case 'p': return r | IN_ATTACK;
    case 'b': return r | IN_JUMP | IN_ATTACK;
    case 'l': return l;
    case 'k': return l | IN_JUMP;
    case 'm': return l | IN_ATTACK;
    case 'n': return l | IN_JUMP | IN_ATTACK;
    case '_': return 0;
    case 'J': return IN_JUMP;
    case 'P': return IN_ATTACK;
    case 'B': return IN_JUMP | IN_ATTACK;
    case 'u': return IN_RUN | IN_UP;
    case 'U': return r | IN_UP;
    case 'V': return l | IN_UP;
    case 'x': return IN_RUN | IN_DOWN;
    case 'X': return r | IN_DOWN;
    case 'd': return l | IN_DOWN;
    case 'a': return IN_LEFT;
    case 'e': return IN_RIGHT;
    case 't': return IN_DOWN | IN_JUMP;
    default: die("Unknown button %c", c); return 0;
    }
}

static u16 route_keys(int level, int frame) {
    const char *route = routes[character][level];
    CHECK(frame / 12 < (int)strlen(route));
    return route_button(route[frame / 12]);
}

static void pc_opening(void) {
    u32 stories[6];
    for (int lang = 0; lang < 6; lang++) {
        screens_startup(&ui);
        for (int i = 0; i < 528; i++) CHECK(screens_tick(&ui) == UI_STAY);
        CHECK(ui.screen == PC_PUBLISHER && !ui.age);
        for (int i = 0; i < 534; i++) CHECK(screens_tick(&ui) == UI_STAY);
        CHECK(ui.screen == PC_LANGUAGE && !ui.age);
        screens_key(&ui, lang < 3 ? UI_LEFT : UI_RIGHT);
        for (int i = 0; i < 3 && ui.language != lang; i++) screens_key(&ui, UI_DOWN);
        CHECK(ui.language == lang);
        next_page();
        CHECK(ui.screen == PC_LANGUAGE && ui.flagConfirmed);
        for (int i = 0; i < 86; i++) screens_tick(&ui);
        CHECK(ui.screen == PC_STORY && !ui.age);
        for (int i = 0; i < 700; i++) screens_tick(&ui);
        screens_render(&ui, &fb);
        u32 hash = 0;
        for (int i = 0; i < fb.w * fb.h; i++) hash = hash * 31 + fb.px[i];
        for (int i = 0; i < lang; i++) CHECK(hash != stories[i]);
        stories[lang] = hash;
        int ticks = 700;
        while (ticks < 5000 && ui.screen == PC_STORY) {
            screens_tick(&ui);
            ticks++;
        }
        if (lang == 1) CHECK(ticks == 3572);
        CHECK(ui.screen == PC_CHASE && ui.chase);
        for (int i = 0; i < 2841; i++) {
            CHECK(ui.screen == PC_CHASE);
            if (!(i % 20)) screens_render(&ui, &fb);
            screens_tick(&ui);
        }
        CHECK(ui.screen == TITLE && !ui.chase && ui.animateTitle);
    }
    screens_startup(&ui);
    next_page();
    next_page();
    for (int i = 0; i < 1620; i++) screens_tick(&ui);
    CHECK(ui.screen == PC_STORY && !ui.age);
    CHECK(screens_key(&ui, UI_BACK) == UI_STAY);
    CHECK(ui.screen == PC_CHASE && ui.chase);
    next_page();
    CHECK(ui.screen == TITLE && !ui.chase);
    ui.language = 1;
}

static void pc_cards(void) {
    for (int i = 0; i < PRACTICE_COUNT; i++) {
        int level = practice_levels[i];
        CHECK(practice_start(&w, level, 1, 0));
        CHECK(!step(0, NULL));
        if (w.introState && level != 23) {
            const DrawCmd *left = NULL, *right = NULL;
            for (int j = 0; j < w.draw.n[0]; j++) {
                const DrawCmd *cmd = &w.draw.c[0][j];
                if (cmd->bank != 0x2e || cmd->frame >= 10) continue;
                if (!left || cmd->x < left->x) {
                    right = left;
                    left = cmd;
                } else right = cmd;
            }
            CHECK(left && (right ? 10 * left->frame + right->frame : left->frame) == level);
        } else {
            /* Isolate the temporary HUD text from the level and its timer. */
            fb_clear(&fb, 0);
            hud_draw(&fb, &view.hud, &w);
            u8 row[320 * 8];
            memcpy(row, fb.px + 27 * fb.w, sizeof row);
            w.levelTick = 121;
            fb_clear(&fb, 0);
            hud_draw(&fb, &view.hud, &w);
            CHECK(memcmp(row, fb.px + 27 * fb.w, sizeof row));
        }
    }
}

static void village(void) {
    screens_startup(&ui);
    if (rom_only(ui.assets)) {
        page(ROM_LEGAL, "copyright", 30);
        next_page();
        page(ROM_PUBLISHER, "publisher", 30);
        next_page();
        if (ui.language == 0) screens_key(&ui, UI_DOWN);
        page(ROM_LANGUAGE, "language", 30);
        next_page();
        page(ROM_STORY, "opening", 900);
        next_page();
        page(ROM_CHASE, "chase", 2160);
        next_page();
    } else {
        page(PC_LEGAL, "copyright", 30);
        next_page();
        page(PC_PUBLISHER, "publisher", 30);
        next_page();
        page(PC_LANGUAGE, "language", 65);
        next_page();
        next_page(); /* Skip the confirmation fade. */
        page(PC_STORY, "opening", 690);
        next_page();
        page(PC_CHASE, "chase", 1170);
        next_page();
    }
    page(TITLE, "title", 60);
    next_page();
    if (ui.character != character) screens_key(&ui, UI_RIGHT);
    page(CHARACTER, "character", 30);
    CHECK(screens_key(&ui, UI_OK) == UI_START && ui.startLevel == 0);
    start(level_exe_name(ui.startLevel));
    Player *p = world_player(&w);
    int tick = 0;
    for (; tick < 5000; tick++) {
        if (tick == 30) snapshot("village");
        u16 keys = route_keys(0, tick);
        int score = p->score, time;
        if (!step(keys, &time)) continue;
        CHECK(w.game.nextLevel == 1 && time > 0);
        CHECK(p->score == score + time * 50);
        CHECK(screens_after_level(&ui, &w, time));
        page(TALLY, "tally", 45);
        if (rom_only(ui.assets)) page(TALLY, "counting", 85);
        next_page();
        page(INTRO, "intro1", 60);
        next_page();
        page(INTRO, "intro2", 15);
        CHECK(screens_key(&ui, UI_OK) == UI_RESUME);
        CHECK(p->score == score + time * 50);
        CHECK(world_start_level(&w) && w.game.level == 1);
        break;
    }
    CHECK(tick < 5000 && w.introState);
    CHECK(world_player(&w) == p && !p->absent && p->character == character);
    bool boarded = false;
    for (int frame = 0;; frame++) {
        int time;
        if (step(route_keys(1, frame), &time)) {
            CHECK(boarded && w.game.nextLevel == 21 && p->lives == 3);
            CHECK(!screens_after_level(&ui, &w, time));
            CHECK(world_start_level(&w) && w.game.level == 21);
            break;
        }
        if (!boarded && w.sim.camMode == 1 && p->anim.bank == (character ? 0xc2 : 0x2c)) {
            snapshot("crossing");
            boarded = true;
        }
    }
    CHECK(!w.introState);
}

static void passwords(void) {
    int interval = rom_only(ui.assets) ? 4 : 2;
    for (int level = interval; level <= 18; level += interval) {
        Game *g = &w.game;
        g->endKind = 0;
        g->level = g->returnLevel = level;
        CHECK(screens_after_level(&ui, &w, 0));
        if (level % 4 == 0) page(SOUVENIR, "souvenir", 50);
        next_page();
        page(PASSWORD_CARD, "card", 20);
        u8 faces[4];
        memcpy(faces, ui.faces, sizeof faces);
        screens_title(&ui);
        screens_key(&ui, UI_DOWN);
        next_page();
        next_page();
        CHECK(ui.invalid);
        for (int k = 0; k < 4; k++) {
            for (int j = 0; j < 6 && ui.faces[k] != faces[k]; j++)
                screens_key(&ui, UI_UP);
            screens_key(&ui, UI_RIGHT);
        }
        page(PASSWORD_ENTRY, "entry", 1);
        next_page();
        CHECK(ui.screen == CHARACTER);
        CHECK(screens_key(&ui, UI_OK) == UI_START && ui.startLevel == level + 1);
        start(level_exe_name(ui.startLevel));
        CHECK(w.game.level == level + 1);
    }
}

static void bonus(void) {
    start("BONUS43");
    /* Walk into the first pit after the timer reaches 23. Bonus exits
     * keep the life and credit the remaining time before PALACE. */
    for (int i = 0; i < 1000; i++) {
        int time;
        if (!step(w.levelTick >= 720 ? IN_RIGHT : 0, &time)) continue;
        const Player *p = world_player(&w);
        CHECK(p->lives == 3 && p->score == 50 * time && w.game.nextLevel == 16);
        CHECK(screens_after_level(&ui, &w, time));
        page(TALLY, "bonus43", 130);
        CHECK(ui.bonus && ui.percent == 0);
        CHECK(screens_key(&ui, UI_OK) == UI_RESUME && world_start_level(&w));
        CHECK(!p->absent && p->character == character);
        return;
    }
    die("Bonus exit stalled");
}

static void rugby(void) {
    CHECK(w.game.level == 4);
    Rugby *r = &w.game.rugby;
    bool meter = false;
    for (int i = 0; i < 16000; i++) {
        const Player *carrier = w.player.rugbyBall == 1 ? &w.player : &w.ast;
        u16 keys = IN_RIGHT | IN_RUN;
        /* Pass back before the next tackle. Hold for the conversion. */
        for (int j = 0; j < ENT_SLOTS; j++) {
            const Entity *e = &w.sim.e[j];
            int d = e->x - (carrier->x >> 16);
            if (e->type == 192 && d > 0 && d < 118 && carrier->rugbyBall == 1) keys |= IN_ATTACK;
        }
        if (r->phase == 3 || (r->phase == 4 && (r->power >> 16) < 37)) keys |= IN_ATTACK;
        int time;
        if (step(keys, &time)) {
            CHECK(meter && r->score >= 9 && !w.game.gameOver && w.game.nextLevel == 5);
            CHECK(screens_after_level(&ui, &w, time));
            page(SOUVENIR, "rugby", 60);
            next_page();
            CHECK(ui.screen == PASSWORD_CARD);
            next_page();
            CHECK(ui.screen == INTRO);
            next_page();
            CHECK(screens_key(&ui, UI_OK) == UI_RESUME);
            CHECK(world_start_level(&w) && w.game.level == 5);
            CHECK(w.introState);
            return;
        }
        if (!meter && r->phase == 4 && r->kickShown >= 24) {
            snapshot("conversion");
            meter = true;
        }
    }
    die("Rugby stalled");
}

static void stadium(void) {
    CHECK(w.game.level == 12);
    Olympics *o = &w.game.oly;
    Player *p = world_player(&w);
    static const char *const names[] = {"running",         "try",     "results", "hurdles",   "hurdles-try",
                                        "hurdles-results", "javelin", "throw",   "distances", "final",
                                        "podium"};
    int tries[3] = {0}, seen = 0, cleared = 0;
    for (int frame = 0; frame < 14000; frame++) {
        int level = w.game.level, x = p->x >> 16, stage = o->stage;
        u16 keys = frame % 6 < 3 ? IN_RUN : 0;
        if (level == 12) keys = w.levelTick % 12 < 6 ? IN_JUMP : 0;
        if (level == 26 && x > 440 && (x - 440) % 256 < 12) keys |= IN_JUMP;
        if (level == 27 && ((x >= 520 && p->state == 1) || (p->state == 6 && p->vy < 0x10000)))
            keys |= IN_ATTACK;
        int time;
        bool ended = step(keys, &time);
        if (level == 26) {
            CHECK(p->state != 5);
            /* Check the actual SEN hurdle positions, including the last one. */
            for (int i = 0; i < ENT_SLOTS; i++) {
                const Entity *e = &w.sim.e[i];
                if (e->type != 56) continue;
                CHECK(e->state != 2);
                if (x < e->x && (p->x >> 16) >= e->x) {
                    CHECK(p->state == 4 && (p->y >> 16) + 4 < e->y);
                    cleared++;
                }
            }
        }
        if (level == 12 && !(seen & (1 << stage))) {
            CHECK(stage >= 0 && stage <= 10 && w.draw.n[0] > 0 && !w.introState);
            snapshot(names[stage]);
            seen |= 1 << stage;
        }
        if (!ended) continue;
        if (level != 12) {
            CHECK(level >= 25 && level <= 27 && w.game.nextLevel == 12);
            CHECK(++tries[level - 25] == o->attempts);
            if (level == 26) {
                CHECK(cleared == 8);
                cleared = 0;
            }
        }
        if (w.game.nextLevel == 13) {
            CHECK(seen == 0x7ff && o->points[OLY_PLAYER] == 9);
            for (int j = 0; j < 3; j++)
                CHECK(tries[j] == 3);
            CHECK(screens_after_level(&ui, &w, time));
            page(SOUVENIR, "laurels", 80);
            next_page();
            CHECK(ui.screen == PASSWORD_CARD);
            next_page();
            page(INTRO, "egypt", 80);
            next_page();
            CHECK(screens_key(&ui, UI_OK) == UI_RESUME);
            CHECK(world_start_level(&w) && w.game.level == 13);
            return;
        }
        CHECK(!screens_after_level(&ui, &w, time));
        CHECK(world_start_level(&w));
    }
    die("Olympics stalled");
}

static void ending(void) {
    CHECK(w.game.level == 20);
    int lastImpact = 0, time = 0, impacts = 0;
    bool stunned = false;
    for (int frame = 0; frame < 4000; frame++) {
        bool left = w.game.oly.bullSide != 0;
        for (int j = 0; j < ENT_SLOTS; j++) {
            const Entity *bull = &w.sim.e[j];
            if (bull->type != 141) continue;
            if (bull->state == 1 && !stunned) impacts++;
            stunned = bull->state == 1;
            /* Turn around as the bull hits the wall. */
            left = bull->state == 1 ? !bull->mirror : bull->mirror;
            if (bull->state == 4 && !lastImpact) {
                lastImpact = (int)w.levelTick - (120 - bull->v4c);
                snapshot("bull");
            }
        }
        int x = world_player(&w)->x >> 16;
        u16 keys = left ? IN_LEFT : IN_RIGHT;
        if (frame % 6 < 3) keys |= IN_RUN;
        if (left ? x < 235 : x > 1300) keys |= IN_JUMP;
        if (step(keys, &time)) break;
    }
    CHECK(impacts == (rom_only(ui.assets) ? 3 : 4));
    CHECK(lastImpact && w.levelTick - lastImpact >= 120 && w.levelTick - lastImpact <= 121);
    CHECK(game_finished(&w.game) && !world_start_level(&w));
    CHECK(screens_after_level(&ui, &w, time));
    page(SOUVENIR, "helmet", 60);
    next_page();
    page(CAESAR, "caesar", 60);
    next_page();
    page(CAESAR, "caesar2", 10);
    next_page();
    page(THE_END, "end", 410);
    next_page();
    page(CREDITS, "credits", 620);
    next_page();
    CHECK(ui.screen == TITLE);
}

/* Losing control of a race by missing a jump is as important as winning it. */
static void missed_hurdle(void) {
    start("SAUT");
    Player *p = world_player(&w);
    bool tripped = false;
    for (int f = 0; f < 1600; f++) {
        CHECK(!step(f % 6 < 3 ? IN_RUN : 0, NULL));
        if (p->state == 5 && !tripped) {
            for (int i = 0; i < ENT_SLOTS; i++) {
                const Entity *e = &w.sim.e[i];
                if (e->type == 56 && e->state == 2) tripped = true;
            }
            CHECK(tripped);
            snapshot("trip");
        }
        if (tripped && p->state == 1) return;
    }
    die("Hurdle knockdown or recovery missing");
}

static void playthrough(void) {
    village();
    Player *p = world_player(&w);
    bool sliding = false, jumping = false, pushed = false, launched = false;
    for (size_t i = 0; i < sizeof stages / sizeof *stages; i++) {
        if (w.game.level == 4) rugby();
        if (w.game.level == 12) stadium();
        int level = stages[i].level;
        CHECK(w.game.level == level && ui.screen == PLAY);
        CHECK(w.difficulty == 1 && world_player(&w) == p && !p->absent && !p->immortal);
        const char *seq = stages[i].buttons[character];
        int hold = 12, time = 0;
        bool ended = false;
        while (*seq && !ended) {
            if (*seq == '/') {
                hold = 3;
                seq++;
                continue;
            }
            /* On the cartridge Asterix reaches the Pyrenees ramp a pixel
             * further back after riding the pirate barrel. Walk one beat. */
            char key = *seq;
            if (level == 18 && character == 1 && rom_only(ui.assets) && seq - stages[i].buttons[1] == 75)
                key = 'e';
            seq++;
            u16 buttons = route_button(key);
            for (int f = 0; f < hold && !ended; f++) {
                int objective = w.game.objective;
                ended = step(buttons, &time);
                if (level == 7) {
                    if (p->state == PS_SLIDE && !sliding) {
                        sliding = true;
                        snapshot("snow");
                    }
                    if (p->state == PS_SLIDE_JUMP && !jumping) {
                        jumping = true;
                        snapshot("snow-jump");
                    }
                }
                if (level == 23 && w.game.objective > objective) snapshot("rescue");
                if (level == 24 && !pushed) {
                    for (int j = 0; j < ENT_SLOTS; j++) {
                        const Entity *e = &w.sim.e[j];
                        if (e->type == 50 && e->v4c && e->y == 496 && e->x > 500 && e->x < 600) {
                            pushed = true;
                            snapshot("push");
                            break;
                        }
                    }
                }
                if (level == 16 && p->launched && !launched) {
                    launched = true;
                    snapshot("catapult");
                }
            }
        }
        if (!ended || *seq || w.game.nextLevel != stages[i].next || w.game.gameOver)
            die("%s route %zu: %s (%d,%d), exit %d, expected %d", character ? "Asterix" : "Obelix", i,
                w.lv.name, p->x >> 16, p->y >> 16, w.game.nextLevel, stages[i].next);
        if (level == 7) CHECK(sliding && jumping);
        if (level == 23) CHECK(w.game.objective == 5);
        if (level == 16) CHECK(launched && w.game.objective == 4);
        if (level == 24) {
            if (w.game.nextLevel == 9) {
                CHECK(pushed && w.lv.vaultOpen && w.game.objective == 1);
                CHECK(w.game.vaultBroken == (1u << VAULT_BLOCKS) - 1);
                snapshot("zurix");
            } else
                CHECK(!w.lv.vaultOpen && !w.game.objective);
        }
        if (screens_after_level(&ui, &w, time)) {
            for (int k = 0; k < 5; k++) {
                CHECK(ui.screen == TALLY || ui.screen == SOUVENIR || ui.screen == PASSWORD_CARD ||
                      ui.screen == INTRO);
                page(ui.screen, w.lv.name, 5);
                if (screens_key(&ui, UI_OK) == UI_RESUME) break;
            }
            CHECK(ui.screen == PLAY);
        }
        CHECK(world_start_level(&w));
    }
    ending();
    printf("%s reached the credits on Medium, score %d, lives %d\n", character ? "Asterix" : "Obelix",
           p->score, p->lives);
}

/* Break the dirt, descend the first shaft and climb out of the next. */
static void underground(void) {
    static const char *const path[2][2] = {
        {"rrrrrrrrrrpbrrprjrrrrrrrjrrrrjrrrrrrrrjrrrrrpbrrprppbrppprjrrrrrjrrrrrjrrrpbrrrrrpbrrprjrrrrrrjrrrr"
         "rjrrrrrrrrrjrrrrrrrrrjrrrrrrrrpbrrrrbrrppjraea_xta_ea________J_____x",
         "rrrJrrrrrrpbrrprrrrrpbrrrrrrrrrpJrrrrrrrrrjrrr_rpbrrpr_rrrrrrBllVblVj"},
        {"rrrrrrrrrrpbpprrrrrrpbppprrrrpbpprrrrpbrrpbrrrrrrrpbppprrpbpprrrrrrpbpprrrpbppprrpbpprrrrpbrrrrpbpp"
         "rrrrpbrrrrrrrrpbpprrprrjaalext_ea_ela________J_____x",
         "rrrBrrrrrpbpprrpbprrrrrrrrrrpbpprrrrrrpbpr_pprrrrrrr_r____jlVblVj"}};
    start("GARDEN");
    Player *p = world_player(&w);
    int lives = p->lives;
    for (int i = 0; i < 2; i++) {
        const char *seq = path[character][i];
        bool ended = false;
        while (*seq && !ended) {
            u16 buttons = route_button(*seq++);
            for (int j = 0; j < 12 && !ended; j++)
                ended = step(buttons, NULL);
        }
        CHECK(ended && !*seq && w.game.nextLevel == (i ? 2 : 22));
        CHECK(world_start_level(&w) && p->lives == lives);
        snapshot(i ? "shaft" : "underground");
    }
    CHECK(w.game.trapdoorsGone && (p->x >> 16) == 5496);
}

/* Both routes start at the real spawn. Keep the high bonus block
 * intact until jumping off it to take the star above the treetops. */
static void village_specials(void) {
    static const char *const common[] = {"rrrrrrrrrrnrr_pbrrrrprpjnlrrrrrrbrrrrrpbrr",
                                         "rrrrrpbrprprrrrrrrjrprJrpbprrrrrrrrbrrprrrbprrrrr_xxxt__"};
    static const char *const stars[] = {
        "rrrrrjrrrerrrrrrrrrrjrlrkl__l_Plll___xxxt___lllmarrrjrlrrjrrrrrrrrrpbrrprr_"
        "jrprrrrrrrrrrrrjpbrrrrrjrrrrrrrjrrreekrn_j_rrrJ__aajnnrrr__jrrrrrrj_",
        "rjrrljrrrrrrrrrrrrjrlrkl__lBlll___xxxt___lalllprpbpprrjrrrrrrrrrrpbrpPplrrrrrrrrrrrpbrbpprrrrrrrrjn_"
        "rJ_nnr_Jr_jrrrrrrjr"};
    static const char *const magic[] = {"rrrr_xxxt__rprrrrrrrrrrrrrrrrrpbr", "rrprrrrrrrrrrrrrrpbr"};
    for (int unlock = 0; unlock < 2; unlock++) {
        start("VILLAGE");
        Player *p = world_player(&w);
        const char *parts[] = {common[character], unlock ? stars[character] : magic[character]};
        int score = 0, time = 0;
        bool ended = false, drank = false;
        for (int i = 0; i < 2; i++) {
            for (const char *seq = parts[i]; *seq; seq++) {
                u16 keys = route_button(*seq);
                for (int j = 0; j < 12 && !ended; j++) {
                    int before = p->superPunch, starsBefore = p->stars;
                    ended = step(keys, &time);
                    if (!before && p->superPunch) {
                        CHECK(!unlock && p->superPunch >= 898 && p->superPunch <= 900);
                        CHECK(p->state == PS_POTION && p->score >= 100);
                        snapshot("powerup");
                        score = p->score;
                        drank = true;
                    }
                    if (drank && before) {
                        CHECK(p->hurtTimer & 0x10000);
                        if (before >= 871 && before <= 872) snapshot("magic");
                        if (starsBefore == 5 && p->stars == 6) {
                            CHECK(!(keys & IN_ATTACK));
                            snapshot("automatic");
                        }
                    }
                    if (ended) CHECK(!seq[1] && i == 1);
                }
            }
        }
        if (!unlock) {
            /* The first star after the power-up is reached only holding Run
             * and Right. It has to be awarded by the automatic hit. */
            CHECK(!ended && drank && p->stars == 7 && p->score > score && p->superPunch > 0);
            int remaining = p->superPunch, tick = (int)w.levelTick;
            while (p->superPunch && (int)w.levelTick - tick <= remaining + 2)
                CHECK(!step(0, NULL));
            CHECK(!p->superPunch && (int)w.levelTick - tick >= remaining &&
                  (int)w.levelTick - tick <= remaining + 1);
            continue;
        }
        CHECK(ended && p->stars == 10 && w.game.nextLevel == 29);
        CHECK(screens_after_level(&ui, &w, time) && ui.stars == 10 && !ui.bonus);
        page(TALLY, "ten-stars", 80);
        CHECK(screens_key(&ui, UI_OK) == UI_RESUME);
        CHECK(world_start_level(&w) && w.game.level == 29 && !p->stars);
        int lives = p->lives;
        for (int f = 0; f < 5000; f++) {
            bool done = step(0, &time);
            if (f == 50) snapshot("secret");
            if (done) break;
        }
        CHECK(w.game.nextLevel == 1 && w.game.returnLevel == 0 && p->lives == lives);
        CHECK(screens_after_level(&ui, &w, time) && ui.bonus);
        next_page();
        CHECK(ui.screen == INTRO);
        next_page();
        CHECK(screens_key(&ui, UI_OK) == UI_RESUME && world_start_level(&w) && w.game.level == 1);
    }
}

/* Isolate each exit condition, in addition to the continuous ten-star run.
 * Test the reward threshold and a full collection in every secret room. */
static void secret_rooms(void) {
    unsigned seen = 0;
    for (int level = 0; level < 29; level++) {
        int bonusLevel = tables.bonusLevel[level];
        if (bonusLevel < 0 || level == 3) continue; /* London continues in the Tower. */
        CHECK(bonusLevel >= 29 && bonusLevel < 49 && level_exe_name(bonusLevel));
        start(level_exe_name(level));
        for (int stars = 9; stars <= 10; stars++) {
            Game g = w.game;
            Player p = *world_player(&w);
            g.objective = 5;
            p.stars = stars;
            p.x = level == 21 ? 0 : (w.lv.widthPx - 1) << 16;
            p.y = level == 17 ? 1500 << 16 : 0;
            game_check_exit(&g, &p, w.lv.widthPx);
            CHECK(p.outOfPlay && (g.nextLevel == bonusLevel) == (stars == 10));
        }
        start(level_exe_name(bonusLevel));
        Player *p = world_player(&w);
        for (int i = 0; i < 30; i++)
            CHECK(!step(0, NULL));
        snapshot(w.lv.name);
        CHECK(w.game.collectTotal > 0 && w.game.collectTotal == w.lvEnt.totalCoins + w.lvEnt.totalItems);
        p->items = w.lvEnt.totalItems;
        p->coins = w.lvEnt.totalCoins;
        int time = 0, lives = p->lives, extra = (p->coinBank + p->coins) / 50;
        bool done = false;
        for (int i = 0; i < 200 && !done; i++)
            done = step(0, &time);
        CHECK(done && time > 0 && w.game.nextLevel == bonusLevel - 28 && p->lives == lives + extra);
        CHECK(screens_after_level(&ui, &w, time) && ui.bonus);
        for (int i = 0; i < 6 && ui.screen != PLAY; i++)
            screens_key(&ui, UI_OK);
        CHECK(ui.screen == PLAY);
        CHECK(world_start_level(&w) && !world_player(&w)->absent);
        seen |= 1u << (bonusLevel - 29);
    }
    CHECK(seen == 0xeeeefu); /* No fourth bonus room in any region. */
}

/* A boundary check in pixels. Both heroes use the same reach in the
 * PC executable. Include the half-width of the target and test both sides. */
static void punch_edges(void) {
    start("VILLAGE");
    Player *p = world_player(&w);
    for (int side = -1; side <= 1; side += 2)
        for (int charge = 0; charge < 2; charge++) {
            for (int i = 0; i < ENT_SLOTS; i++)
                w.sim.e[i].type = -1;
            p->facingLeft = side < 0;
            Entity *box = entsim_spawn(&w.sim, &tables, 63, 0, 0);
            CHECK(box);
            box->y = (p->y >> 16) - 32;
            box->x = (p->x >> 16) + side * ((charge ? 52 : 40) + (box->hitW >> 1) + 1);
            CHECK(!p->attack(p->attackCtx, p, charge != 0));
            box->x -= side;
            CHECK(p->attack(p->attackCtx, p, charge != 0));
        }
    /* A bush Roman needs a second quick hit at two HP. A charged hit
     * knocks it out immediately, with either player. */
    for (int charge = 0; charge <= 1; charge++) {
        for (int i = 0; i < ENT_SLOTS; i++)
            w.sim.e[i].type = -1;
        p->facingLeft = false;
        Entity *roman = entsim_spawn(&w.sim, &tables, 25, (p->x >> 16) + 20, p->y >> 16);
        CHECK(roman && roman->hp == 2);
        CHECK(p->attack(p->attackCtx, p, charge != 0));
        CHECK(charge ? roman->hp <= 0 : roman->hp == 1);
    }
}

/* Compare the same motion and pickup geometry on a flat patch. */
static void character_checks(void) {
    start("VILLAGE");
    Player *p = world_player(&w);
    int floor = p->y >> 16, apex = floor;
    for (int i = 0; i < 100; i++) {
        CHECK(!world_step(&w, i == 0 ? IN_JUMP : 0, NULL));
        if ((p->y >> 16) < apex) apex = p->y >> 16;
    }
    CHECK(floor - apex == 60 && (p->y >> 16) == floor);
    p->vx = 0x20000;
    p->skidCounter = 15;
    player_set_state(p, PS_SKID);
    player_tick(p, &w.lv, w.camX, w.camY, 320);
    CHECK(p->vx == (character ? 0x2000 : 0x8000));

    /* Spawn loose pickups at the vertical contact boundary, then repeat
     * one pixel closer. Asterix must get closer than Obelix. */
    start("VILLAGE");
    p = world_player(&w);
    int x = p->x >> 16, y = (p->y >> 16) - 16;
    Entity *coin = entsim_spawn(&w.sim, &tables, 68, x, y - (character ? 17 : 31));
    CHECK(coin && !step(0, NULL) && !p->coins);
    coin->y++;
    CHECK(!step(0, NULL) && p->coins == 1 && p->score == 100);
    p->health = 19;
    CHECK(entsim_spawn(&w.sim, &tables, 69, x, y));
    CHECK(!step(0, NULL) && p->health == 34);
    CHECK(entsim_spawn(&w.sim, &tables, 69, x, y));
    CHECK(!step(0, NULL) && p->health == 40);
    int lives = p->lives;
    CHECK(entsim_spawn(&w.sim, &tables, 64, x, y));
    CHECK(!step(0, NULL) && p->lives == lives + 1 && p->items == 3);
    p->coinBank = 49;
    w.game.endKind = 0;
    w.game.returnLevel = 0;
    game_level_ended(&w.game, p);
    CHECK(p->lives == lives + 2 && !p->coinBank);
}

static void losses(void) {
    start("VILLAGE");
    Player *p = world_player(&w);
    p->lives = 1;
    w.timer = 1;
    CHECK(step(0, NULL));
    CHECK(screens_after_level(&ui, &w, 0));
    page(TIME_UP, "time", 240);
    CHECK(screens_key(&ui, UI_OK) == UI_RESUME);
    CHECK(world_start_level(&w) && p->lives == 0 && !p->absent);
    w.timer = 1;
    CHECK(step(0, NULL));
    CHECK(screens_after_level(&ui, &w, 0));
    if (rom_only(ui.assets)) {
        page(TIME_UP, "last-time", 600);
        next_page();
        page(GAME_OVER, "over", 600);
        next_page();
        CHECK(ui.screen == ROM_LEGAL);
        start("VILLAGE");
        p = world_player(&w);
        p->lives = 0;
        p->score = 12345;
        game_player_lost(&w.game, p);
        CHECK(screens_after_level(&ui, &w, 0));
        page(GAME_OVER, "lost", 240);
        CHECK(ui.score == 12345);
        next_page();
        CHECK(ui.screen == ROM_LEGAL);
        return;
    }
    page(GAME_OVER, "over", 240);
    next_page();
    CHECK(ui.screen == CREDITS);
    next_page();
    CHECK(ui.screen == TITLE);
}

int main(int argc, char **argv) {
    if (argc < 2) die("usage: campaign <game data> [output dir]");
    if (argc > 2) output = argv[2];
    Assets a;
    BasePalette bp;
    CHECK(assets_open(&a, argv[1]));
    CHECK(base_palette_load(&bp, &a));
    CHECK(entity_tables_load(&tables, &a));
    CHECK(world_init(&w, &a, &bp, &tables, "VILLAGE", 320, 200, 1));
    CHECK(view_load(&view, &a, &tables));
    screens_init(&ui, &w);
    fb_init(&fb, 320, 200);
    if (!rom_only(&a)) {
        pc_opening();
        pc_cards();
    }
    for (character = 0; character <= 1; character++) {
        playthrough();
        passwords();
        bonus();
        missed_hurdle();
        punch_edges();
        character_checks();
        village_specials();
        secret_rooms();
        underground();
        /* Debug level changes must cancel the previous level's card. */
        start("ROAD");
        CHECK(w.introState);
        w.game.nextLevel = 12;
        CHECK(world_start_level(&w) && !w.introState && !w.introTimer);
        losses();
    }
    fb_free(&fb);
    screens_free(&ui);
    view_free(&view);
    world_free(&w);
    entity_tables_free(&tables);
    assets_close(&a);
    puts("Campaign checks passed");
    return 0;
}

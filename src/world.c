#include "world.h"
#include "lbm.h"

#include <string.h>

static bool load_level(World *w, const char *name) {
    Level nl;
    if (w->loaded) memcpy(w->dac.pal6, w->lv.pal6, sizeof w->dac.pal6); /* (as the colour cycles left it) */
    if (!name || !(w->ent->local ? crossplay_level(&nl, w->assets, name, &w->dac)
                                 : level_load(&nl, w->assets, name, &w->dac))) {
        logw("cannot load level %s", name ? name : "?");
        return false;
    }
    if (w->loaded) {
        level_free(&w->lv);
        level_entities_free(&w->lvEnt);
        entsim_free(&w->sim);
    }
    w->lv = nl;
    level_entities_load(&w->lvEnt, w->ent, w->assets, &w->lv);
    w->loaded = true;
    return true;
}

/* level_load (FUN_0040b9f0 part): the level's time limit in logic ticks.
 * Sub-levels entered from their parent keep the running timer. */
static void timer_start(World *w) {
    const Game *g = &w->game;
    int level = g->level, prev = g->prevLevel;
    int idx = w->lv.tet.size > 0x1d ? (w->lv.tet.data[0x1d] >> 3) & 0x1e : 0;
    u32 t = (u32)w->ent->timerTable[idx >> 1] * 0x150u + 0x14fu;
    if (level > 0x1c) {
        t = (u32)w->ent->timerTable[idx >> 1] * 0x150u + 0x7dfu;
        if (t > 0x81ef) t = 0x81f0;
    }
    if (level == 0x18 && prev == 0x18) {
        w->timer = 0x5d30;
        return;
    }
    if (level == 0x18 || (level == 8 && prev == 0x18 && g->respawnX != -1)) return;
    if (level == 0x16 && prev == 0x16) {
        w->timer = 0x63c0;
        return;
    }
    if (level == 0x16 || (level == 2 && prev == 0x16 && g->respawnX != -1)) return;
    if (level == 0x12 || level == 6 || level == 0x15 || level == 0x17) t += 0xd20;
    else if (level == 0xe) t += 0xd20 * 2;
    if (t > 0x833f) t = 0x833f;
    w->timer = (i32)t;
}

/* camera_target 0x40b9b0 (RUGBY): on the carrier, or the loose ball; a
 * little higher up than elsewhere */
static void rugby_camera_target(const World *w, int *tx, int *ty) {
    int fx, fy;
    rugby_camera_focus(&w->game, &w->player, &w->ast, w->sim.camMode, &fx, &fy);
    int maxX = w->lv.widthPx - 0x140, maxY = w->lv.heightPx - 0xc8;
    fx -= 0xa0;
    if (fx < 0) fx = 0;
    if (fx >= maxX) fx = maxX;
    fy -= 0x44;
    if (fy < 0) fy = 0;
    if (fy >= maxY) fy = maxY;
    *tx = fx;
    *ty = fy - 0xa;
}

/* 0x432c30 and 0x432d28: {used, entity, x, y}. Tower resets on
 * entry. The bank's vault is a single puzzle spread over several rooms. */
static void load_targets(World *w) {
    Level *lv = &w->lv;
    bool vault = w->game.level == 24;
    u32 addr = vault ? 0x432d28u : 0x432c30u;
    lv->numTargets = vault ? VAULT_BLOCKS : TOWER_DOORS;
    lv->targetHeight = vault ? 64 : 112;
    for (int i = 0; i < lv->numTargets; i++, addr += 16) {
        Breakable *b = &lv->targets[i];
        b->reward = exe_i32(w->ent, addr + 4);
        b->x = exe_i32(w->ent, addr + 8);
        b->y = exe_i32(w->ent, addr + 12);
        b->broken = vault && (w->game.vaultBroken & (1u << i));
        if ((unsigned)b->x > (unsigned)lv->widthPx - 64 ||
            (unsigned)b->y > (unsigned)(lv->heightPx - lv->targetHeight)) {
            b->broken = true;
            b->x = b->y = -128;
        }
    }
}

/* Shared camera. Special events that script a single contestant or vehicle
 * accept both controllers on the lead hero. Normal rooms and rugby give
 * each player a separate body and collision pass. */
bool world_dual(const World *w) {
    int level=w->game.level;
    return w->coop && level!=1 && level!=12 && level!=20 && !(level>=25 && level<=27);
}
static void place_partner(World *w){
    Player *other=world_partner(w), *lead=world_player(w);
    other->absent=false;
    int x=lead->x>>16;
    int side=x-w->camX>48?-1:1;
    player_spawn(other,x+side*24,lead->y>>16,w->game.level,w->game.prevLevel);
    other->platDelta=100;
    w->sim.ast=&w->ast;
}
void world_join(World *w){
    if(w->coop)return;
    w->coop=true;
    Player *p=world_partner(w);
    p->health=40;
    p->lives=3;
    if(world_dual(w)){
        place_partner(w);
        if(w->game.level==4)rugby_level_start(&w->game,&w->player,&w->ast);
    }
}
static void begin(World *w) {
    int x, y;
    game_begin_level(&w->game, w->lvEnt.spawnX, w->lvEnt.spawnY, &x, &y);
    if (w->lv.exeIndex >= 0) timer_start(w);
    w->player.absent = w->game.character != 0;
    player_spawn(&w->player, x, y, w->game.level, w->game.prevLevel);
    player_spawn(&w->ast, x, y, w->game.level, w->game.prevLevel); /* (both structs, FUN_00411aba) */
    w->ast.absent = w->game.character == 0;
    if (w->game.level == 4) { /* (with the ball as it was before the match starts) */
        w->player.x = (i32)(((u32)x << 16) | ((u32)w->player.x & 0xffff));
        rugby_camera_target(w, &w->camX, &w->camY);
    } else {
        camera_target(&w->lv, w->fbW, w->fbH, x, y, &w->camX, &w->camY);
    }
    w->camTX = w->camX;
    w->camTY = w->camY;
    entsim_init(&w->sim, &w->lvEnt, w->difficulty);
    entsim_attach_player(&w->sim, world_player(w), w->ent, &w->lvEnt, &w->lv);
    w->sim.game = &w->game;
    w->sim.ghostX = x;
    w->sim.ghostY = y;
    w->sim.ghostPrevX = w->ghostPrevX;
    w->sim.screenW = w->fbW;
    if (w->game.level == 0x10) /* FUN_0040fba5: PALACE's four catapults are manned */
        for (int k = 0; k < 4; k++) w->sim.palaceFlag[k] = 1;
    w->sim.camX = w->camX;
    w->sim.camY = w->camY;
    game_level_started(&w->game, world_player(w));
    if (w->game.level == 23 || w->game.level == 24) load_targets(w);
    w->sim.obe = &w->player;
    w->sim.ast = NULL;
    w->sim.draw = &w->draw;
    draw_clear(&w->draw);
    w->drawPending = false;
    if(world_dual(w))place_partner(w);
    if (w->game.level == 4) { /* FUN_00414f50 */
        rugby_level_start(&w->game, &w->player, &w->ast);
        w->sim.ast = &w->ast;
    }
    memset(w->game.listedFlag, 0, sizeof w->game.listedFlag); /* FUN_00417add, at every level start */
    entsim_spawn_initial(&w->sim, &w->lvEnt, w->ent, &w->lv, w->camX, w->camY);
    if (w->game.level == 1) { /* FUN_0040fba5 (after the first spawn): CROSSING's rock throws restart, the boats show frame 3 */
        w->game.rockOut[1] = 0;
        for (int i = 0; i < ENT_SLOTS; i++)
            if (w->sim.e[i].type != -1 && w->sim.e[i].animId == 0x20) w->sim.e[i].animIndex = w->sim.e[i].frame = 3;
    }
    w->numLogged = 0;
    w->entTicked = false;
    if (!w->extFrame) w->frameOffset = (int)w->frame + (w->levelTick ? 1 : 0); /* the counter runs on across levels */
    w->levelTick = 0;
    /* FUN_0040fbe5: level card, once per visit (not for VILLAGE, GAMES, BULL, sub-levels) */
    w->introState = 0;
    w->introTimer = 0;
    int level = w->game.level;
    if (w->lv.exeIndex >= 0 && level != w->announced) {
        if (level == 0x17) {
            w->introTimer = 0x3c;
            w->introState = 1;
        } else if (level != 0xc && level != 0x14 && level < 0x15 && level != 0) {
            w->announced = level;
            w->introX = w->camX + (level == 4 ? 0xe6 : 0) + 0x87;
            w->introPuffX = w->introX;
            w->introY = w->camY + 0x64;
            w->introNameX = w->introX + 25; /* centre until the first rendered tick */
            w->introPuff = w->introPuffTimer = 0;
            w->introTimer = 0x78;
            w->introState = 1;
        }
    }
}

const char *world_level_title(const World *w, int level) {
    /* 0x432000: per language a table of the names (for the level card) */
    if (level < 0 || level > 0x14) return "";
    if (rom_only(w->assets)) {
        const u8 *base = w->assets->rom + 0x4d0e;
        const u8 *names = base + rd16le(base + w->game.language * 2);
        const u8 *name = base + rd16le(names + (level + 1) * 2);
        /* Transliterate the cartridge's umlauts for the small overlay font. */
        static char label[32];
        int i = 0;
        for (int j = 0; name[j] && i < 30; j++) {
            u8 c = name[j];
            if (c == '#' || c == '%' || c == '&') {
                label[i++] = c == '#' ? 'A' : c == '%' ? 'O' : 'U';
                c = 'E';
            }
            label[i++] = c == '/' ? 'N' : c;
        }
        label[i] = 0;
        return label;
    }
    const EntityTables *source = w->ent->local ? w->ent->local : w->ent;
    u32 tab = (u32)exe_i32(source, 0x432000u + (u32)w->game.language * 4);
    u32 str = (u32)exe_i32(source, tab + (u32)level * 4);
    static char buf[64];
    int i = 0;
    for (; i < 63; i++) {
        u8 c = exe_u8(source, str + (u32)i);
        if (!c) break;
        buf[i] = (char)c;
    }
    buf[i] = 0;
    return buf;
}

/* What the main menu (INTRO2.LBM) leaves in the palette: all but the
 * system colours 10-15 and the sprites' 144-245, which the level loader
 * sets (FUN_0040b7fb) */
static void menu_palette(World *w) {
    size_t sz;
    u8 *d = assets_read(w->assets, "INTRO2.LBM", &sz);
    LbmImage img;
    if (d && lbm_parse(d, sz, &img)) {
        for (int c = 0; c < 256; c++)
            if (c < 10 || (c >= 16 && c < 144) || c >= 246)
                for (int k = 0; k < 3; k++) w->dac.pal6[c * 3 + k] = img.cmap[c * 3 + k] >> 2;
        lbm_free(&img);
    }
    free(d);
}

bool world_init(World *w, const Assets *a, const BasePalette *bp, EntityTables *ent, const char *levelName, int fbW,
                int fbH, int difficulty) {
    return world_init_as(w, a, bp, ent, levelName, fbW, fbH, difficulty, 0);
}

bool world_init_as(World *w, const Assets *a, const BasePalette *bp, EntityTables *ent, const char *levelName, int fbW,
                   int fbH, int difficulty, int character) {
    memset(w, 0, sizeof *w);
    if (character != 0 && character != 1) return false;
    w->assets = a;
    w->basePal = bp;
    w->dac = *bp;
    if (!rom_only(a)) menu_palette(w);
    w->ent = ent;
    w->fbW = fbW;
    w->fbH = fbH;
    w->difficulty = difficulty;
    w->framePhase = 2; /* reproduces the recorded DOS traces */
    w->spins = WORLD_SPINS;
    w->routineKeys = -1;
    w->ghostPrevX = -128; /* where the title screen leaves the second character */
    if (!load_level(w, levelName)) return false;
    player_init(&w->player, w->lvEnt.spawnX, w->lvEnt.spawnY, ent->playerAnim[0], ent->numPlayerAnims[0]);
    player_init(&w->ast, w->lvEnt.spawnX, w->lvEnt.spawnY, ent->playerAnim[1], ent->numPlayerAnims[1]);
    w->ast.character = 1;
    if (!character) {
        w->ast.health = 20; /* what the title screen's demo leaves in the unused slot */
        w->ast.lives = 40;
    }
    w->inputOverride[0] = w->inputOverride[1] = -1;
    w->announced = exe_i32(ent, 0x432234u);
    game_init(&w->game, w->lv.exeIndex, ent);
    w->game.character = character;
    w->game.rugby.choice = character;
    w->startLevel = w->lv.exeIndex;
    w->game.level = exe_i32(ent, 0x42c4a4u); /* becomes the "previous level" of the first one */
    begin(w);
    return true;
}

void world_free(World *w) {
    if (w->loaded) {
        level_free(&w->lv);
        level_entities_free(&w->lvEnt);
        entsim_free(&w->sim);
    }
    memset(w, 0, sizeof *w);
}

bool world_start_level(World *w) {
    Game *g = &w->game;
    if (game_finished(g)) return false;
    if (g->gameOver) {
        /* The EXE shows the game-over screen and goes back to the title; a
         * new game (FUN_0040e220) starts at the start level. Session state
         * (generator, the nearest-player pointer, rock flags, Roman count,
         * the last level card) carries on. */
        Player *p = world_player(w);
        bool immortal = p->immortal;
        i32 fx = p->x & 0xffff, fy = p->y & 0xffff; /* nothing ever clears the fractions */
        player_init(p, 0, 0, w->ent->playerAnim[w->game.character], w->ent->numPlayerAnims[w->game.character]);
        p->character = w->game.character;
        p->x = fx;
        p->y = fy;
        p->immortal = immortal;
        g->gameOver = false;
        g->nextLevel = w->startLevel;
        g->returnLevel = -1;
        g->respawnX = g->respawnY = -1;
        g->trapdoorsGone = false;
        g->oly.stage = 0;
        g->oly.turn = false;
    }
    if (!load_level(w, level_exe_name(g->nextLevel))) return false;
    begin(w);
    return true;
}

/* FUN_0040fb71: the per-level routine (table 0x431e70), first thing every
 * tick. PALACE: catapulted rocks fall in from the side while a player is in
 * front of a manned catapult; CROSSING: rocks are thrown over the river. */
static void level_routine(World *w, u16 input) {
    Game *g = &w->game;
    EntitySim *s = &w->sim;
    Player *p = world_player(w);
    if (g->level == 4) rugby_routine(g, &w->player, &w->ast, s, w->ent, w->camX); /* 0x40fff0 */
    if (g->level == 0xc) { /* 0x4105f7 */
        int stage = g->oly.stage; /* the camera goes with the screen that ran */
        game_stadium_tick(g, p, w->routineKeys >= 0 ? (u16)w->routineKeys : input);
        oly_stadium_draw(g, stage, w->ent, &w->draw);
        if (stage == 10 || stage == 11) { /* the podium */
            w->camTX = w->camX = 0x1c0;
        } else { /* FUN_00410c1f */
            w->camTX = w->camX = 0;
            w->camTY = w->camY = 0x20;
        }
    }
    if (g->level == 0x14) { /* 0x410448: BULL: a Roman runs through, then the bull comes in */
        Olympics *o = &g->oly;
        if (!(o->bullFlags & 1)) {
            o->bullFlags |= 1;
            o->bullSide = (game_random(g, 0x100) & 1) ? 0x40000000 : 0;
            Entity *e = entsim_spawn(s, w->ent, 5, w->camX + (o->bullSide ? 0x140 : 0), 0xf0);
            if (e) {
                e->state = 1;
                e->mirror = o->bullSide != 0;
            }
            o->bullDelay = 0xf0;
        }
        if (!(o->bullFlags & 2) && --o->bullDelay == 0) {
            o->bullFlags |= 2;
            Entity *e = entsim_spawn(s, w->ent, 0x8d, o->bullSide ? 0x58f : 0x80, 0xf0);
            if (e) e->mirror = o->bullSide != 0;
        }
    }
    if (g->level == 0x19 || g->level == 0x1a) { /* 0x411580: the race clock */
        g->oly.timerFrozen = true;
        g->oly.clock = g->oly.started ? g->oly.clock + 1 : 0;
    }
    if (g->level == 0x10 && !g->rockOut[0]) { /* 0x4102d1 */
        int zone = -1;
        if (!p->absent) /* FUN_0041035c: zones 0x4323a8 {from, to}, flags 0x432388, sides 0x432398 */
            for (int k = 0; k < 4 && zone < 0; k++) {
                int x = p->x >> 16;
                if (x >= exe_i32(w->ent, 0x4323a8u + (u32)k * 8) && x <= exe_i32(w->ent, 0x4323acu + (u32)k * 8) &&
                    s->palaceFlag[k] != 0)
                    zone = k;
            }
        if (zone >= 0) {
            i32 side = exe_i32(w->ent, 0x432398u + (u32)zone * 4);
            Entity *e = entsim_spawn(s, w->ent, 0xf, w->camX + (side ? 0x170 : -0x30), w->camY + 0x30);
            if (e) {
                e->depth = 0;
                e->onCollide = 0x41eae3u;
                i32 v = (i32)(((game_random(g, 0x7fa6) << 3) + 0x20000u) >> 1);
                e->mirror = side != 0;
                e->vx = side ? -v : v;
                g->rockOut[0] = 1;
            }
        }
    }
    if (g->level == 1 && !g->rockOut[1] && !p->absent && p->outOfPlay != 3) { /* 0x410396 */
        int x = p->x >> 16;
        bool in = false;
        for (int k = 0; k < 2 && !in; k++) /* FUN_0041041d: zones 0x432410 */
            in = x >= exe_i32(w->ent, 0x432410u + (u32)k * 8) && x <= exe_i32(w->ent, 0x432414u + (u32)k * 8);
        if (in) {
            u32 r = 0x4323d0u + (u32)g->rockIndex * 16; /* {dy, vx, vy, gravity} */
            Entity *e = entsim_spawn(s, w->ent, 0x6b, w->camX + 0x170, w->camY + 0x30 + exe_i32(w->ent, r));
            if (e) {
                e->vx = exe_i32(w->ent, r + 4);
                e->vy = exe_i32(w->ent, r + 8);
                e->v4c = exe_i32(w->ent, r + 12);
                e->mirror = true;
                g->rockOut[1] = 1;
                g->rockIndex = (g->rockIndex + 1) & 3;
            }
        }
    }
}

/* players_update (one player): a lost player is handled by FUN_00411d0a,
 * which does not run its state (and logs nothing) */
/* RUGBY: both structs, Asterix's first (players_update order) */
static void rugby_players(World *w, u16 input) {
    Rugby *r = &w->game.rugby;
    /* FUN_0040ed29 / FUN_0040ecfe: the first keys go to Obelix's struct
     * unless the swaps say otherwise; nobody presses the second set */
    bool swap = (r->swapKeys != r->swapCtl) != (r->choice != 0);
    w->player.input = swap ? 0 : input;
    w->ast.input = swap ? input : 0;
    if(w->coop){
        world_player(w)->input=input;
        world_partner(w)->input=w->partnerInput;
    }
    if (w->inputOverride[0] >= 0) w->ast.input = (u16)w->inputOverride[0];
    if (w->inputOverride[1] >= 0) w->player.input = (u16)w->inputOverride[1];
    w->game.timer = w->timer;
    Player *ps[2] = {&w->ast, &w->player};
    for (int k = 0; k < 2; k++) {
        Player *p = ps[k];
        if (p->absent) continue;
        if (p->outOfPlay == 3) continue; /* TODO(port): FUN_00411d0a in RUGBY */
        p->frameCounter = w->frame;
        rugby_player_tick(&w->game, p, &w->player, &w->ast, &w->lv, &w->sim, w->ent, w->camX, w->fbW);
        if (w->numLogged < 2) w->logged[w->numLogged++] = *p;
    }
}

static void players_update(World *w, u16 input) {
    Player *p = world_player(w);
    if (w->game.level == 4) {
        rugby_players(w, input);
        return;
    }
    p->input = input;
    if (p->absent) return;
    w->game.timer = w->timer;
    w->game.collectTotal = w->lvEnt.totalCoins + w->lvEnt.totalItems;
    if (p->outOfPlay == 3) {
        game_player_lost(&w->game, p);
        return;
    }
    p->frameCounter = w->frame;
    int lv = w->game.level;
    if (lv == 0x14 || (lv >= 0x19 && lv <= 0x1b)) /* BULL and the Olympic events: FUN_0041277a */
        oly_player_tick(&w->game, p, &w->lv, &w->sim, w->ent);
    else {
        /* player_state_14, 4140b1: a puff at the pre-movement position */
        if (p->state == PS_SKID && p->anim.index < 2 && (p->vx > 0x2000 || p->vx < -0x2000))
            draw_add(&w->draw, 1, p->x >> 16, p->y >> 16, (int)((w->frame + (w->frame >> 2)) & 3), 0x8d);
        player_tick(p, &w->lv, w->camX, w->camY, w->fbW);
    }
    if (w->numLogged < 2) w->logged[w->numLogged++] = *p; /* the logger sits before player_update's last call */
    if(world_dual(w)){
        Player *other=world_partner(w);
        other->input=w->introState?input:w->partnerInput;
        other->frameCounter=w->frame;
        int x=(other->x>>16)-w->camX;
        int y=(other->y>>16)-w->camY;
        bool lost=other->outOfPlay==3;
        if(lost || x < -24 || x>w->fbW+24 || y>w->fbH+64 || y < -96){
            if(lost && other->lives>0)other->lives--;
            int coins=other->coins, items=other->items, stars=other->stars;
            place_partner(w);
            other->coins=coins; other->items=items; other->stars=stars;
            other->hurtTimer=60;
        }else player_tick(other,&w->lv,w->camX,w->camY,w->fbW);
    }
    game_check_exit(&w->game, p, w->lv.widthPx); /* FUN_0040edbc */
}

/* FUN_0040fd99: "Act n" (ACT.SPR, slot 0x2e) with the level's name (the
 * font, slot 0x2d) under it; sliding off, the dust where it set off
 * (BONUS.SPR, slot 0x33; table 0x432278: dx, dy, frame | mirror) */
static void level_card(World *w) {
    if (rom_only(w->assets)) return;
    int lang = w->game.language, level = w->game.level, y = w->introY;
    /* Practice jumps set the chosen language just after loading the map. */
    const char *name = world_level_title(w, level);
    if (w->introState == 1) w->introNameX = w->introX + 25 - (int)strlen(name) * 4;
    int d1 = level / 10, d2 = level % 10;
    if (d1 == 0) {
        d1 = d2;
        d2 = -1;
    }
    draw_add(&w->draw, 0, w->introX + (lang == 2 ? 0x32 : 0), y, 0xe + lang, 0x2e);
    int x = w->introX + 0x32, f = d1;
    if (lang == 2) x -= 0x32;
    if (d2 == -1) {
        if (lang == 2) f += 0x1e;
        if (lang == 3) f += 0x14;
    } else if (lang == 2) {
        x -= 0x18;
    }
    draw_add(&w->draw, 0, x, y, f, 0x2e);
    if (d2 != -1) {
        x = w->introX + 0x32 + exe_i32(w->ent, 0x432250u + (u32)d1 * 4);
        f = d2;
        if (lang == 2) {
            f += 0x1e;
            x -= 0x4a;
        }
        if (lang == 3) f += 0x14;
        draw_add(&w->draw, 0, x, y, f, 0x2e);
    }
    x = w->introNameX;
    for (const char *c = name; *c; c++, x += 8) {
        int g = (u8)*c - 0x20;
        draw_add(&w->draw, 0, x, y + 0xc + (g == 0x42 ? 4 : 0), g, 0x2d);
    }
    if (w->introState != 2) return;
    if (w->introPuffTimer == 10) {
        w->introPuffTimer = 0;
        if (w->introPuff != 2) w->introPuff++;
    }
    w->introPuffTimer++;
    for (u32 e = 0x432278u;; e += 12) {
        int dx = exe_i32(w->ent, e);
        if (dx == -1) break;
        u32 fl = (u32)exe_i32(w->ent, e + 8);
        draw_add(&w->draw, 0, w->introPuffX + 0x40 + dx, y + exe_i32(w->ent, e + 4),
                 0x17 + w->introPuff + (int)(fl & 0xbfffffffu), 0x33u | (fl & 0x40000000u));
    }
}

static u32 next_frame(const World *w) {
    return (u32)w->frameOffset + (2 * w->levelTick + (u32)w->framePhase) / 3;
}

int world_timer_display(World *w) {
    /* The PC HUD uses 340 even though the bonus uses 336. */
    return w->timer / (world_player(w)->snes ? 336 : 340);
}

static bool countdown_tick(const Player *p, u32 tick) {
    if (!p->snes) return true;
    /* PAL WRAM $1075 counts down at 50.007 Hz, one displayed unit per
     * 200 PAL frames. Retain the common 336-unit save/bonus scale. With
     * 1.5 logic ticks per 1193182/19800 Hz frame this is 0.92941 per tick.
     * Derive phase from the simulation clock so rewinding reproduces it. */
    const u32 rate = 92941, scale = 100000;
    return ((uint64_t)tick * rate % scale) < rate;
}

void world_tick(World *w, u16 input) {
    w->player.sounds = w->ast.sounds = 0;
    Player *p = world_player(w);
    int lv = w->game.level;
    w->lv.patHold = lv == 4 && w->game.rugby.crowdQuiet; /* (0x42dd04 is cleared at each level start) */
    if(world_dual(w)) w->ast.platDelta=100;
    /* A second presentation of the same DOS frame must keep the kick meter. */
    if (lv == 4 && !w->drawPending) w->game.rugby.kickShown = -1;
    draw_clear(&w->draw); /* (each pass of the tick loop starts the lists afresh) */
    w->sim.draw = &w->draw;
    w->drawPending = true;
    w->numLogged = 0;
    w->entTicked = false;
    /* FUN_0040fd25: level card / TOWER walk-in */
    if (w->introState == 1) {
        if (lv == 0x17) {
            players_update(w, IN_RIGHT); /* FUN_004119a3 */
            if (--w->introTimer == 0) w->introState = 0;
        } else {
            if (--w->introTimer == 0) w->introState = 2;
            level_card(w);
        }
    } else if (w->introState == 2) {
        int x0 = w->introX;
        w->introX -= 8;
        w->introNameX += 8;
        if (x0 + 0x2a < w->camX) w->introState = 0;
        else level_card(w);
    }
    level_routine(w, input); /* FUN_0040fb71: runs during the level card too */
    if (!w->extFrame) w->frame = next_frame(w);
    if (w->levelTick == 0) w->frame0 = w->frame;
    w->levelTick++;
    w->sim.externalFrame = true;
    w->sim.frameCounter = w->frame;
    w->sim.timer60 = w->frame - w->frame0;
    /* camera_target (FUN_0040b69c), from last tick's player position; with
     * nobody in play (0x42bf5c == 0) the target stays where it is */
    if (lv == 0xc) {
        /* GAMES: the stadium routine places the camera */
    } else if (lv == 4) {
        rugby_camera_target(w, &w->camTX, &w->camTY);
    } else if (w->sim.camMode == 2) { /* JAVELOT: on the player's javelin */
        camera_target(&w->lv, w->fbW, w->fbH, w->sim.camFocusX, w->sim.camFocusY, &w->camTX, &w->camTY);
    } else if (p->outOfPlay == 0 && !p->camOff) {
        if (w->sim.camMode == 1) { /* boat: the target moves right by itself */
            if (++w->camTX > 0x26bf) w->camTX = 0x26c0;
        } else {
            camera_target(&w->lv, w->fbW, w->fbH, p->x >> 16, p->y >> 16, &w->camTX, &w->camTY);
        }
    }
    /* camera_follow (FUN_0040cf19): an eighth of the way per tick, at least
     * 1 px. CROSSING bobs with the swell: a sine of the 60 Hz timer
     * (0x42a8ae, which runs with the rendered frames) on the target. */
    int bob = 0;
    if (lv != 4) w->camBobY = 0;
    if (lv == 1) {
        int sw = exe_i32(w->ent, 0x43c374u + (w->sim.timer60 & 0x3f) * 0x40u) >> 13;
        bob = sw - 8;
        w->camBobY = -sw * 2; /* 0x431940: the backdrops' share of it */
    }
    int dx = w->camTX - w->camX, dy = w->camTY + bob - w->camY;
    if (lv == 4) { /* 0x40ced5: RUGBY: x at once, y a sixteenth of the way */
        w->camX = w->camTX;
        dx = 0;
        if (dy) w->camY += (dy >> 4) ? (dy >> 4) : (dy < 0 ? -1 : 1);
        dy = 0;
    }
    if (dx) {
        int step = (dx >> 3) ? (dx >> 3) : (dx < 0 ? -1 : 1);
        if (!(w->sim.noScrollLeft && step < 0)) w->camX += step;
    }
    if (dy) w->camY += (dy >> 3) ? (dy >> 3) : (dy < 0 ? -1 : 1);
    if (w->introState == 0 && !(lv == 0x17 && w->introTimer != 0)) {
        players_update(w, input);
        /* In RUGBY the entity handlers expect Obelix here and Asterix in sim.ast. */
        entsim_tick(&w->sim, &w->lvEnt, w->ent, &w->lv, lv == 4 || world_dual(w) ? &w->player : p, w->camX, w->camY);
        w->entTicked = true;
    }
    /* level timer (frozen by GAMES, RUNNING, SAUT and RUGBY: 0x42cfdc) */
    bool frozen = w->game.oly.timerFrozen;
    if (!frozen && !w->freezeClock && w->timer != 0 && countdown_tick(p, w->levelTick) && --w->timer == 0)
        w->timer = game_timeout(&w->game, p);
}

/* FUN_00413d14: one player's sprite. The key is his feet's y, but while he
 * jumps or falls the one from the ground (+0x3c); some places draw him in
 * front of everything (list 0). */
static void draw_player(World *w, Player *p) {
    if (p->absent) return;
    if ((p->hurtTimer & 0xffff) && !(w->frame & 1)) return; /* blinking while hurt */
    int x = p->x >> 16, y = p->y >> 16;
    if ((i16)y < 0) return;
    if (p->state != 5 && p->state != 6) p->sortY = y;
    int key = p->sortY;
    u32 bank = (u32)p->anim.bank;
    if (bank == 0x2c || bank == 0xc2) {
        y += 4;
        key += 0x40;
    }
    if (p->facingLeft) bank |= 0x40000000u;
    int list = p->state == 9 && p->outOfPlay != 3 ? 0 : 1; /* (+0x24: 0 while knocked out) */
    int lv = w->game.level;
    if (lv == 4 && x <= 0xa00) list = 0;
    if (lv == 2 && x >= 0x1148) {
        if (x <= 0x11a9) list = 0;
        else if (x >= 0x1548 && x <= 0x15a9) list = 0;
    }
    if (lv == 0 && x <= 0x226) list = 0;
    if (lv == 0x12) {
        static const int R[4][2] = {{0x98a, 0x9f4}, {0xb27, 0xb8e}, {0xca9, 0xd12}, {0xdc6, 0xe2b}};
        for (int i = 0; i < 4; i++)
            if (x >= R[i][0] && x <= R[i][1]) list = 0;
    }
    if (lv == 0x19 || lv == 0x1a) list = 0;
    int frame = p->anim.frame;
    if (rom_only(w->assets) && lv == 27 && p->anim.bank == (p->character ? 181 : 31)) {
        /* The PAL run-up poses have an empty hand. Draw the horizontal
         * spear behind it until the throw spawns the projectile. Frames
         * 8 and 9 are the stationary ready and aiming poses. */
        static const int handY[2][8] = {{62, 61, 58, 59, 57, 57, 63, 63},
                                        {34, 33, 35, 36, 34, 33, 35, 36}};
        if (p->state == 6) {
            frame = 9;
            draw_add_key(&w->draw, list, x - (p->character ? 16 : 24), y - (p->character ? 27 : 55),
                         1, 96, key - 1);
        } else {
            if (p->state == 0) frame = 8;
            int dy = frame == 8 ? (p->character ? 32 : 60) : handY[p->character][frame & 7];
            draw_add_key(&w->draw, list, x + (p->character ? 2 : -7), y - dy, 0, 96, key - 1);
        }
    }
    draw_add_key(&w->draw, list, x, y, frame, bank, key);
}

/* FUN_00413cab: who is drawn at all */
static bool player_shown(const World *w, const Player *p) {
    int lv = w->game.level;
    if (lv == 4 || lv == 0xc || lv == 0x14 || (lv >= 0x19 && lv <= 0x1b)) return true;
    return p->outOfPlay != 3 || p->state == 9;
}

void world_frame_draw(World *w) {
    if (!w->drawPending) return;
    w->drawPending = false;
    if (player_shown(w, &w->ast)) draw_player(w, &w->ast);
    if (player_shown(w, &w->player)) draw_player(w, &w->player);
    /* FUN_004183e8 */
    for (int i = 0; i < ENT_SLOTS; i++) {
        Entity *e = &w->sim.e[i];
        if (e->type == -1) continue;
        if (e->blink != 0) {
            e->blink--;
            if (!(e->blink & 2)) continue;
        }
        int y = e->y + (e->type == 0x1a ? 3 : 0) + (e->bank == 0x3d ? 4 : 0);
        u32 bank = (u32)e->bank | (e->mirror ? 0x40000000u : 0);
        int frame = e->frame;
        if ((bank & 0xffff) == 0x61) { /* FUN_0041846e: a body over legs (frame +0x4c) */
            draw_add(&w->draw, 0, e->x, y - 10, frame, bank);
            frame = e->v4c;
        } else if ((bank & 0xffff) == 0x34 && frame >= 10 && frame <= 0x13) {
            const EntityTables *graphics = w->ent->local ? w->ent->local : w->ent;
            int dx = graphics->romanBodyDx[frame - 10], dy = graphics->romanBodyDy[frame - 10];
            draw_add(&w->draw, e->depth, e->x + (e->mirror ? -dx : dx), y - 10 + dy, frame, bank);
            frame = e->v4c;
        }
        draw_add(&w->draw, e->depth, e->x, y, frame, bank);
    }
}

void world_frame_start(World *w, u16 input) {
    oly_hammer_sample(&w->game.oly, input); /* the timer interrupt (FUN_00412e98) */
}

bool world_frame_end(World *w) {
    world_frame_draw(w);
    int spins = w->spins > 0 ? w->spins : 1;
    for (int k = 0; k < spins; k++) { /* each pass of level_main_loop steps the generator twice */
        game_random(&w->game, 0);
        game_random(&w->game, 0);
    }
    if (!game_frame_end(&w->game, world_player(w), spins)) return false;
    if (w->game.level == 4 && !rugby_countdown_end(&w->game, &w->player, &w->ast, &w->sim)) return false;
    game_level_ended(&w->game, world_player(w));
    return true;
}

bool world_step(World *w, u16 input, int *timeBonus) {
    /* A monitor refresh can contain zero or several DOS frames. Keep the
     * input sampler, RNG, blink timers and end countdown on the DOS clock. */
    if (!w->levelTick || w->frame != next_frame(w)) world_frame_start(w, input);
    world_tick(w, input);
    if (w->frame == next_frame(w)) return false;
    world_frame_draw(w);
    level_tick(&w->lv, w->frame);
    if (timeBonus) *timeBonus = world_player(w)->timeBonus;
    return world_frame_end(w);
}

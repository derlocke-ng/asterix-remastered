#include "entsim.h"
#include "game.h"
#include "rugby.h"
#include "drawlist.h"

/* ── Animation (FUN_004184e4 set, FUN_00418517 tick) ────────────────────── */

static const u16 *ent_anim_entry(const EntityTables *t, const Entity *e) {
    if (e->animId < 0 || e->animId >= t->numAnims || !t->animScripts[e->animId]) return NULL;
    return t->animScripts[e->animId] + e->animIndex * 3;
}

static void ent_set_anim(const EntityTables *t, Entity *e, int id) {
    e->animId = id;
    e->animIndex = 0;
    e->animCtl = 0;
    const u16 *s = ent_anim_entry(t, e);
    if (!s) return;
    e->frame = s[0];
    e->bank = s[1];
    e->animDelay = s[2];
}

/* Same control words as the player scripts (trace-verified there). */
static void ent_anim_tick(const EntityTables *t, Entity *e) {
    e->animCtl = 0;
    if (--e->animDelay > 0) {
        /* FUN_00418517 re-reads the entry every tick (handlers may set the index) */
        const u16 *s = ent_anim_entry(t, e);
        if (s) {
            e->frame = s[0];
            e->bank = s[1];
        }
        return;
    }
    e->animIndex++;
    for (int guard = 0; guard < 16; guard++) {
        const u16 *s = ent_anim_entry(t, e);
        if (!s) return;
        if (s[0] == 0xffff) {
            e->animIndex = 0;
            e->animCtl = -1;
            continue;
        }
        if (s[0] == 0xfffe) {
            /* hold: step back without reloading the delay, so the hold (and
             * animCtl == -2, "finished") repeats every tick (trace-verified) */
            e->animIndex--;
            e->animCtl = -2;
            const u16 *h = ent_anim_entry(t, e);
            e->bank = h[1];
            return;
        }
        if (s[0] == 0xfffd) {
            int id = s[1];
            e->animId = id;
            e->animIndex = 0;
            e->animCtl = -3;
            continue;
        }
        e->frame = s[0];
        e->bank = s[1];
        e->animDelay = s[2];
        return;
    }
}

/* ── Spawning ───────────────────────────────────────────────────────────── */

void entsim_init(EntitySim *s, const LevelEntities *le, int difficulty) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < ENT_SLOTS; i++) s->e[i].type = -1;
    s->numSen = le->numSen;
    s->spawned = xcalloc((size_t)(le->numSen ? le->numSen : 1), sizeof(bool));
    for (int i = 0; i < le->numSen; i++) s->spawned[i] = (le->sen[i].type & 0x8000) != 0; /* set by the level loader */
    s->difficulty = difficulty;
    /* render-frame phase that reproduces the recorded DOS traces */
    s->framePhase = 2;
    s->frameOffset = 0;
}

void entsim_free(EntitySim *s) {
    free(s->spawned);
    memset(s, 0, sizeof *s);
}

/* The type-table fields that both spawn routines copy, and the state they clear. */
static void ent_setup(Entity *e, const EntityTables *t, int type) {
    const EntityType *et = &t->types[type];
    e->type = type;
    e->vx = e->vy = 0;
    e->update = et->handler;
    e->onCollide = et->onCollide;
    e->onHit = et->onHit;
    e->hitW = (int)et->hitW;
    e->hitH = (int)et->hitH;
    e->depth = (int)et->f6;
    e->hp = (int)et->hp;
    e->score = (int)et->score;
    e->flags = (int)et->f9;
    e->state = 0;
    e->v4c = e->v50 = e->v54 = e->v58 = e->v5c = 0;
    e->blink = 0;
}

/* FUN_00417be4: create the entity of a SEN record. Returns the slot, -1 when
 * not created (the record stays unflagged unless it can never spawn). The
 * position fractions of the slot are not cleared (as in the EXE). */
static int spawn_one(EntitySim *s, const LevelEntities *le, const EntityTables *t, int rec) {
    const SenRecord *r = &le->sen[rec];
    int level = s->lv ? s->lv->exeIndex : -1;
    int type = r->type & 0x7fff;
    u16 x = r->x, y = r->y;
    if (level == 0x2f) { /* BONUS52: some records are moved */
        if (x == 0x18 && y == 0x40) { x = 0x1cb; y = 0x19a; }
        if (x == 0xd8 && y == 0x100) { x = 0x1bf; y = 0x80; }
        if (x == 0xf8 && y == 0x20) { x = 0x177; y = 0x64; }
        if (x == 0xa8 && y == 0x290) { x = 0x1ad; y = 0xa8; }
        if (x == 0xb8 && y == 0x290) { x = 0x169; y = 0x114; }
        if (x == 0xa8 && y == 0x1f0) { x = 0x133; y = 0x2c4; }
        if (x == 0xf8 && y == 0x270) { x = 0x177; y = 0x2a4; }
        if (x == 0xe8 && y == 0x220) x = 0xd2;
    }
    /* FUN_00417bab: BANK leaves out what was already taken */
    if (level == 8 && s->game && game_memo_taken(s->game, (i16)x, (i16)y)) return -1;
    if (level == 0xe && type == 0x46 && x == 0x13e) x += 0x1e;
    if (level == 0x30 && x == 0x4a8) return -1;
    /* Romans (types 0-7) only while fewer than two were alive at the last update */
    if (type < 8 && (s->game ? s->game->romanCount : s->romanCount) >= 2) return -1;
    if (level == 0x10 && type == 0x44 && s->camX >= 0xf00) {
        x -= 0x32;
        y += 0x50;
    }
    if (level == 0x17 && type == 0x40) x += 8;
    if (level == 7 && (i16)x >= 0x95c && (i16)x <= 0x9d2 && (i16)y >= 0xb5) y -= 8;
    if (level == 6 && type == 0xb) { /* LAKE: one fish per 53 attempts (0x4350a8, never reset) */
        i32 *fc = s->game ? &s->game->fishCounter : &s->fishCounter;
        if (++*fc >= 0x35) *fc = 0;
        if (*fc != 0) return -1;
    }
    if (type >= t->numTypes || t->types[type].handler == 0xffffffffu) {
        s->spawned[rec] = true;
        return -1;
    }
    if (s->difficulty < (int)(r->subType & 0xff)) return -1;
    for (int i = 0; i < ENT_SLOTS; i++) {
        Entity *e = &s->e[i];
        if (e->type != -1) continue;
        e->x = e->spawnX = x;
        e->y = e->spawnY = y;
        e->left = (i16)r->left;
        e->right = e->x * 2 - e->left;
        ent_setup(e, t, type);
        if (level == 0xe && type == 0xb && e->x == 0xca0) e->x += 0x37;
        if (level == 0x12 && type == 0x21 && e->x == 0x280) e->right = 0x29e;
        if (level == 0x13 && type == 7 && e->x == 0xd00) e->right += 0xad;
        if (type == 1 && (e->y == 0xb4 || e->y == 0xa0) && level == 0xd) e->left = e->right = e->x;
        e->mirror = r->facing != 0;
        e->senByte7 = r->difficulty;
        if (type == 0x11 && e->x == 0x211) e->v58 = 1;
        e->sen = rec;
        e->partner = -1;
        ent_set_anim(t, e, (int)t->types[type].anim);
        if (type < 8 && e->right != e->left && e->right - e->left < 0x81) e->right += 0x80;
        return i;
    }
    s->spawned[rec] = true; /* no free slot: the EXE flags the record anyway */
    return -1;
}

static Entity *spawn_dynamic(EntitySim *s, const EntityTables *t, int type, int x, int y);

static bool *player_found_flag(EntitySim *s) { return s->game ? &s->game->playerFound : &s->playerFound; }
static i32 *rock_out(EntitySim *s, int k) { return s->game ? &s->game->rockOut[k] : &s->rockOutLocal[k]; }

/* The flags of the hard-coded lists below (bit 15 of the entries, in the
 * EXE's data; FUN_00417add clears them at every level start). */
static u8 *listed_flags(EntitySim *s, int list) {
    return s->game ? s->game->listedFlag[list] : s->listedFlag[list];
}

/* FUN_00417a43: LONDON and CAMP have a list of fixed places (x/8, y/8) for
 * type 197 (fires) that appear like SEN records do. */
static void spawn_listed(EntitySim *s, const EntityTables *t, const Level *lv, int x0, int x1, int y0, int y1) {
    int list = lv->exeIndex == 3 ? 0 : lv->exeIndex == 0x13 ? 2 : -1;
    if (list < 0) return;
    u32 p = (u32)exe_i32(t, 0x434f14u + (u32)list * 4);
    if (!p && !t->cartridge) return;
    u8 *flag = listed_flags(s, list);
    for (int k = 0; k < 32; k++) {
        i16 x, y;
        if (t->cartridge) {
            /* The fire pits are scenery, outside the two spawn lists. */
            static const int pits[][14] = {
                {90, 114, 128, 250, 274, 376, 386, 506, 530, 546, 666, 760, 786, 808},
                {28, 60, 92, 156, 188, 188, 248, 444, 540, 860, 924, 956, 1020, 1052}};
            if (k >= 14) break;
            x = pits[list == 2][k] * 8;
            y = list == 2 ? 240 : 192;
        } else {
            if (k > 0 && exe_u16(t, p + (u32)k * 4) == 0xffff) break;
            x = (i16)(exe_u16(t, p + (u32)k * 4) << 3);
            y = (i16)(exe_u16(t, p + (u32)k * 4 + 2) << 3);
        }
        if (flag[k]) continue;
        if (x < (i16)x0 || x > (i16)x1 || y < (i16)y0 || y > (i16)y1) continue;
        Entity *e = spawn_dynamic(s, t, 0xc5, x, y);
        if (!e) continue;
        e->sen = -2 - k;
        flag[k] = 1;
    }
}

/* Common body of FUN_004178c5 / FUN_00417790 for one window (the edges are
 * spawn_edge_0..3: 0x4177b5, 0x4177f8, 0x41783d, 0x417880). */
static void spawn_window(EntitySim *s, const LevelEntities *le, const EntityTables *t, const Level *lv, int x0,
                         int x1, int y0, int y1) {
    for (int i = 0; i < le->numSen; i++) {
        if (s->spawned[i]) continue;
        const SenRecord *r = &le->sen[i];
        i16 rx = (i16)r->x, ry = (i16)r->y;
        if (lv->exeIndex == 8 && rx == 0x48) continue;
        if (rx < x0 || rx > x1 || ry < y0 || ry > y1) continue;
        int slot = spawn_one(s, le, t, i);
        if (slot < 0) continue;
        s->spawned[i] = true;
        if (r->link != 0xffff) {
            int pi = r->link & 0xfff;
            if (pi < le->numSen && !s->spawned[pi]) {
                int ps = spawn_one(s, le, t, pi);
                if (ps >= 0) {
                    s->e[slot].partner = ps;
                    s->e[ps].partner = slot;
                    s->spawned[pi] = true;
                } else {
                    s->e[slot].type = -1; /* partner could not be created: undo (the record stays flagged) */
                }
            }
        }
    }
    if (le->numSen) spawn_listed(s, t, lv, x0, x1, y0, y1);
}

void entsim_spawn_initial(EntitySim *s, const LevelEntities *le, const EntityTables *t, const Level *lv, int camX,
                          int camY) {
    spawn_window(s, le, t, lv, camX - 0x96, camX + 0x1d6, camY - 0x96, camY + 0x15e);
}

static void spawn_edge(EntitySim *s, const LevelEntities *le, const EntityTables *t, const Level *lv, int cx,
                       int cy, u32 edge) {
    switch (edge & 3) {
    case 0: spawn_window(s, le, t, lv, cx - 0x96, cx - 0x40, cy - 0x96, cy + 0x15e); break;
    case 1: spawn_window(s, le, t, lv, cx + 0x180, cx + 0x1d6, cy - 0x96, cy + 0x15e); break;
    case 2: spawn_window(s, le, t, lv, cx - 0x96, cx + 0x1d6, cy - 0x96, cy - 0x40); break;
    default: spawn_window(s, le, t, lv, cx - 0x96, cx + 0x1d6, cy + 0x108, cy + 0x15e); break;
    }
}

/* FUN_00417790: two screen edges per tick, `call table[frame & 3]` then
 * `jmp table[(frame + 1) & 3]` (the decompiler showed only the second). */
static void spawn_edges(EntitySim *s, const LevelEntities *le, const EntityTables *t, const Level *lv, int cx,
                        int cy) {
    spawn_edge(s, le, t, lv, cx, cy, s->frameCounter);
    spawn_edge(s, le, t, lv, cx, cy, s->frameCounter + 1);
}

/* ── Update ─────────────────────────────────────────────────────────────── */

/* FUN_004183c1: also run on a partner slot that is already free (its SEN
 * flag pointer is still there and gets cleared again) */
static void despawn(EntitySim *s, int i) {
    Entity *e = &s->e[i];
    if (e->sen >= 0 && e->sen < s->numSen) s->spawned[e->sen] = false;
    else if (e->sen <= -2 && e->sen > -2 - 32 && s->lv)
        listed_flags(s, s->lv->exeIndex == 3 ? 0 : 2)[-2 - e->sen] = 0;
    e->type = -1;
}

/* FUN_0041834c: inside [camX-300, camX+620] x [camY-300, camY+500]? */
static bool in_range(const Entity *e, int cx, int cy) {
    return e->x >= cx - 300 && e->x <= cx + 620 && e->y >= cy - 300 && e->y <= cy + 500;
}

/* ── Handlers ───────────────────────────────────────────────────────────── */

/* `add [edi+4], v` / `add [edi+0xa], v`: positions are 16.16 at +4 / +0xa, but
 * the integer is read as a dword at +6 / +0xc. The add only reaches its low
 * word, so an entity that goes negative this way reads as 65535, not -1. */
static void ent_addx(Entity *e, i32 v) {
    u32 w = (((u32)e->x & 0xffff) << 16 | e->xf) + (u32)v;
    e->xf = (u16)w;
    e->x = (i32)(((u32)e->x & 0xffff0000u) | (w >> 16));
}
static void ent_addy(Entity *e, i32 v) {
    u32 w = (((u32)e->y & 0xffff) << 16 | e->yf) + (u32)v;
    e->yf = (u16)w;
    e->y = (i32)(((u32)e->y & 0xffff0000u) | (w >> 16));
}
static void ent_move(Entity *e) { /* x += vx, y += vy */
    ent_addx(e, e->vx);
    ent_addy(e, e->vy);
}

/* FUN_004188b0: load the step at v54 (restart at 1 on 0xFF) */
static void path_load(Entity *e, const u8 *sc) {
    if (sc[e->v54] == 0xff) e->v54 = 1;
    e->vx = (i8)sc[e->v54 + 1];
    e->vy = (i8)sc[e->v54 + 2];
    e->v5c = 0;
}

/* FUN_0041884e: byte path script; byte 0 = step duration, then 3-byte steps
 * {?, vx, vy} in half pixels per tick. */
static void path_move(Entity *e, const u8 *sc) {
    if (e->v54 == 0) {
        e->vx = e->vy = 0;
        e->v54++;
        path_load(e, sc);
    }
    e->v5c++;
    if ((u8)sc[0] < (u8)e->v5c) {
        e->v54 += 3;
        path_load(e, sc);
    }
    i32 dx = e->vx * 0x8000;
    if (e->mirror) dx = -dx;
    ent_addx(e, -dx);
    ent_addy(e, e->vy * 0x8000);
}

/* Hit range used for player collision this tick (0x435130 / 0x435134):
 * computed before the handler, which may extend it (Roman sword reach). */
typedef struct { i32 left, right; } HitRange;

/* FUN_004156d5: wall probe (raw COL value 2 in any of three tiles up from
 * y - 8). The left probe is width/2 to the left; the right one is half of
 * [esi+0x64] to the right - for entities ESI still points at a player
 * struct (the nearest-player search, the collision test), whose width
 * player_update keeps at 0x1c: so 14 px, whatever `width` is. */
static void ent_walls(const Level *lv, int x, int y, int width, bool *l, bool *r) {
    int py = y - 8;
    if (py < 0) py = 0;
    int lx = x - (width >> 1);
    if (lx < 0) lx = 0;
    int rx = x + (0x1c >> 1);
    *l = *r = false;
    for (int k = 0; k < 3; k++) {
        if (py - k * 16 >= 0 && level_col(lv, lx >> 4, (py - k * 16) >> 4) == 2) *l = true;
        if (py - k * 16 >= 0 && level_col(lv, rx >> 4, (py - k * 16) >> 4) == 2) *r = true;
    }
}

/* FUN_00415800: the ground probe as entities call it (x clamped to the
 * level, y to 0; the raw probe is only ever called through it) */
static int probe_class(const Level *lv, int x, int y, int *cls) {
    if (x < 0) x = 0;
    if (x > lv->widthPx - 1) x = lv->widthPx - 1;
    if (y < 0) y = 0;
    return ground_delta_class(lv, x, y, cls);
}

static int probe(const Level *lv, int x, int y) { return probe_class(lv, x, y, NULL); }

/* FUN_00415bb5: stick to the ground, falling at most 8 px per tick */
static void ent_ground_snap(const Level *lv, Entity *e) {
    int d = probe(lv, e->x, e->y);
    if (d > 0x10) d = 8;
    e->y += d;
}

static bool *player_found_flag(EntitySim *s);

/* FUN_004186b3 / FUN_004186dc: nearest player within 16 px vertically */
static bool nearest_player_s(EntitySim *s, const Entity *e, const Player *pl, int *dist, int *px) {
    *dist = 0x1000;
    *px = 0;
    if (!pl || pl->absent) return false;
    int dy = (pl->y >> 16) - e->y;
    if (dy < 0) dy = -dy;
    if (dy >= 0x10) return false;
    int dx = (pl->x >> 16) - e->x;
    if (dx < 0) dx = -dx;
    if (dx <= *dist) {
        *dist = dx;
        *px = pl->x >> 16;
        if (s) *player_found_flag(s) = true;
    }
    return *px != 0;
}
#define nearest_player(e, pl, dist, px) nearest_player_s(s, e, pl, dist, px)

/* Patrol step shared by the Roman walk states (jt_43b898_0 and friends):
 * `step` px ahead unless a wall, a drop 16 px further on, a class-6 tile or
 * the patrol bound stops it; then back to where it was and turn round.
 * Returns false when it turned. */
static bool roman_step(const Level *lv, Entity *e, int oldX, int oldY, int step, bool wl, bool wr) {
    int cls;
    if (!e->mirror) {
        if (!wr) {
            e->x += step;
            int d = probe_class(lv, e->x + 0x10, e->y, &cls);
            if (d < 9 && cls != 6 && e->x < e->right) return true;
        }
        e->x = oldX;
        e->y = oldY;
        e->mirror = true;
    } else {
        if (!wl) {
            e->x -= step;
            int d = probe_class(lv, e->x - 0x10, e->y, &cls);
            if (d < 9 && cls != 6 && e->left < e->x) return true;
        }
        e->x = oldX;
        e->y = oldY;
        e->mirror = false;
    }
    return false;
}

static void roman_walk(EntitySim *s, const Level *lv, Entity *e, int oldX, int oldY) {
    if ((s->frameCounter & 3) == 0 && ++e->v4c > 6) e->v4c = 0;
    bool wl, wr;
    ent_walls(lv, e->x, e->y, 0x20, &wl, &wr);
    roman_step(lv, e, oldX, oldY, 1, wl, wr);
}

/* ent_update_01 (types 1-3, 6-8): Roman soldier */
static void roman(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e, Player *pl, HitRange *hr) {
    int dist, px;
    if (e->right != e->left) {
        int oldX = e->x, oldY = e->y;
        ent_ground_snap(lv, e);
        if (e->senByte7 == 2) {
            /* Charging Roman (table 0x43b8a0): patrols 80 px further each way
             * and runs at 1.5 px/tick at a player level with him on the side
             * he faces. The animation is restarted every tick. */
            if (e->v58 == 0) e->v58 = 2;
            if (e->v50 != 1) {
                e->left -= 0x50;
                e->right += 0x50;
                e->v50 = 1;
            }
            e->state = 0; /* FUN_00419d97 */
            e->v54 = 0;
            if (pl) {
                int dy = (pl->y >> 16) - e->y;
                if (dy < 0) dy = -dy;
                if (dy <= 0xf) {
                    e->v54 |= (pl->x >> 16) - e->x < 0 ? 1 : 2;
                    e->state = 1;
                }
            }
            bool charge = e->state == 1 && (e->v54 & (e->mirror ? 1 : 2));
            int ty = e->type - 1;
            e->hitW = charge ? 0x6a : 0x18;
            ent_set_anim(t, e, ty >= 0 && ty < 8 ? exe_i32(t, (charge ? 0x43b8a8u : 0x43b8c8u) + (u32)ty * 4) : 8);
            if ((s->frameCounter & 3) == 0 && ++e->v4c > 6) e->v4c = 0;
            bool wl, wr;
            ent_walls(lv, e->x, e->y, 0x20, &wl, &wr);
            if (!charge) {
                roman_step(lv, e, oldX, oldY, 1, wl, wr);
                return;
            }
            if (wl) { /* (the left wall flag stops the charge whichever way he runs) */
                e->x = oldX;
                e->y = oldY;
                e->mirror = false;
            } else {
                roman_step(lv, e, oldX, oldY, e->v58, wl, wr);
            }
            e->v58--;
            return;
        }
        if (e->state == 0) { /* jt_43b898_0: walk, attack when 50..60 px away */
            nearest_player(e, pl, &dist, &px);
            if (dist < 0x32 || dist > 0x3c) {
                roman_walk(s, lv, e, oldX, oldY);
            } else {
                e->state = 1;
                e->mirror = px < e->x;
                ent_set_anim(t, e, e->animId + 1);
            }
        } else { /* jt_43b898_1: attack until the animation holds */
            e->v4c = 0;
            if (e->animIndex != 0) {
                if (!e->mirror) hr->right += 0x34;
                else hr->left -= 0x34;
            }
            if (e->animCtl == -2) {
                e->state = 0;
                ent_set_anim(t, e, e->animId - 1);
            }
        }
        return;
    }
    /* stationary guard */
    if (e->v54 != 1) {
        ent_set_anim(t, e, 0xe2);
        e->v54 = 1;
    }
    ent_ground_snap(lv, e);
    if (e->v4c == 1) {
        if (e->animCtl == -2) {
            ent_set_anim(t, e, 0xe2);
            e->v50 = 100;
            e->hitW = 0x1e;
            e->v4c = 2;
        }
    } else if (e->v4c != 2) {
        if (nearest_player(e, pl, &dist, &px)) {
            e->mirror = !(e->x < px);
            if (dist < 0x42) {
                e->v4c = 1;
                ent_set_anim(t, e, 0xe1);
                e->hitW = 0x73;
            }
        }
    } else if (--e->v50 == 0) {
        e->v4c = 0;
        ent_set_anim(t, e, 0xe2);
    }
}

/* FUN_00418026: create a dynamic entity (no SEN record). The slot keeps its
 * position fractions, SEN byte 7 and spawn point from the previous occupant. */
static Entity *spawn_dynamic(EntitySim *s, const EntityTables *t, int type, int x, int y) {
    type &= 0xffff;
    if (type >= t->numTypes || t->types[type].handler == 0xffffffffu) return NULL;
    for (int i = 0; i < ENT_SLOTS; i++) {
        Entity *e = &s->e[i];
        if (e->type != -1) continue;
        e->x = (i16)x;
        e->y = (i16)y;
        e->left = e->right = 0;
        e->mirror = false;
        ent_setup(e, t, type);
        ent_set_anim(t, e, (int)t->types[type].anim);
        e->sen = -1;
        e->partner = -1;
        return e;
    }
    return NULL;
}

Entity *entsim_spawn(EntitySim *s, const EntityTables *t, int type, int x, int y) {
    return spawn_dynamic(s, t, type, x, y);
}

static void ent_free(Entity *e) { e->type = -1; }

/* The thing that flies off after a knock-out: up at 4 px/tick, 2 px/tick away
 * from the player. */
static void fling(Entity *n, const Player *pl) {
    n->vy = -4;
    n->mirror = true;
    n->vx = 2;
    if (pl->facingLeft) {
        n->mirror = false;
        n->vx = -2;
    }
}

/* FUN_0041ee6e (helmet 0x73) / FUN_0041ef24 (0x74): Roman knocked out ->
 * flying body, impact, score text, helmet */
static void roman_death_as(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl, int helmet) {
    int x = e->x, y = e->y;
    Entity *b = spawn_dynamic(s, t, 0x7e, x, y);
    if (b) {
        b->vy = -0x18000;
        b->mirror = true;
        b->vx = 0x10000;
        if (pl->facingLeft) {
            b->mirror = false;
            b->vx = -0x10000;
        }
    }
    spawn_dynamic(s, t, 0x7d, x, y);
    spawn_dynamic(s, t, 0x80, x, y - 0x20);
    Entity *h = spawn_dynamic(s, t, helmet, x, y);
    if (h) fling(h, pl);
    ent_free(e);
}

static void roman_death(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    roman_death_as(s, t, e, pl, 0x73);
}

/* FUN_0041eec1: score text and a flying `type`, gone */
static void fly_away(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl, int type) {
    spawn_dynamic(s, t, 0x80, e->x, e->y - 0x20);
    Entity *n = spawn_dynamic(s, t, type, e->x, e->y);
    if (n) fling(n, pl);
    ent_free(e);
}

/* FUN_0041f198: the same, after turning the (now free) slot's own speed and
 * facing away from the player; some callers go on to read them. */
static void knockout(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl, int type) {
    e->vy = -0x18000;
    e->mirror = true;
    e->vx = 0x10000;
    if (pl->facingLeft) {
        e->mirror = false;
        e->vx = -0x10000;
    }
    fly_away(s, t, e, pl, type);
}

/* Feathers: a table of {dx, dy, vx, vy} ending in -1 */
static void feathers(EntitySim *s, const EntityTables *t, int x, int y, u32 table, int type, bool alternate) {
    bool m = true;
    for (int k = 0; k < 16; k++) {
        u32 a = table + (u32)k * 16;
        if (exe_i32(t, a) == -1) break;
        Entity *n = spawn_dynamic(s, t, type, x + exe_i32(t, a), y + exe_i32(t, a + 4));
        if (!n) continue;
        n->vx = exe_i32(t, a + 8);
        n->vy = exe_i32(t, a + 12);
        n->v4c = 0x78;
        n->mirror = m;
        if (alternate) m = !m;
    }
}

/* FUN_00417b67: BANK remembers the spawn position of what was taken */
static void memo_take(EntitySim *s, const Entity *e) {
    if (s->game && s->lv && s->lv->exeIndex == 8) game_memo_take(s->game, e->spawnX, e->spawnY);
}

/* ── Awards (FUN_0041eb9d ...) ── */
static void memo_take(EntitySim *s, const Entity *e);
static void award_coin(EntitySim *s, const Entity *e, Player *p) { /* FUN_0041eb9d */
    memo_take(s, e);
    p->score += 100;
    p->sounds |= SOUND(FX_COIN);
    p->coins++;
}
static void award_star(Player *p) { /* FUN_0041ebcf */
    p->score += 100;
    p->sounds |= SOUND(FX_STAR);
    if (++p->stars == 10) p->sounds |= SOUND(FX_BONUS);
}
static void award_health(Player *p) {                                       /* FUN_0041ec3a */
    p->items++;
    p->sounds |= SOUND(FX_BONUS);
    p->health += 0xf;
    if (p->health > 0x28) p->health = 0x28;
    p->score += 100;
}
static void award_life(Player *p) { /* FUN_0041ec17 */
    p->sounds |= SOUND(FX_LIFE);
    p->lives++;
    p->items++;
    p->score += 100;
}
static void award_potion(Player *p) { player_drink_potion(p); }           /* FUN_0041ec81 */

/* FUN_0041eb7e: collected -> sparkle 0x8e where it was */
static void collected(EntitySim *s, const EntityTables *t, Entity *e) {
    int x = e->x, y = e->y;
    ent_free(e);
    spawn_dynamic(s, t, 0x8e, x, y);
}

/* ent_hit_63: bonus block punched -> bounce, award by SEN byte 7, icon */
static void bonus_block_hit(EntitySim *s, EntityTables *t, Entity *e, Player *pl) {
    e->state = 1;
    e->v4c = 0;
    e->onHit = 0x41ed41u; /* ent_hit_09: inert until the bounce ends */
    int icon;
    switch (e->senByte7 & 7) {
    case 0: award_coin(s, e, pl); icon = 0xa9; break;
    case 1: award_star(pl); icon = 0xa8; break;
    case 2: memo_take(s, e); award_health(pl); icon = 0xaa; break;
    case 3: award_life(pl); icon = 0xa5; break;
    case 4:
        award_potion(pl);
        anim_poke(t, 0x43a3b8u, pl->character == 0 ? 0xe : 8); /* Obelix's struct is 0x432e90 */
        icon = 0xa6;
        break;
    case 5: e->state = 2; award_coin(s, e, pl); icon = 0xa9; break;
    default: return;
    }
    spawn_dynamic(s, t, icon, e->x, e->y);
}

/* The onHit routines (+0x68), called by the player's attack. `dec hp; js/je`
 * and `dec hp; jle` both mean: not yet at zero -> still standing. */
static void ent_on_hit(EntitySim *s, EntityTables *t, Entity *e, Player *pl) {
    int x = e->x, y = e->y;
    switch (e->onHit) {
    case 0x41f09fu: bonus_block_hit(s, t, e, pl); break;
    case 0x41ed42u: /* ent_hit_25: Roman in a bush -> a real Roman (110) jumps out */
        if (--e->hp > 0) break;
        e->update = 0x41aef4u;
        e->onCollide = 0x41eab5u;
        e->onHit = 0x41ed41u;
        ent_set_anim(t, e, 0x29);
        spawn_dynamic(s, t, 0x6e, e->x, e->y);
        break;
    case 0x41efdau: { /* ent_hit_33: boar knocked out, flies off */
        if (--e->hp > 0) break;
        pl->score += e->score;
        Entity *b = spawn_dynamic(s, t, 0x93, e->x, e->y);
        if (b) fling(b, pl);
        ent_free(e);
        break;
    }
    case 0x41edfdu: /* ent_hit_01: Romans */
        if (--e->hp > 0) break;
        memo_take(s, e);
        pl->score += e->score;
        roman_death(s, t, e, pl);
        break;
    case 0x41e800u: /* ent_hit_18 */
        if (--e->hp > 0) break;
        pl->score += e->score;
        fly_away(s, t, e, pl, 0xb6);
        break;
    case 0x41e879u: /* ent_hit_19: seagull -> feathers */
        if (!t->cartridge) pl->sounds |= SOUND(FX_BIRD);
        knockout(s, t, e, pl, 0xb9);
        feathers(s, t, x, y, 0x43c1c0u, 0xba, true);
        pl->score += e->score;
        break;
    case 0x41e925u: /* ent_hit_39 */
        if (e->v4c == 2) break;
        if (--e->hp > 0) {
            ent_set_anim(t, e, 0x6f);
        } else {
            ent_set_anim(t, e, 0x70);
            e->v4c = 2;
        }
        break;
    case 0x41e9a4u: /* ent_hit_26: the trunk breaks, a Roman (110) stands behind it */
        if (--e->hp > 0) break;
        knockout(s, t, e, pl, 0xb2);
        spawn_dynamic(s, t, 0x6e, x - (e->mirror ? -0x18 : 0x18), y + 2); /* FUN_004188e8 on the turned slot */
        pl->score += e->score;
        break;
    case 0x41e9f4u: /* ent_hit_41: eagle */
        if (!t->cartridge) pl->sounds |= SOUND(FX_BIRD);
        if (e->frame == 0xb) break;
        if (--e->hp > 0) {
            e->state = 2;
            ent_set_anim(t, e, 0x53);
            break;
        }
        feathers(s, t, x, y, 0x43c220u, 0x92, false);
        pl->score += e->score;
        knockout(s, t, e, pl, 0xb3);
        break;
    case 0x41ed84u: /* ent_hit_30 */
        if (--e->hp > 0) break;
        pl->score += e->score;
        fly_away(s, t, e, pl, 0xb1);
        break;
    case 0x41ee2bu: /* ent_hit_27 */
        if (--e->hp > 0) break;
        pl->score += e->score;
        fly_away(s, t, e, pl, 0x73);
        break;
    case 0x41ee47u: /* ent_hit_60: centurion */
        if (--e->hp > 0) {
            ent_set_anim(t, e, 0x32);
            e->state = 2;
            break;
        }
        pl->score += e->score;
        roman_death_as(s, t, e, pl, 0x74);
        break;
    case 0x41f03eu: /* ent_hit_11: fish, flies off itself */
    case 0x41e705u: /* ent_hit_183 */
        spawn_dynamic(s, t, 0x80, x, y - 0x20);
        if (e->onHit == 0x41f03eu) e->depth = 1;
        pl->score += e->score;
        fling(e, pl);
        e->update = 0x41b077u;
        e->onCollide = 0x41eab5u;
        e->onHit = 0x41ed41u;
        break;
    case 0x41f15bu: /* ent_hit_22: bandit */
        if (--e->hp <= 0) {
            pl->score += e->score;
            knockout(s, t, e, pl, 0xaf);
        } else if (e->state != 5) {
            e->state = 5;
            ent_set_anim(t, e, 0x38);
        }
        break;
    case 0x41f287u: /* ent_hit_74: guard */
        if (--e->hp <= 0) knockout(s, t, e, pl, 0xb4);
        break;
    case 0x41f29cu: /* ent_hit_04 */
        if (--e->hp > 0) {
            e->v54 = pl->facingLeft;
            e->state = 3;
            ent_set_anim(t, e, 0x7d);
        } else {
            roman_death(s, t, e, pl);
        }
        break;
    case 0x41f2c3u: /* ent_hit_70: dog */
        if (e->animId == 0x86) {
            ent_set_anim(t, e, 0x87);
            e->onHit = 0x41ed41u;
        }
        break;
    case 0x41f2f0u: /* ent_hit_79: floating wood, punched towards the other side */
        if (e->v4c != 0) break;
        if (pl->facingLeft == e->mirror) break;
        e->mirror = pl->facingLeft;
        e->v4c = 0x1b;
        e->state = 2;
        break;
    case 0x41f34au: /* ent_hit_14: pirate */
        if (--e->hp <= 0) knockout(s, t, e, pl, 0xbc);
        break;
    case 0x41f35fu: /* ent_hit_23: its column of 5 blocking tiles goes with it */
        if (--e->hp > 0) {
            e->state = 3;
            ent_set_anim(t, e, 0x1b);
            break;
        }
        for (int k = 0, ty = (int)((u32)e->y >> 4); k < 5 && ty >= 0; k++, ty--)
            level_col_set(s->lv, (int)((u32)e->v4c >> 4), ty, 0);
        knockout(s, t, e, pl, 0xbe);
        break;
    case 0x41f3bdu: /* ent_hit_76 */
        if (--e->hp > 0) {
            e->state = 2;
            ent_set_anim(t, e, 0x8f);
        } else {
            knockout(s, t, e, pl, 0xbf);
        }
        break;
    case 0x41f3e3u: /* ent_hit_31: sack */
        if (e->animId != 0xb7) ent_set_anim(t, e, 0xb7);
        break;
    case 0x41f3fdu: /* ent_hit_89: catapult Roman: counts for PALACE's goal, his catapult stops */
        if (--e->hp > 0) break;
        if (s->game) s->game->objective++;
        if (e->partner >= 0) s->e[e->partner].hp = 0;
        for (int k = 0; k < 8; k++) { /* table 0x43c33c: {x from, x to, flag} */
            i32 lo = exe_i32(t, 0x43c33cu + (u32)k * 12);
            if (lo < 0) break;
            if (e->x >= lo && e->x <= exe_i32(t, 0x43c340u + (u32)k * 12)) {
                u32 flag = (u32)exe_i32(t, 0x43c344u + (u32)k * 12);
                if (flag >= 0x432388u && flag <= 0x432394u) s->palaceFlag[(flag - 0x432388u) / 4] = 0;
            }
        }
        roman_death(s, t, e, pl);
        break;
    default: break; /* 0x41ed41: inert */
    }
}

/* FUN_004182c7: entities with flags resist hits from a player who is
 * punching/jumping/falling below them. Returns true when the hit counts. */
static bool hit_allowed(const Entity *e, const Player *pl) {
    if (pl->state != PS_PUNCH && pl->state != PS_JUMP && pl->state != PS_FALL) return true;
    return !((pl->y >> 16) > e->y);
}

/* FUN_0041368d: the player's attack. charged = the full punch (52 px reach,
 * one-hit knock-out), else 40 px. */
static bool attack_entity(EntitySim *s, Player *pl, bool charged) {
    EntityTables *t = (EntityTables *)s->t;
    int px = pl->x >> 16, py = pl->y >> 16;
    /* PAL running jump punches connect further out for Obelix. Sweep
     * the forward interval before choosing between adjacent targets so a
     * crate behind the player cannot mask the next one. */
    bool palAir = pl->snes && !charged && (pl->state == PS_JUMP || pl->state == PS_FALL);
    int reach = charged ? 52 : palAir ? (pl->character ? 26 : 50) : 40;
    Entity *best = NULL;
    u32 bestDx = 0xffffffffu;
    for (int i = 0; i < ENT_SLOTS; i++) {
        Entity *e = &s->e[i];
        if (e->type == -1 || e->onHit == 0x41ed41u) continue;
        int top = e->y - (e->hitH >> 1);
        if (e->type == 0x3f || e->type == 0x29) top += 0x10;
        if (top <= py && py <= top + 0x30) {
            int dx = e->x - px;
            if (palAir) {
                int forward = pl->facingLeft ? -dx : dx;
                int behind = pl->character ? 1 : 0;
                if (forward < -behind || forward > reach + e->hitW / 2) continue;
            }
            u32 adx = (u32)(dx < 0 ? -dx : dx);
            if (adx <= bestDx) {
                bestDx = adx;
                best = e;
            }
        }
    }
    if (!best) return false;
    int l, r;
    if (pl->facingLeft) {
        l = px - reach;
        r = px;
    } else {
        l = px;
        r = px + reach;
    }
    int c = best->x + (best->hitW >> 1);
    if (!(l <= c && c - (best->hitW >> 1) * 2 <= r)) return false;
    if (best->flags && !hit_allowed(best, pl)) return false;
    if (charged) best->hp = 0;
    /* The cartridge distinguishes hitting a block from striking an enemy. */
    if (t->cartridge && best->onHit != 0x41f09fu)
        pl->sounds |= SOUND(charged ? FX_CHARGED_PUNCH : FX_PUNCH);
    else
        pl->sounds |= SOUND(FX_HIT);
    ent_on_hit(s, t, best, pl);
    /* the star where the entity is after its hit routine (0x413789) */
    spawn_dynamic(s, t, 0x7c, best->x, best->y - best->hitH + 0x10);
    return true;
}

/* FUN_004137b8 / FUN_004138c8: only a released wind-up can break
 * scenery. Test the centre of the target up to 48 px in front. */
static void attack_scenery(EntitySim *s, Player *pl) {
    Level *lv = s->lv;
    Game *g = s->game;
    int px = pl->x >> 16, py = pl->y >> 16;
    for (int i = 0; i < lv->numTargets; i++) {
        Breakable *b = &lv->targets[i];
        int x = b->x + 32, dx = pl->facingLeft ? px - x : x - px;
        if (b->broken || dx < 0 || dx > 48) continue;
        int type = b->reward, y;
        if (g->level == 23) {
            if (py != b->y + 112) continue;
            y = py - ((type == 68 || type == 69) ? 32 : 0);
            if (type == 104) g->objective++;
        } else {
            if (py < b->y + 32 || py > b->y + 64) continue;
            g->vaultBroken |= 1u << i;
            y = b->y + (type == 68 ? 32 : 0);
            if (g->vaultBroken == (1u << VAULT_BLOCKS) - 1) {
                type = 134;
                y += 16;
                lv->vaultOpen = true;
                g->objective++;
            }
        }
        pl->sounds |= SOUND(g->level == 23 && !s->t->cartridge ? FX_HIT : FX_SAFE);
        b->broken = true;
        Entity *e = spawn_dynamic(s, s->t, type, x, y);
        if (e && type == 22) {
            e->senByte7 = 1;
            e->left = 80;
            e->right = 368;
        }
        return;
    }
}

static bool player_attack(void *ctx, Player *pl, bool charged) {
    EntitySim *s = ctx;
    bool hit = attack_entity(s, pl, charged);
    /* 0x4126a6: check scenery even if we also struck an enemy. The
     * potion uses the full-strength entity test alone (0x413615). */
    if (charged && pl->state == PS_PUNCH && !pl->superPunch && s->game && s->lv->numTargets)
        attack_scenery(s, pl);
    return hit;
}

void entsim_attach_player(EntitySim *s, Player *p, const EntityTables *t, const LevelEntities *le, Level *lv) {
    s->t = t;
    s->le = le;
    s->lv = lv;
    p->attack = player_attack;
    p->attackCtx = s;
}

/* FUN_0041864d: a player within 15 px vertically overlapping [left, right] */
static bool player_in_bounds(const Entity *e, const Player *pl) {
    if (!pl) return false;
    int dy = (pl->y >> 16) - e->y;
    if (dy < 0) dy = -dy;
    if (dy > 0xf) return false;
    int hw = pl->width >> 1, x = (pl->x >> 16) + hw;
    return x >= e->left && x - hw * 2 <= e->right;
}

/* FUN_0041a5e7: ... and face them */
static bool bush_sees_player(Entity *e, const Player *pl) {
    if (!player_in_bounds(e, pl)) return false;
    e->mirror = !((pl->x >> 16) >= e->x);
    return true;
}

/* ── Boat (types 35/36, FUN_0041a7b8; CROSSING and LAKE) ── */

static void pl_set_x(Player *p, int x) { p->x = (x << 16) | (p->x & 0xffff); }

/* FUN_0041aa7c: player standing on the deck -> offer it as ground */
static bool boat_on(const Entity *e, Player *pl) {
    int d = (e->y - e->hitH) - (pl->y >> 16);
    if (d < -0x10 || d > 0x10) return false;
    int hw = (int)((u32)e->hitW >> 1), l = e->x - hw, px = pl->x >> 16;
    if (px < l || px > l + hw * 2) return false;
    pl->platDelta = d - 1;
    return true;
}

/* FUN_0041a9c8: the boat carries the player right by 1 px per tick */
static void boat_move(Entity *e, Player *pl) {
    if (pl->state == PS_DEAD) return;
    int px = (pl->x >> 16) + 1;
    if (px >= e->x) e->x = px;
    else px = e->x;
    if (px < e->v4c) e->x = px = e->v4c;
    pl_set_x(pl, px);
}

/* FUN_0041aa02: float on the water surface. Returns the probed tile byte
 * (0x43405c), which tilts the boat. */
static int boat_float(const Level *lv, Entity *e) {
    int raw = (e->x >= 0 && e->y >= 0) ? level_col(lv, e->x >> 4, e->y >> 4) : 0;
    int d = probe(lv, e->x, e->y);
    if (d >= 0) {
        e->vy += 0x1000;
        ent_addy(e, e->vy);
    } else {
        e->y += d;
        e->vy = d << 13;
    }
    return raw;
}

/* FUN_0041aac2: boat frame from the tile shape (or its bobbing speed); the
 * player aboard is drawn as the rowing sprite (bank 0x2c, Asterix 0xc2) */
static void boat_sprite(const EntityTables *t, Entity *e, Player *pl, int raw) {
    int f = t->boatTileFrame[raw & 0x1f];
    if (f < 0) {
        for (int k = 0; k < 7; k++) {
            f = t->boatVyFrame[k][1];
            if (e->vy >= t->boatVyFrame[k][0]) break;
        }
    }
    e->animIndex = f;
    if ((pl->y >> 16) < e->y - 0xc || pl->state == PS_PUNCH || pl->animLock != 0) return;
    if (e->state < 1 || e->state > 2) return;
    pl->anim.frame = f;
    pl->anim.bank = pl->character == 0 ? 0x2c : 0x2c + 0x96;
    pl->facingLeft = false;
    pl->lastDelta = 1;
}

static void boat(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e, Player *pl) {
    if (pl->state == PS_DEAD) return;
    e->v50 = 0;
    e->animDelay = 0x7f;
    int x0 = e->x, raw;
    switch (e->state) {
    case 0: /* at the shore: the player cannot pass it; boarding starts the trip */
        s->camMode = 0;
        if (e->x < (pl->x >> 16)) pl_set_x(pl, e->x);
        e->v4c = e->x;
        e->animIndex = 3;
        if (boat_on(e, pl)) e->state = 1;
        break;
    case 1: /* boarded (two players: waits up to 64 px for the other boat) */
        s->camMode = 0;
        e->state = 2; /* one player */
        boat_move(e, pl);
        raw = boat_float(lv, e);
        if ((pl->y >> 16) > e->y - 6) pl->y = ((e->y - 6) << 16) | (pl->y & 0xffff);
        e->v50 = boat_on(e, pl);
        boat_sprite(t, e, pl, raw);
        if (pl->state == PS_CROUCH) {
            pl->state = PS_STAND;
            pl->stateFrames = 0;
        }
        break;
    case 2: { /* sailing: the camera scrolls; rocks hurt and push back */
        s->camMode = 1;
        boat_move(e, pl);
        raw = boat_float(lv, e);
        if ((pl->y >> 16) > e->y - 6) pl->y = ((e->y - 6) << 16) | (pl->y & 0xffff);
        e->v50 = boat_on(e, pl);
        if (e->v50 && e->x >= 0 && e->y >= 0 && (level_col(lv, (e->x >> 4) + 1, e->y >> 4) & 0x1f) == 2) {
            player_damage(pl, 10, s->difficulty);
            e->x = x0;
            pl_set_x(pl, x0);
            if (x0 <= s->camX) pl->outOfPlay = 3; /* crushed by the scrolling screen */
        }
        boat_sprite(t, e, pl, raw);
        /* FUN_0041aa34: landing spots */
        const i32 (*stops)[2] = t->boatStops[lv->exeIndex == 1 ? 0 : 1];
        for (int k = 0; k < 8; k++)
            if ((int)((u32)e->x >> 3) == stops[k][0] && (int)((u32)e->y >> 3) == stops[k][1]) {
                e->state = 3;
                break;
            }
        break;
    }
    default: /* 3: arrived */
        s->camMode = 0;
        e->animIndex = 3;
        boat_on(e, pl);
        break;
    }
}


static void pl_set_y(Player *p, int y) { p->y = (i32)((u32)y << 16 | ((u32)p->y & 0xffff)); }

/* FUN_00415c39 / FUN_00415c4e: offer the entity's top (hitH above its
 * position) as ground to a player within 16 px of it */
static void platform_offer(const Entity *e, Player *pl) {
    if (!pl) return;
    int d = (e->y - e->hitH) - (pl->y >> 16);
    if (d < -0x10 || d > 0x10) return;
    int hw = (int)((u32)e->hitW >> 1), l = e->x - hw, px = pl->x >> 16;
    if (px >= l && px <= l + hw * 2) pl->platDelta = d;
}

/* FUN_00415bd3: a rolling barrel carries whoever stands on its top (32 px up).
 * It is run for both player structs, in the game or not. */
static void barrel_carry(EntitySim *s, Entity *e, Player *pl) {
    int hw = (int)((u32)e->hitW >> 1), l = e->x - hw;
    if (pl && pl->outOfPlay != 2) {
        int d = (e->y - 0x20) - (pl->y >> 16), px = pl->x >> 16;
        if (pl->state != PS_JUMP && d >= -0x10 && d <= 0x10 && px >= l && px <= l + hw * 2) {
            pl->platDelta = d;
            pl_set_x(pl, px - (e->v58 - e->x));
            pl_set_y(pl, e->y - 0x20);
        }
        player_screen_clamp(pl, s->camX, s->screenW ? s->screenW : 320);
    }
    int d = (e->y - 0x20) - s->ghostY;
    if (d >= -0x10 && d <= 0x10 && s->ghostX >= l && s->ghostX <= l + hw * 2) {
        s->ghostX -= e->v58 - e->x;
        s->ghostY = e->y - 0x20;
    }
    if (s->ghostX <= s->camX || s->ghostX >= s->camX + 0x140) s->ghostX = s->ghostPrevX;
}

/* Types 147, 175, 177-180, 182, 185, 188, 190, 191 and whatever was knocked
 * out with update = 0x41b077: fly off the top of the screen */
static void fly_off(const EntitySim *s, Entity *e) {
    e->x += e->vx;
    e->y += e->vy;
    if (e->y <= s->camY - 0x40) ent_free(e);
}

/* ent_update_41: eagle. SEN byte 7 picks its way: 0 dives through the
 * screen once the camera reaches it, 1 circles. State 2 = just hit: the
 * flinch animation plays while it carries on. */
static void eagle(EntitySim *s, const EntityTables *t, Entity *e) {
    if (e->v50 == 0) {
        e->state = e->senByte7;
        e->v50++;
    }
    switch (e->state) {
    case 0:
        if (e->v4c == 0) {
            if (e->mirror ? e->x < s->camX : e->x >= s->camX) { /* on the wrong side: stays away */
                e->v4c = 2;
                ent_set_anim(t, e, 0x52);
                e->onCollide = 0x41eab5u;
                e->onHit = 0x41ed41u;
                break;
            }
            e->vx = e->mirror ? -0x10000 : 0x10000;
            e->vy = 0x20000;
            e->v4c++;
            ent_set_anim(t, e, 0x51);
            e->onCollide = 0x41eae3u;
            e->onHit = 0x41e9f4u;
        } else if (e->v4c == 1) {
            ent_move(e);
            e->vy -= 0x700;
            e->vx += e->mirror ? -0x280 : 0x280;
            if (e->y < s->camY) {
                ent_set_anim(t, e, 0x52);
                e->v4c++;
                e->onCollide = 0x41eab5u;
                e->onHit = 0x41ed41u;
            }
        }
        break;
    case 1: {
        i32 a = e->vx, b = e->vy;
        bool turn = true;
        switch (e->v4c) {
        case 0:
            e->y += 0x18;
            e->x += 0x10;
            e->v4c = 4;
            e->vx = 0x20000;
            e->vy = 0;
            ent_set_anim(t, e, 0x51);
            break;
        case 1:
            a -= 0xa00; b -= 0xa00;
            if (b > 0) turn = false;
            else { e->vx = -0x20000; e->vy = 0; e->v4c++; }
            break;
        case 2:
            b -= 0xa00; a += 0xa00;
            if (a < 0) turn = false;
            else { e->vx = 0; e->vy = -0x20000; e->v4c++; }
            break;
        case 3:
            a += 0xa00; b += 0xa00;
            if (b < 0) turn = false;
            else { e->vx = 0x20000; e->vy = 0; e->v4c++; }
            break;
        case 4:
            b += 0xa00; a -= 0xa00;
            if (a > 0) turn = false;
            else { e->vx = 0; e->vy = 0x20000; e->v4c = 1; }
            break;
        default: break;
        }
        if (!turn) {
            e->vx = a;
            e->vy = b;
        } else if (e->v4c == 1) {
            e->mirror = true;
        } else if (e->v4c == 3) {
            e->mirror = false;
        }
        ent_move(e);
        break;
    }
    case 2:
        if (e->animCtl != -2) {
            e->state = e->senByte7;
            if (e->state != 2) eagle(s, t, e);
            e->state = 2;
        } else {
            e->state = e->senByte7;
            ent_set_anim(t, e, 0x51);
        }
        break;
    default: break;
    }
}

/* ent_update_11: fish. Byte 7 = 0: jumps (in LAKE towards the player, in
 * CROSSING after 200 ticks, 1 px/tick); byte 7 = 1: leaps up from 32 px
 * below its place every time it has fallen 150 px, with a splash. */
static void fish(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e, Player *pl) {
    int level = lv->exeIndex;
    if (level != 0) e->depth = e->y >= 0xda && level != 0x12 ? 2 : 1;
    if (e->senByte7 == 1) {
        if (e->state == 0) {
            e->v4c = e->y + e->hitH + 0x20;
            e->state++;
        } else {
            if (e->frame == 1) e->v50 = 0;
            ent_addy(e, e->vy);
            e->vy += 0x1000;
            if (!(e->y > e->v4c + 0x96)) {
                if (e->y >= e->v4c - 0x20 && e->v50 == 0) {
                    if (pl) pl->sounds |= SOUND(FX_FISH);
                    spawn_dynamic(s, t, 0x63, e->x, level == 6 ? 0xf0 : e->y - 8);
                    e->v50 = 1;
                }
                return;
            }
        }
        e->y = e->v4c;
        e->vy = -0x40000;
        ent_set_anim(t, e, 0xa4);
        return;
    }
    if (e->senByte7 != 0) return;
    if (level == 1) {
        if (e->state == 0) {
            if (++e->v4c < 0xc8) return;
            if (pl) pl->sounds |= SOUND(FX_FISH);
            ent_set_anim(t, e, 0x21);
            e->vy = -0x30000;
            e->state = 1;
        }
        e->x += e->mirror ? -1 : 1;
    } else {
        if (level == 6 && e->v58 != 1) { /* aimed at where the player is */
            e->v58 = 1;
            int px = pl ? pl->x >> 16 : s->ghostX;
            if (px >= e->x) {
                e->v54 = ((px - e->x) << 9) + 0x10000;
                e->mirror = false;
            } else {
                e->v54 = (e->x - px) << 9;
                e->mirror = true;
            }
        }
        if (e->state == 0) {
            ent_set_anim(t, e, level == 6 ? 0xe6 : 0x21);
            e->vy = -0x30000;
            e->state = 1;
        }
        ent_addx(e, e->mirror ? -e->v54 : e->v54);
    }
    ent_addy(e, e->vy);
    e->vy += 0x1000;
    if (level == 1 && e->y >= 0xe0 && e->y - (e->vy >> 16) < 0xe0 && pl)
        pl->sounds |= SOUND(FX_SPLASH);
    if (level == 6 && e->y >= 0xe0 && e->vy - 0x1000 >= 0 && e->v50 == 0) {
        e->v50 = 1;
        if (pl) pl->sounds |= SOUND(FX_SPLASH);
        spawn_dynamic(s, t, 0x63, e->x, 0xf0);
    }
}

/* ent_update_04: Roman with a shield (table 0x43bd40): throws pila (117) at
 * a player within 180 px, lobbed higher within 90; hit, he is pushed back. */
static void shield_decide(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    int dist, px;
    nearest_player(e, pl, &dist, &px);
    if (!*player_found_flag(s)) return;
    e->mirror = e->x - (pl ? pl->x >> 16 : 0) >= 0;
    if (dist <= 0xb4) {
        e->v50 = dist <= 0x5a ? 0x800 : 0x300;
        e->v4c = 5;
        e->state = 2;
        ent_set_anim(t, e, 0x7c);
    } else {
        e->v4c = 4;
        e->state = 1;
        ent_set_anim(t, e, 0x7b);
    }
}

static void shield_roman(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    switch (e->state) {
    case 0:
        e->v4c = 4;
        e->state++;
        /* fall through */
    case 1:
        if (e->animCtl == -2) shield_decide(s, t, e, pl);
        break;
    case 2:
        if (e->animCtl == -2) {
            e->v4c = 4;
            e->state = 1;
            ent_set_anim(t, e, 0x7b);
        } else if (e->frame == 1 && e->animDelay == 1) {
            Entity *n = spawn_dynamic(s, t, 0x75, e->x, e->y - 0x28);
            if (n) {
                n->mirror = e->mirror;
                n->vx = e->mirror ? -0x20000 : 0x20000;
                n->v50 = e->v50;
                n->vy = 0x1000;
            }
        }
        break;
    case 3:
        if (e->animCtl == -2) shield_decide(s, t, e, pl);
        else ent_addx(e, e->v54 ? -0x4000 : 0x4000);
        break;
    default: break;
    }
}

/* ent_update_22: bandit (table 0x43bad4). 0 waiting (SEN byte 7 = 0: does
 * not wait), 1 getting up, 2/4 hopping 32 px, 3/5 standing, 6 back from a
 * bound. Decides after each animation: faces the player, hops within 100 px,
 * strikes within 63. */
static void bandit_decide(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    int dist, px;
    nearest_player(e, pl, &dist, &px);
    if (!*player_found_flag(s)) { /* 0x435970 still 0 */
        e->state = 3;
        ent_set_anim(t, e, 0x36);
        return;
    }
    int lastX = pl ? pl->x >> 16 : 0; /* the struct last found: the player */
    if (lastX > e->x) {
        if (e->mirror) e->x += 0x20;
        e->mirror = false;
    } else {
        if (!e->mirror) e->x -= 0x20;
        e->mirror = true;
    }
    if ((u32)dist < 0x3f) {
        e->state = 4;
        ent_set_anim(t, e, 0x37);
    } else if ((u32)dist < 0x64) {
        e->state = 2;
        ent_set_anim(t, e, 0x35);
    } else {
        e->state = 3;
        ent_set_anim(t, e, 0x36);
        return;
    }
    if (e->x <= e->left) {
        e->mirror = false;
        e->x += 0x20;
        e->state = 6;
        ent_set_anim(t, e, 0x35);
    } else if (e->x >= e->right) {
        e->mirror = true;
        e->x -= 0x20;
        e->state = 6;
        ent_set_anim(t, e, 0x35);
    }
}

static void bandit(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e, const Player *pl) {
    if (lv->exeIndex == 0x17) e->depth = 0;
    int dist, px;
    bool held = e->animCtl == -2;
    switch (e->state) {
    case 0:
        if (e->senByte7 == 0) {
            e->state = 3;
            ent_set_anim(t, e, 0x36);
            break;
        }
        nearest_player(e, pl, &dist, &px);
        if (dist <= 0x64) {
            e->state = 1;
            ent_set_anim(t, e, 0x34);
        }
        break;
    case 1: case 3: case 5:
        if (held) bandit_decide(s, t, e, pl);
        break;
    case 2: case 4:
        if (!held) break;
        e->x += e->mirror ? -0x20 : 0x20;
        bandit_decide(s, t, e, pl);
        break;
    case 6: {
        if (!held) break;
        int x0 = e->x;
        if (!e->mirror) {
            e->x += 0x20;
            if ((u32)x0 <= (u32)(e->left + 0x20)) ent_set_anim(t, e, 0x35);
            else bandit_decide(s, t, e, pl);
        } else {
            e->x -= 0x20;
            if ((u32)x0 >= (u32)(e->right - 0x20)) ent_set_anim(t, e, 0x35);
            else bandit_decide(s, t, e, pl);
        }
        break;
    }
    default: break;
    }
}

/* the three tiles above a trapdoor: row y/16 - 1, columns x/16 - 1 .. + 1 */
static void trapdoor_tiles(Level *lv, const Entity *e, u8 v) {
    int tx = (int)((u32)e->x >> 4), ty = (int)((u32)e->y >> 4) - 1;
    for (int k = -1; k <= 1; k++) level_col_set(lv, tx + k, ty, v);
}

/* FUN_0041c4af: Olympic athlete (51 Roman / 53 Greek). Per event a state
 * table (0x43bcec): 0 waiting for the start, 1 running towards the line
 * (+0x40) at a speed re-drawn every 64 ticks (and hurdles every 256 px from
 * x 468), 2 slowing down / throwing, 3 done, 4 over a hurdle. Its result
 * goes to the address in +0x58. */
static void athlete_result(EntitySim *s, const Entity *e) {
    Olympics *o = &s->game->oly;
    u32 k = ((u32)e->v58 - OLY_RESULT_ADDR) / 4;
    if (k < 3) o->result[k] = o->clock;
}

static void athlete_run(EntitySim *s, Entity *e, const i32 base[3]) {
    if ((++e->v54 & 0x3f) == 0) {
        i32 r = (i32)game_random(s->game, 0x3fff);
        e->v50 = r + base[s->difficulty == 0 ? 0 : s->difficulty == 1 ? 1 : 2];
    }
    if (e->vx != e->v50) e->vx += e->vx > e->v50 ? -0x200 : 0x200;
    ent_addx(e, e->vx);
}

static void athlete(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e) {
    if (!s->game) return;
    Olympics *o = &s->game->oly;
    int ev = (lv->exeIndex - 0x19) & 3;
    int k = e->type - 0x33;
    bool javelin = lv->exeIndex == 0x1b;
    switch (e->state) {
    case 0:
        e->v38 = e->y;
        ent_set_anim(t, e, (javelin ? 0xd7 : 0xc6) + ((k >> 1) & 1));
        if (!o->started) break;
        e->state++;
        ent_set_anim(t, e, javelin ? 0xd9 + (k >> 1) : 0x75 + k);
        e->v50 = 0x1e000;
        break;
    case 1:
        if (ev == 1) { /* hurdles */
            static const i32 base[3] = {0x1c000, 0x21000, 0x24000};
            athlete_run(s, e, base);
            if (e->x >= e->right) {
                athlete_result(s, e);
                e->state = 2;
            }
            int u = e->x - 0x1d4;
            if (e->x <= 0x938 && u >= 0 && (u & 0xff) <= 8) {
                e->vy = (i32)0xfffd4000;
                e->state = 4;
                ent_set_anim(t, e, 0xcf + ((k >> 1) & 1));
            }
        } else {
            static const i32 run[3] = {0x1c000, 0x22000, 0x25000}, jav[3] = {0x22000, 0x23000, 0x25000};
            athlete_run(s, e, ev == 2 ? jav : run);
            if (e->x >= e->right) {
                athlete_result(s, e);
                e->state++;
            }
        }
        break;
    case 2:
        if (ev == 2) { /* the throw: a javelin at a random angle, from the run-up speed */
            ent_set_anim(t, e, 0xdb + ((k >> 1) & 1));
            Entity *j = spawn_dynamic(s, t, 0x83, e->x, e->y - 0x20);
            u32 a = 0xffu - ((game_random(s->game, 0xff) & 0xf) + 0x78);
            if (j) {
                j->v4c = e->y;
                j->right = e->right;
                j->v58 = e->v58;
                i32 sn = exe_i32(t, 0x43c374u + a * 4), cs = exe_i32(t, 0x43c774u + a * 4);
                u32 vx = ((u32)sn * (u32)e->vx) >> 14;
                j->vx = (i32)(vx * 0x37u / 0x32u);
                j->vy = -(i32)(((u32)cs * (u32)e->vx) >> 15);
            }
            e->state = 3;
            break;
        }
        e->vx -= 0x800;
        ent_addx(e, e->vx);
        if (e->vx < 0) {
            ent_set_anim(t, e, 0xcd + ((k >> 1) & 1));
            e->state++;
        }
        break;
    case 4:
        if (ev != 1) break;
        ent_addx(e, e->vx);
        e->vy += 0x1000;
        ent_addy(e, e->vy);
        if (e->v38 > e->y) break;
        e->y = e->v38;
        e->vy = 0;
        ent_set_anim(t, e, 0x75 + (k & 2));
        e->state = 1;
        break;
    default: break;
    }
}

/* ent_update_141: the bull (table 0x43c138). Waits 180 ticks, then
 * charges at 2.25 px/tick (faster while off the screen: 0x43c14c by the
 * distance), and tosses a player just ahead of it who is on the ground, in
 * the middle of the arena (x 170..1400) or anywhere once it is stunned.
 * Running into a wall (shape 2 two tiles either side, a row up) stuns it and
 * costs a hit point (PC starts at 3 + difficulty, cartridge at 2 + difficulty).
 * The last impact starts the 120-tick ending. */
static bool bull_reach(const Olympics *o, const Player *pl) { /* FUN_0041e59a */
    if (pl->state == 6) return false;
    if ((i16)(pl->y >> 16) == 0xf0) return true;
    int x = (i16)(pl->x >> 16);
    if (x >= 0xaa && x <= 0x578) return true;
    return o->bullStunned;
}

static i32 bull_speed(const EntityTables *t, int ref, const Entity *e) { /* FUN_0041e573 */
    int d = ref - e->x;
    if (d < 0) d = -d;
    if (d > 0x3f) d = 0x3f;
    return exe_i32(t, 0x43c14cu + (u32)((d & 0x3f) >> 3) * 4);
}

static void bull_countdown(EntitySim *s, Entity *e) { /* 0x41e55f */
    if (--e->v4c == 0 && s->game) s->game->endCountdown = 1;
}

static void bull(EntitySim *s, const EntityTables *t, const Level *lv, Entity *e, Player *pl) {
    if (!s->game) return;
    Olympics *o = &s->game->oly;
    int dist, px;
    if (e->hp == 0x64) e->hp = s->difficulty + (t->cartridge ? 2 : 3);
    switch (e->state) {
    case 0: {
        /* 16 PAL frames are about 29 simulation ticks. Keep the PC period. */
        o->bullSound = (o->bullSound + 1) % (t->cartridge ? 29 : 32);
        if (!o->bullSound && pl) pl->sounds |= SOUND(FX_BULL);
        if (e->v58 <= 0xb4) {
            e->v58++;
            break;
        }
        nearest_player(e, pl, &dist, &px);
        int hw = (int)((u32)e->hitW >> 1);
        bool toss = false;
        i32 v;
        if (pl && !pl->absent) {
            int x = (i16)(pl->x >> 16);
            if (bull_reach(o, pl)) toss = e->mirror ? (x >= e->x - hw && x < e->x) : (x <= e->x + hw && x > e->x);
        }
        if (toss) { /* 0x41e388 */
            e->v4c = pl->character ? 0x432ddc : 0x432e90;
            pl->camOff = true;
            ent_set_anim(t, e, 0xc5);
            e->state = 3;
            pl->state = 6;
            pl->vx = 0;
            pl->vy = (i32)0xffea0000;
            break;
        }
        if (e->mirror) {
            v = -0x24000;
            if (e->x > s->camX + 0x140) v = -bull_speed(t, s->camX + 0x140, e);
        } else {
            v = 0x24000;
            if (e->x < s->camX) v = bull_speed(t, s->camX, e);
        }
        ent_addx(e, v);
        int tx = (int)((u32)e->x >> 4), ty = (int)((u32)e->y >> 4) - 1;
        if ((level_col(lv, tx - 2, ty) & 0x1f) == 2 && (level_col(lv, tx + 2, ty) & 0x1f) == 2) {
            ent_set_anim(t, e, 0xc2);
            e->state++;
            break;
        }
        bull_countdown(s, e);
        break;
    }
    case 1: /* stunned against the wall */
        o->bullStunned = true;
        if (e->animCtl != -2) {
            bull_countdown(s, e);
            break;
        }
        if (--e->hp == 0) {
            ent_set_anim(t, e, 0xc4);
            e->state = 4;
            e->v4c = 0x78;
            s->game->nextLevel = s->game->level + 1;
            s->game->endKind = 0;
            s->game->returnLevel = 0x14;
            break;
        }
        e->mirror = !e->mirror;
        ent_set_anim(t, e, 0xc3);
        e->state++;
        break;
    case 2:
        if (e->animCtl != -2) {
            bull_countdown(s, e);
            break;
        }
        ent_set_anim(t, e, 0xc1);
        e->state = 0;
        break;
    case 3:
        if (e->animCtl != -3) {
            bull_countdown(s, e);
            break;
        }
        e->state = 0;
        break;
    default: bull_countdown(s, e); break;
    }
}

/* ent_update_192: a Roman tackler. Comes in from the right after v50
 * ticks; v4c: 0 jogs left (1.5 px), 1 runs left (2 px) and dives at a
 * player within 280 px of the camera's left edge (2: in the air, 3: on the
 * ground), 4 knocked over. */
static void rugby_tackler(EntitySim *s, const EntityTables *t, Entity *e) {
    if (e->y > 0xe0) e->y = 0xe0;
    if (e->v50 != 0) {
        e->v50--;
        return;
    }
    if (e->v54 != 0) {
        e->x = s->camX + 0x154;
        ent_set_anim(t, e, 0xc8);
        e->v54 = 0;
        e->hitW = 0x22;
        e->hitH = 0x28;
    }
    switch (e->v4c) {
    case 0:
        ent_addx(e, (i32)0xfffe8000);
        break;
    case 1:
        ent_addx(e, (i32)0xfffe0000);
        if (s->camX + 0x118 < e->x) return;
        ent_set_anim(t, e, 0xc9);
        e->vx = 0x12000;
        e->vy = (i32)0xfffd0000;
        e->v4c = 2;
        return;
    case 2:
        e->hitW = 0x1e;
        e->hitH = 0xf;
        if (e->vx <= 0) e->vx = 0x15;
        e->vx -= 0x15;
        ent_addx(e, e->mirror ? -e->vx : e->vx);
        e->vy += 0x1000;
        ent_addy(e, e->vy);
        if (e->y < 0xe0) return;
        ent_set_anim(t, e, 0xcb);
        e->y = 0xe0;
        e->v4c = 3;
        return;
    case 3:
        if (e->animCtl == -2) {
            e->y = 0xe0;
            ent_set_anim(t, e, 0xc8);
            e->v4c = 0;
        }
        if (e->x - s->camX < 0) ent_free(e);
        return;
    case 4:
        if (e->y < 0xe0) {
            ent_addx(e, e->vx);
            e->vy += 0x2000;
            ent_addy(e, e->vy);
        } else {
            ent_set_anim(t, e, 0xca);
        }
        break;
    default: return; /* (the EXE stops with an error) */
    }
    if (e->x - s->camX < 0) ent_free(e);
}

/* ent_update_193: the ball in flight. The team mate waiting for it (+0x9c
 * = 4) catches it once it reaches him; on the ground it lies (0x43b614). */
static void rugby_ball(EntitySim *s, const EntityTables *t, Entity *e, Player *obe) {
    Player *ast = s->ast;
    if (!s->game || !ast || !obe) return;
    Rugby *r = &s->game->rugby;
    Player *rcv = obe->rugbyBall == 4 ? obe : ast;
    if (e->v50 != 2 && (rcv->x >> 16) - e->x >= 0) { /* caught */
        s->camMode = 0;
        ent_free(e);
        rcv->rugbyBall = 1;
        rcv->anim.anim = 0x16;
        if (r->humans != 2) r->swapKeys = !r->swapKeys;
        return;
    }
    if (e->y >= 0xea) {
        ent_set_anim(t, e, 0xe0);
        r->ballDown = true;
        if ((obe->state == 0xd || ast->state == 0xd) && (obe->rugbyMode == 4 || ast->rugbyMode == 4)) ent_free(e);
        return;
    }
    ent_addx(e, e->vx);
    if (e->x <= 0x14) e->x = 0x14;
    ent_addy(e, e->vy);
    r->ballX = e->x;
}

/* ent_update_55: referee. The one at the start (x < 1000) counts 70 ticks,
 * shows READY until 210, then starts the event (and shows GO until 350);
 * the one at the finish line stands until a result is in. */
/* FUN_0040db17 from an entity's update: a sprite of its own (the lists are
 * started afresh each tick, so it shows the frame after the last tick) */
static void sprite(EntitySim *s, int list, int x, int y, int frame, u32 bank) {
    if (s->draw) draw_add(s->draw, list, x, y, frame, bank);
}

static void referee(EntitySim *s, Entity *e, Player *pl) {
    if (!s->game) return;
    Olympics *o = &s->game->oly;
    switch (e->state) {
    case 0:
        e->x -= 3;
        e->y += 0x19;
        e->state = 1;
        break;
    case 1:
        e->animIndex = 0;
        e->animDelay = 3;
        if (e->x >= 0x3e8) {
            if (o->result[0] | o->result[1] | o->result[2]) e->state = 2;
            break;
        }
        o->started = false;
        if (++e->v4c < 0x46) break;
        if (e->v4c <= 0xd2) { /* "ready?" */
            sprite(s, 0, 0xa0, 0xa0, 0, 0x7e);
            break;
        }
        e->state = 3;
        break;
    case 2: o->started = true; break;
    case 3:
        if (!o->started && pl) pl->sounds |= SOUND(FX_START);
        o->started = true;
        if (e->v4c <= 0x15e) { /* "go!" */
            e->v4c++;
            sprite(s, 0, 0xa0, 0xa0, 1, 0x7e);
        }
        break;
    default: break;
    }
}

/* FUN_004189f8: gone once off the screen on the side it is heading for */
static void off_screen_ahead(const EntitySim *s, Entity *e) {
    if (e->mirror ? e->x < s->camX - e->hitW : e->x > s->camX + 0x140 + e->hitW) ent_free(e);
}

/* FUN_0041cfd3 / FUN_0041dd52: two chips (149) 14 px in front, speeds from a
 * cycling table ({vx, vy} pairs ending in 0), animation by the 60 Hz timer */
static void chips(EntitySim *s, const EntityTables *t, Entity *e, u32 table, u32 anims) {
    int dx = e->mirror ? -0xe : 0xe;
    for (int k = 0; k < 2; k++) {
        Entity *n = spawn_dynamic(s, t, 0x95, e->x + dx, e->y - 0xe);
        if (!n) continue;
        ent_set_anim(t, n, exe_i32(t, anims + (s->timer60 & 1) * 4));
        u32 a = table + (u32)e->v4c * 8;
        n->vx = exe_i32(t, a);
        n->vy = exe_i32(t, a + 4);
        if (exe_i32(t, a + 8) != 0) e->v4c++;
        else e->v4c = 0;
    }
}

/* ent_update_26 (table 0x43bb3c). States: 0 waiting, 1 coming out, 2 going
 * back, 3 hopping (42 px on frame 7), 4 striking, 5 hopping back from a
 * bound twice. */
static void trunk_decide(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    int dist, px;
    nearest_player(e, pl, &dist, &px);
    if ((u32)dist > 0x78) {
        e->state = 2;
        ent_set_anim(t, e, 0x3f);
        return;
    }
    if (px >= e->x) {
        if (e->mirror) {
            e->x += 0x2a;
            e->mirror = false;
        }
    } else if (!e->mirror) {
        e->x -= 0x2a;
        e->mirror = true;
    }
    if (e->x <= e->left || e->x >= e->right) {
        bool atLeft = e->x <= e->left;
        e->x += atLeft ? 0x2a : -0x2a;
        e->mirror = !atLeft;
        e->v50 = 2;
        e->state = 5;
        ent_set_anim(t, e, 0x40);
        return;
    }
    e->state = dist >= 0x2a ? 3 : 4;
    ent_set_anim(t, e, dist >= 0x2a ? 0x40 : 0x45);
}

static void trunk(EntitySim *s, const EntityTables *t, Entity *e, const Player *pl) {
    int dist, px;
    bool hop = e->animIndex == 7 && e->animDelay == 1;
    switch (e->state) {
    case 0:
        nearest_player(e, pl, &dist, &px);
        if ((u32)dist <= 0x78) {
            e->state = 1;
            ent_set_anim(t, e, 0x3e);
        }
        break;
    case 1:
    case 4:
        if (e->animCtl == -2) trunk_decide(s, t, e, pl);
        break;
    case 2:
        if (e->animCtl == -2) {
            e->state = 0;
            ent_set_anim(t, e, 0x3d);
        }
        break;
    case 3:
        if (e->animCtl == -2) trunk_decide(s, t, e, pl);
        else if (hop) e->x += e->mirror ? -0x2a : 0x2a;
        break;
    case 5:
        if (!hop) break;
        e->x += e->mirror ? -0x2a : 0x2a;
        if (--e->v50 == 0) trunk_decide(s, t, e, pl);
        else ent_set_anim(t, e, 0x40);
        break;
    default: break;
    }
}

/* ── Seesaw (type 13, ent_update_13) with its weight (type 15) ── */

/* What the seesaw keeps in `v58` when its weight lands: the game stores 1
 * where it otherwise keeps a pointer to who landed, and then reads that
 * "entity's" x from address 7 - on DOS the interrupt vector table, which
 * reads as a large positive number. So a landing weight always counts as
 * being right of the plank. */
#define SEESAW_WEIGHT (-2)

typedef struct { int n; int who[3]; } Riders; /* entity slot, or -1 Obelix's struct (the player) */

/* FUN_004188f5: within the plank's box (y - hitH .. y, x - hitW/2 .. + hitW);
 * returns the x offset into the box or -1 */
static int seesaw_box(const Entity *ss, int x, int y) {
    if (y < ss->y - ss->hitH || y > ss->y) return -1;
    int l = ss->x - (int)((u32)ss->hitW >> 1);
    if (x < l || x > l + ss->hitW) return -1;
    return x - l;
}

static void seesaw(EntitySim *s, const EntityTables *t, Entity *ss, Player *pl) {
    if (ss->partner < 0) return;
    Entity *wt = &s->e[ss->partner];
    /* FUN_0041cc46: the plank turns one step (of 0..2) per 6 ticks towards v4c */
    ss->animDelay = 0x7f;
    if (ss->v4c != ss->animIndex && ++ss->v50 == 6) {
        ss->v50 = 0;
        ss->animIndex += ss->v4c < ss->animIndex ? -1 : 1;
    }
    if (ss->state == 0) {
        ss->v4c = wt->mirror ? 2 : 0;
        ss->v50 = 0;
        ss->state = 1;
        return;
    }
    /* FUN_0041cc7e: who is on which half (0x43bd68: left, 0x43bd78: right) */
    Riders side[2] = {{0, {0, 0, 0}}, {0, {0, 0, 0}}};
    for (int k = 0; k < 2; k++)
        for (int j = 0; j < 3; j++) side[k].who[j] = -99;
    for (int c = 0; c < 2; c++) { /* the weight, then the player (Asterix's struct is not in the game) */
        int id, x, y, state;
        i32 vy;
        if (c == 0) {
            id = ss->partner;
            x = wt->x; y = wt->y; state = wt->state; vy = wt->vy;
        } else {
            if (!pl || pl->absent) continue;
            id = -1;
            x = pl->x >> 16; y = pl->y >> 16; state = pl->state; vy = pl->vy;
        }
        if (seesaw_box(ss, x, y) < 0 || y == ss->y) continue;
        if (c == 1) {
            if (state == PS_JUMP) continue;
            if (state == PS_FALL && ss->v54 == 0) {
                ss->v54 = 1;
                ss->v58 = id;
            }
        }
        else if (state != 0 && vy > 0 && ss->v54 == 0) { /* the weight coming down */
            ss->v54 = 1;
            ss->v58 = id;
        }
        Riders *r = &side[x >= ss->x];
        if (r->n < 3) r->who[r->n] = id;
        r->n++;
    }
    /* FUN_0041cd66 (state 1): a balance is broken towards the weight's side,
     * then towards Asterix's (the counts drop, the lists keep the entries) */
    if (ss->state == 1 && side[0].n == side[1].n && side[0].n != 0) {
        for (int k = 0; k < 2; k++)
            for (int j = 0; j < 3; j++)
                if (side[k].who[j] == ss->partner) side[k].n--;
    }
    if (ss->state == 1) {
        if (side[0].n >= side[1].n) {
            if (ss->animIndex != 0) ss->v4c = 0;
        } else if (ss->animIndex != 2) {
            ss->v4c = 2;
        }
    }
    /* FUN_0041ce05: whoever is on the plank follows its slope (table 0x43bda0) */
    u32 prof = (u32)exe_i32(t, 0x43bda0u + (u32)ss->animIndex * 4);
    for (int k = 0; k < 2; k++)
        for (int j = 0; j < 2; j++) {
            int id = side[k].who[j];
            if (id == -99) continue;
            int x, y;
            if (id >= 0) { x = s->e[id].x; y = s->e[id].y; if (s->e[id].type == -1) continue; }
            else { x = pl->x >> 16; y = pl->y >> 16; }
            if (y == ss->y) continue;
            int o = seesaw_box(ss, x, y);
            if (o < 0) continue;
            /* The three seesaw poses have a 60-pixel deck. The outer
             * five pixels are decoration. Each tilt rises 5 px per 16. */
            u8 h;
            if (t->exeData) h = exe_u8(t, prof + (u32)o);
            else {
                if (o < 5 || o > 64) continue;
                int along = ss->animIndex == 2 ? 64 - o : o - 5;
                h = ss->animIndex == 1 ? 12 : 21 - (along * 5 + 1) / 16;
            }
            if (h == 0xff) continue;
            int ny = ss->y - ss->hitH + h;
            if (id >= 0) {
                s->e[id].y = ny;
                continue;
            }
            pl_set_y(pl, ny);
            pl->platDelta = 0;
            int st = (pl->input & (IN_LEFT | IN_RIGHT)) ? PS_WALK : (pl->input & IN_JUMP) ? PS_JUMP : PS_STAND;
            if (pl->state != st) player_set_state(pl, st);
        }
    if (ss->state == 1) {
        if (ss->v54 == 0) return;
        int x = ss->v58 == SEESAW_WEIGHT ? 0x7fffffff
                : ss->v58 >= 0 ? s->e[ss->v58].x : pl->x >> 16;
        int st = ss->v58 >= 0 ? s->e[ss->v58].state : ss->v58 == -1 ? pl->state : 0;
        if (x >= ss->x) {
            if ((long long)x - ss->x >= 0xe) {
                ss->v4c = 2;
                ss->v50 = 0;
                ss->state = 2;
                return;
            }
        } else if (st != PS_FALL && ss->x - x >= 0xe) {
            ss->v4c = 0;
            ss->v50 = 0;
            ss->state = 2;
            return;
        }
    } else { /* state 2: once the plank is down, the other half's riders fly */
        if (ss->v4c != ss->animIndex) return;
        const Riders *r = &side[ss->v4c == 0 ? 1 : 0];
        for (int j = 0; j < 2; j++) {
            int id = r->who[j];
            if (id == -99) continue;
            if (id >= 0) {
                if (s->e[id].type == -1) continue;
                if (id == ss->partner) {
                    wt->state = 1;
                    wt->vy = (i32)0xfffe8000;
                    wt->y = ss->y - ss->hitH - 1;
                }
                continue;
            }
            pl->vy = (i32)0xfffc4000;
            player_set_state(pl, PS_JUMP);
            pl->stateFrames = 2;
            anim_set(&pl->anim, 8);
        }
    }
    ss->state = 1;
    ss->v54 = 0;
    ss->v58 = 0;
}

/* ent_update_49: something that pops up, hangs and drops again on a timer
 * (three variants: PYRENEES, SEN byte 7 = 0, = 1) */
static void popper(const EntityTables *t, const Level *lv, Entity *e) {
    if (lv->exeIndex == 0x12) {
        if (e->v4c == 0 || (e->v50 == 0 && e->v4c == 4)) {
            if (e->v4c != 0) {
                e->x = e->v54;
                e->y = e->v58;
            }
            e->v54 = e->x;
            e->v58 = e->y;
            e->x += e->mirror ? -8 : 8;
            e->vy = 0x11170;
            e->v4c = 1;
            e->v50 = 0x78;
            return;
        }
        if (e->v50 != 0) {
            e->v50--;
            return;
        }
        if (e->v4c == 1) {
            e->v4c++;
            e->v50 = 0;
            ent_set_anim(t, e, 0x5a);
        } else if (e->v4c == 2) {
            e->hitW = 0x14;
            e->hitH = 0x1e;
            if (e->y <= (e->x >= 0x1398 ? 0xd0 : 0xc2)) {
                ent_addy(e, e->vy);
                return;
            }
            e->hitW = e->hitH = 0;
            e->v4c += 2;
            e->v50 = 0x55;
            if (e->x >= 0x1398) e->x += 3;
            ent_set_anim(t, e, 0xe7);
        }
        return;
    }
    if (e->senByte7 == 0) {
        if (e->v4c == 0 || (e->v50 == 0 && e->v4c == 4)) {
            if (e->v4c != 0) {
                e->x = e->v54;
                e->y = e->v58;
            }
            e->hitW = 0x14;
            e->hitH = 0x1e;
            e->v54 = e->x;
            e->v58 = e->y;
            e->x -= 3;
            e->y -= 0xa;
            e->vy = 0x11170;
            e->v4c = 1;
            e->v50 = 0x78;
            return;
        }
        if (e->v50 != 0) {
            e->v50--;
            return;
        }
        if (e->v4c == 1) {
            e->v4c++;
            e->v50 = 0;
            ent_set_anim(t, e, 0x5a);
        } else if (e->v4c == 2) {
            if (e->y <= 0xc2) {
                ent_addy(e, e->vy);
                return;
            }
            e->hitW = e->hitH = 0;
            e->v4c++;
            e->v50 = 0x46;
            ent_set_anim(t, e, 0x58);
        } else if (e->v4c == 3) {
            e->v4c++;
            e->v50 = 0x55;
            ent_set_anim(t, e, 0x5c);
        }
        return;
    }
    if (e->senByte7 != 1) return;
    if (e->y < 0x2d || e->v4c == 0) {
        if (e->v4c == 0) {
            e->v54 = e->x;
            e->v58 = e->y;
        }
        e->hitW = e->hitH = 0;
        e->x = e->v54;
        e->y = e->v58;
        ent_set_anim(t, e, 0x57);
        e->vy = (i32)0xfffeee90;
        e->x += 0xf;
        e->y += 0x1e;
        e->v4c = 1;
        e->v50 = 0x12c;
        return;
    }
    if (e->v50 != 0) {
        e->v50--;
        int d = probe(lv, e->x, e->y + 8);
        if (d > 0x10) d = 8;
        e->y += d;
        return;
    }
    if (e->v4c != 2) {
        e->hitW = 0x14;
        e->hitH = 0x1e;
        e->v4c = 2;
        ent_set_anim(t, e, 0x59);
        e->x -= 7;
        return;
    }
    ent_addy(e, e->vy);
}

/* Per-type behaviour (the update routine, +0x48). Returns the entity that
 * the rest of this slot's turn applies to (the despawn check, the player
 * collision, the animation step): the EXE keeps it in EDI, and a handler
 * that creates an entity and returns without restoring EDI hands its turn
 * over to the new one. */
static Entity *ent_handler(EntitySim *s, EntityTables *t, const Level *lv, Entity *e, Player *pl, HitRange *hr) {
    Entity *next = e;
    int dist, px, d;
    if (e->update == 0x41aef4u) { /* replaced handler: gone when the animation holds */
        if (e->animCtl == -2) ent_free(e);
        return e;
    }
    if (e->update == 0x41b077u) { /* knocked out: flies off */
        fly_off(s, e);
        return e;
    }
    /* Both player structs "stand on" an entity when they are within 2 px of
     * its top and within its width (FUN_0041bd6d, FUN_0041ca95, FUN_0041d56a) */
    bool stoodOn = false;
    {
        int top = e->y - e->hitH, hw = (int)((u32)e->hitW >> 1), l = e->x - hw;
        int dO = pl ? top - (pl->y >> 16) : 100, dA = top - s->ghostY;
        if (dO < 0) dO = -dO;
        if (dA < 0) dA = -dA;
        stoodOn = (pl && dO <= 2 && (pl->x >> 16) >= l && (pl->x >> 16) <= l + hw * 2) ||
                  (dA <= 2 && s->ghostX >= l && s->ghostX <= l + hw * 2);
    }
    switch (e->type) {
    case 18: /* ent_update_18: turns to the player, strikes within 65 px */
        if (e->v4c == 1) {
            if (e->animCtl == -2) {
                ent_set_anim(t, e, 0x69);
                e->v50 = 0x28;
                e->hitW = 0x46;
                e->v4c = 2;
            }
            break;
        }
        if (e->v4c == 2) {
            if (--e->v50 == 0) {
                e->v4c = 0;
                ent_set_anim(t, e, 0x63);
            }
            break;
        }
        if (!nearest_player(e, pl, &dist, &px)) break;
        e->mirror = !(px > e->x);
        if (dist > 0x41) break;
        e->v4c = 1;
        ent_set_anim(t, e, 0x67);
        break;
    case 147: case 175: case 177: case 178: case 179: case 180: case 182: case 185: case 188: case 190: case 191:
        fly_off(s, e);
        break;
    case 19: /* ent_update_19: seagull, 2.29 px/tick */
        ent_addx(e, e->mirror ? -150000 : 150000);
        break;
    case 39: /* ent_update_39: throws something (183) each time its animation ends */
        if (e->v4c == 2) {
            if (e->animCtl == -2) ent_free(e);
            break;
        }
        if (e->v4c != 1) {
            e->y += 0xf;
            e->v4c = 1;
        }
        if (nearest_player(e, pl, &dist, &px)) e->mirror = !(px > e->x);
        if (e->animCtl == -2) {
            bool m = e->mirror;
            Entity *n = spawn_dynamic(s, t, 0xb7, e->x + 5, e->y + 0xa);
            if (n) {
                n->vx = 0x40000;
                n->mirror = m;
                n->x += m ? -0x14 : 0x14;
            }
            ent_set_anim(t, e, 0x64);
        }
        break;
    case 183: /* ent_update_183: thrown: slows down sideways, falls 2 px/tick */
        if (e->vx <= 0) e->vx = 0x3000;
        e->vx -= 0x3000;
        ent_addx(e, e->mirror ? -e->vx : e->vx);
        ent_addy(e, 0x20000);
        break;
    case 44: /* ent_update_44: squirrel dropping jugs (181), one at a time */
        if (e->v50 == 1) {
            e->v4c = 1;
            e->v50 = 0;
            ent_set_anim(t, e, 0x65);
            break;
        }
        if (e->v4c == 0) {
            e->x += e->mirror ? -0xa : 8;
            e->y += 2;
            e->v4c = 1;
        }
        if (e->animCtl == -2) {
            ent_set_anim(t, e, 0x6a);
            bool m = e->mirror;
            Entity *n = spawn_dynamic(s, t, 0xb5, e->x + 4, e->y + 0xd);
            if (n) {
                n->mirror = m;
                n->v50 = (i32)(e - s->e); /* who threw it (a pointer in the EXE) */
                next = n;
            }
        }
        break;
    case 181: /* ent_update_181: jug: falls, breaks, tells its squirrel */
        if (e->v4c == 1) {
            if (e->animCtl == -2) {
                int owner = e->v50;
                ent_free(e);
                if (owner >= 0 && owner < ENT_SLOTS) s->e[owner].v50 = 1;
            }
            break;
        }
        if (e->v54 != 1) {
            e->v54 = 1;
            e->x += e->mirror ? 0xd : -0xd;
        }
        ent_addy(e, 0x20000);
        d = probe(lv, e->x, e->y);
        if (d < 0) {
            e->x += d; /* (sic: the EXE adds the ground distance to x) */
            e->v4c = 1;
            ent_set_anim(t, e, 0x6b);
        }
        break;
    case 77: /* ent_update_77: waits 100 ticks, leaps in an arc, sinks, starts over */
        switch (e->v4c) {
        case 1:
            e->v50 = 0x64;
            e->v4c = 2;
            break;
        case 2:
            if (--e->v50 == 0) {
                e->hitW = e->hitH = 0x20;
                e->v4c = 3;
                ent_set_anim(t, e, 0x6d);
            }
            break;
        case 3:
            if (e->animCtl == -2) {
                ent_set_anim(t, e, 0x6e);
                e->v4c = 4;
            }
            break;
        case 4:
            ent_addy(e, e->vy);
            ent_addx(e, e->mirror ? -0x3e8 : 0x3e8);
            e->vy += 0xfa0;
            if (e->y >= 0x2e8) {
                e->v4c = 5;
                e->vy = (i32)0xffff8300;
                e->v50 = 0x32;
            }
            break;
        case 5:
            if (--e->v50 == 0) {
                e->hitW = e->hitH = 0;
                ent_set_anim(t, e, 0x5b);
                e->vy = (i32)0xffff5bf0;
                e->x = e->v54;
                e->y = e->v58;
                e->v4c = 1;
                break;
            }
            ent_addy(e, e->vy);
            ent_addx(e, e->mirror ? -0x3e8 : 0x3e8);
            e->vy += 0xfa0;
            break;
        default:
            e->x += e->mirror ? -5 : 5;
            e->v54 = e->x;
            e->v58 = e->y;
            e->vy = (i32)0xffff5bf0;
            e->v4c = 1;
            break;
        }
        break;
    case 30: { /* ent_update_30: snow Roman: strikes when the player stays within 65 px */
        if (e->v4c == 1) {
            if (e->animCtl == -2) {
                ent_set_anim(t, e, 0x60);
                e->v50 = 0x64;
                e->hitW = 0x1e;
                e->v4c = 0;
            }
            break;
        }
        bool close = false;
        if (nearest_player(e, pl, &dist, &px)) {
            e->mirror = !(px > e->x);
            close = dist <= 0x41;
        }
        if (close && e->v50 == 0) {
            e->v4c = 1;
            ent_set_anim(t, e, 0x5e);
            e->hitW = 0x73;
            break;
        }
        if (!close) e->v50 = 0x32;
        if (--e->v50 == 0) {
            e->v4c = 0;
            if (e->animId != 0x5d) ent_set_anim(t, e, 0x5d);
        }
        break;
    }
    case 49: popper(t, lv, e); break;
    case 108: /* ent_update_108: chariot; while it lives the camera does not scroll back */
        s->noScrollLeft = true;
        if (pl && t->cartridge && s->tick % 29 == 0) pl->sounds |= SOUND(FX_BULL);
        ent_addx(e, e->vx);
        break;
    case 109:
        if (pl && e->frame == 4 && e->animDelay == 1) pl->sounds |= SOUND(FX_WHIP);
        ent_addx(e, e->vx);
        break;
    case 24: /* ent_update_24: the chariot's place: it drives off (with 108 and 109) when the player comes facing right */
        if (e->v50 == 1) {
            ent_addx(e, e->vx);
            break;
        }
        e->v50 = 1;
        if (s->camX <= e->x && pl && !pl->facingLeft) {
            static const int PART[2][3] = {{0x6c, 0x50, 8}, {0x6d, 0x32, -0x30}};
            ent_set_anim(t, e, 0x44);
            e->blink = 0;
            e->vy = 0;
            e->vx = (i32)0xfffdd000;
            e->mirror = true;
            int x = e->x, y = e->y;
            for (int k = 0; k < 2; k++) {
                Entity *n = spawn_dynamic(s, t, PART[k][0], x + PART[k][1], y + PART[k][2]);
                if (!n) continue;
                n->blink = 0;
                n->vy = 0;
                n->vx = (i32)0xfffdd000;
                n->mirror = true;
            }
            break;
        }
        if (e->sen >= 0 && e->sen < s->numSen) s->spawned[e->sen] = false; /* may come back */
        ent_free(e);
        break;
    case 27: /* ent_update_27: Roman rolling barrels (176), one every 270 ticks */
        sprite(s, e->depth, e->x + (e->mirror ? -0x18 : 0x18), e->y, 0, 0x41); /* the next barrel, by his side */
        if (e->v4c != 0) {
            e->v4c--;
            break;
        }
        ent_set_anim(t, e, 0x41);
        {
            Entity *n = spawn_dynamic(s, t, 0xb0, e->x, e->y);
            if (n) {
                n->v58 = n->x;
                n->blink = 0;
                n->vy = (i32)0xfffe8000;
                n->vx = e->mirror ? (i32)0xffff0000 : 0x10000;
                n->mirror = true;
                if (pl) pl->sounds |= SOUND(FX_ROLL);
                n->v4c = 0x10e;
                e->v4c = 0x10e;
            }
        }
        break;
    case 176: /* ent_update_176: barrel: rolls and bounces for 270 ticks, can be ridden */
        if (lv->exeIndex == 0x17 || lv->exeIndex == 0x11) e->depth = 1;
        ent_addx(e, e->vx);
        e->vy += 0x1000;
        ent_addy(e, e->vy);
        d = probe(lv, e->x, e->y);
        if (d < 0 && d > -6) {
            e->y += d;
            if (pl && e->vy > 0x10000) pl->sounds |= SOUND(FX_BOUNCE);
            e->vy >>= 1;
            e->vy = -e->vy;
        }
        if (--e->v4c == 0) {
            ent_free(e);
            break;
        }
        if (e->v4c == 0x32) e->blink = 0x32;
        barrel_carry(s, e, pl);
        e->v58 = e->x;
        break;
    case 37: /* ent_update_37: Roman hiding by the lake: comes out as a patrolling Roman (6) */
        if (e->state == 0) {
            /* the nearer of both player structs, present or not */
            int ox = pl ? pl->x >> 16 : s->ghostX;
            int dO = ox - e->x, dA = s->ghostX - e->x;
            if (dO < 0) dO = -dO;
            if (dA < 0) dA = -dA;
            int tx = dO < dA ? ox : s->ghostX;
            d = tx - e->x;
            if (d < 0) d = -d;
            if (!e->mirror) {
                if (!(tx > e->x) || d > 0x3c || d < 0x28) break;
            } else {
                if (!(tx < e->x) || d > 0x78 || d < 0x64) break;
            }
            e->state = 1;
            ent_set_anim(t, e, 0x4f);
        } else if (e->animCtl == -2) {
            if (--e->hp != 0) {
                ent_set_anim(t, e, 0x4f);
                break;
            }
            int x = e->x, y = e->y;
            ent_free(e);
            Entity *n = spawn_dynamic(s, t, 6, x, y + 0x10);
            if (n) {
                n->senByte7 = 1;
                n->left = x - 0x64;
                n->right = x + 0x64;
                next = n;
            }
        }
        break;
    case 41: eagle(s, t, e); break;
    case 16: platform_offer(e, pl); break; /* ent_update_16: something to stand on */
    case 15: /* ent_update_15: a falling rock, or (with a partner) the weight on a seesaw */
        if (e->v58 == 0) {
            ent_set_anim(t, e, exe_i32(t, 0x43c06cu + (u32)(lv->exeIndex & 63) * 4));
            e->v58 = 1;
        }
        if (e->partner < 0) {
            ent_move(e);
            e->vy += 0x400;
            if (e->y > s->camY + 0xf8 || e->x < s->camX - 0x30 || e->x > s->camX + 0x170) {
                ent_free(e);
                *rock_out(s, 0) = 0; /* 0x432384 */
            }
            break;
        }
        {
            Entity *ss = &s->e[e->partner];
            e->animDelay = 0x7f;
            if (e->state == 0) { /* sitting on its end of the plank */
                int k = ss->animIndex;
                if (e->mirror) k = 2 - k;
                e->y = ss->y + exe_i32(t, 0x43c174u + (u32)k * 4);
            } else { /* thrown up: lands back on the plank */
                ent_addy(e, e->vy);
                e->vy += 0x1000;
                if (e->y > ss->y - ss->hitH + 4) {
                    e->state = 0;
                    e->vy = 0;
                    ss->v54 = 1;
                    ss->v58 = SEESAW_WEIGHT; /* (sic) see seesaw() */
                }
            }
        }
        break;
    case 13: seesaw(s, t, e, pl); break;
    case 11: fish(s, t, lv, e, pl); break;
    case 22: bandit(s, t, lv, e, pl); break;
    case 70: /* ent_update_70: dog: runs at 2 px/tick from 64 px behind its place; punched it turns and flees */
        if (e->state == 0) {
            e->vx = e->mirror ? -0x20000 : 0x20000;
            ent_addx(e, -(e->vx << 5));
            e->state++;
        }
        if (e->animId == 0x86) {
            ent_addx(e, e->vx);
            off_screen_ahead(s, e);
        } else if (e->animId == 0x87) {
            ent_addx(e, -(e->vx >> 4));
            if (e->animDelay <= 1) e->mirror = !e->mirror;
        } else if (e->animId == 0x88) {
            ent_addx(e, -e->vx);
            off_screen_ahead(s, e);
        }
        break;
    case 76: /* ent_update_76: Tonto: charges at 2 px/tick once a player is within 100 px; pushed back when hit */
        if (e->state == 0) {
            nearest_player(e, pl, &dist, &px);
            if (*player_found_flag(s) && dist <= 0x64) {
                e->state++;
                ent_set_anim(t, e, 0x8e);
            }
        } else if (e->state == 1) {
            ent_addx(e, e->mirror ? -0x20000 : 0x20000);
            d = probe(lv, e->x, e->y);
            if (d > 0x10) d = 4;
            e->y += d;
        } else if (e->state == 2) {
            ent_addx(e, e->mirror ? 0x4000 : -0x4000);
            if (e->animCtl == -2) {
                e->state = 0;
                ent_set_anim(t, e, 0x8d);
            }
        }
        break;
    case 4: shield_roman(s, t, e, pl); break;
    case 23: { /* ent_update_23: Whippy: a wall in the way; lashes at a player within 96 px */
        e->hitW = e->hitH = 0;
        if (e->animId == 0x1a) { /* the lash's reach by frame (table 0x43b904) */
            e->hitW = exe_i32(t, 0x43b904u + (u32)e->animIndex * 8);
            e->hitH = exe_i32(t, 0x43b908u + (u32)e->animIndex * 8);
        }
        if (lv->exeIndex == 1) e->mirror = true;
        if (e->state == 0) {
            e->state++;
            e->v4c = e->x; /* where the wall is, for when he is knocked out */
            for (int k = 0, ty = (int)((u32)e->y >> 4); k < 5 && ty >= 0; k++, ty--)
                level_col_set((Level *)lv, (int)((u32)e->x >> 4), ty, 2);
            break;
        }
        if (e->state == 2 || e->state == 3) {
            if (e->animCtl != -2) break;
            bool again = e->state == 3;
            e->state = 1;
            ent_set_anim(t, e, 0x19);
            if (!again) break;
        }
        nearest_player(e, pl, &dist, &px);
        if (dist > 0x60) break;
        if (lv->exeIndex != 1 && pl && (pl->x >> 16) >= e->x) {
            if (e->mirror) {
                e->x += 0x2b;
                e->mirror = false;
            }
        } else if (!e->mirror) {
            e->x -= 0x2b;
            e->mirror = true;
        }
        e->state = 2;
        ent_set_anim(t, e, 0x1a);
        break;
    }
    case 74: { /* ent_update_74: guard: strikes at whoever is within 54 px in front and not below him */
        e->hitW = 0x1e;
        e->hitH = 0x40;
        if (e->animId == 0x73) { /* striking: the reach grows with the frame (table 0x43bcb4) */
            e->hitW = exe_i32(t, 0x43bcb4u + (u32)e->animIndex * 8);
            e->hitH = exe_i32(t, 0x43bcb8u + (u32)e->animIndex * 8);
        }
        if (e->animId != 0x72) break;
        /* both player structs; one on the wrong side counts as distance 0 (sic) */
        int ox = pl ? pl->x >> 16 : s->ghostX, oy = pl ? pl->y >> 16 : s->ghostY;
        int dO = 1000, dA = 0;
        if (e->mirror) {
            if (e->x >= ox) dO = e->x - ox;
            if (e->x >= s->ghostX) dA = e->x - s->ghostX;
        } else {
            if (e->x <= ox) dO = ox - e->x;
            if (e->x <= s->ghostX) dA = s->ghostX - e->x;
        }
        int ty = oy;
        if (dO > dA) {
            dO = dA;
            ty = s->ghostY;
        }
        if (dO <= 0x36 && e->y >= ty) ent_set_anim(t, e, 0x73);
        break;
    }
    case 52: case 54: /* ent_update_52 / 54: javelin throwers: become 51 / 53 for good */
        e->type = e->type == 52 ? 0x33 : 0x35;
        /* fall through */
    case 51: case 53: /* ent_update_51 / 53: runners: wait off the screen, then run across at 2.5 px/tick */
        if (e->update == 0x41c879u || e->update == 0x41c859u) { /* (52 / 54 keep their own handler) */
            e->v4c = e->type == 51 ? 0x75 : 0x77;
            e->v58 = e->type == 51 ? 0x432458 : 0x432454;
            e->right = e->type == 51 ? 0x226 : 0x212;
            athlete(s, t, lv, e);
            break;
        }
        if (lv->exeIndex >= 0x19 && lv->exeIndex <= 0x1b) {
            e->v4c = e->type == 51 ? 0x75 : 0x77;
            e->v58 = e->type == 51 ? 0x432458 : 0x432454;
            e->right = e->type == 51 ? 0xa46 : 0xa2e;
            athlete(s, t, lv, e);
            break;
        }
        e->v4c = e->type == 51 ? 0x75 : 0x77;
        e->v58 = e->type == 51 ? 0x432458 : 0x432454;
        e->right = e->type == 51 ? 0xa46 : 0xa2e;
        if (e->state == 0) {
            if (e->mirror ? e->x <= s->camX + 0x140 : e->x >= s->camX + 0x140) break;
            e->v50 = 0x64;
            ent_set_anim(t, e, e->v4c);
            Entity *n = spawn_dynamic(s, t, 0x84, e->x, s->camY + 0x1e); /* the javelin it throws first */
            if (n) n->mirror = e->mirror;
            e->state++;
        }
        e->onCollide = 0x41eab5u;
        if (e->x < s->camX - 0x64) break;
        if (e->v50 != 0) { /* 100 ticks just outside the screen */
            e->v50--;
            e->x = e->mirror ? s->camX + 0x180 : s->camX - 0x40;
            break;
        }
        ent_addx(e, e->mirror ? -0x28000 : 0x28000);
        e->onCollide = 0x41eb08u;
        break;
    case 55: referee(s, e, pl); break;
    case 38: { /* ent_update_38: (RUGBY) the frame of every type-38 animation by where it is on the screen */
        int v = s->camX + 0x73 > e->x ? 0 : s->camX + 0xd7 > e->x ? 1 : 2;
        anim_poke(t, 0x43a716u, (u16)v);
        break;
    }
    case 0xc0: rugby_tackler(s, t, e); break;
    case 0xc1: rugby_ball(s, t, e, pl); break;
    case 0xc2: /* ent_update_194: "ball lost": after 160 ticks two Romans run off with it */
        if (++e->v4c == 0x1e0) {
            ent_free(e);
            break;
        }
        if (e->v4c == 0xa0 && s->game) {
            Rugby *r = &s->game->rugby;
            bool have = false;
            for (int i = 0; i < ENT_SLOTS; i++) have |= s->e[i].type == 0x5c;
            bool go = !have;
            if (have && (r->msgX < s->camX + 0x10 || r->msgX > s->camX + 0x150)) {
                for (int i = 0; i < ENT_SLOTS; i++)
                    if (s->e[i].type == 0x5c) s->e[i].type = -1;
                go = true;
            }
            if (go) {
                r->msgX = s->camX + 0x10;
                if (spawn_dynamic(s, t, 0x5c, s->camX + 0x10, 0xe0)) spawn_dynamic(s, t, 0x5c, s->camX + 0x20, 0xd0);
            }
        }
        e->x = s->camX + 0x96;
        break;
    case 0xc3: /* ent_update_195: the try message */
        e->x = s->camX + 0x96;
        break;
    case 0xc4: /* ent_update_196: the kicked ball: over the bar (y <= 103 at x 2720) is 2 points */
        if (e->v4c != 1 && e->x >= 0xaa0) {
            e->v4c = 1;
            if (s->game) {
                s->game->endCountdown = 0x28;
                if (e->y <= 0x67) {
                    s->game->rugby.score += 2;
                    s->game->rugby.crowdQuiet = false;
                }
            }
        }
        if (e->v50 != 0) {
            e->v50--;
            break;
        }
        ent_addx(e, e->vx);
        e->vy += 0x150;
        ent_addy(e, e->vy);
        if (s->game) s->game->rugby.ballX = e->x;
        break;
    case 141: bull(s, t, lv, e, pl); break;
    case 61: /* ent_update_61: a ledge in the arena that gives way once the bull hits a wall */
        if (!s->game) break;
        if (e->v4c != 1) {
            s->game->oly.bullStunned = false;
            e->v4c = 1;
        }
        if (s->game->oly.bullStunned) {
            if (e->v50 == 2) break;
            ent_set_anim(t, e, 0xbc);
            e->v50 = 2;
        }
        platform_offer(e, pl);
        break;
    case 56: /* ent_update_56: hurdle: knocked over it slides along the ground */
        if (e->state == 0) {
            e->y += 8;
            e->state++;
        } else if (e->state == 2) {
            ent_addx(e, e->vx);
            e->vy += 0x2000;
            ent_addy(e, e->vy);
            d = probe(lv, e->x, e->y);
            if (d < 0) {
                e->y += d;
                e->vy = 0;
                e->vx >>= 1;
            }
        }
        break;
    case 131: /* ent_update_131: a thrown javelin; where it sticks is the result */
        if (e->state != 0) break;
        ent_addx(e, e->vx);
        e->vy += 0x174;
        ent_addy(e, e->vy);
        if ((u32)e->v58 == OLY_RESULT_ADDR + 4 * OLY_PLAYER) { /* the camera follows the player's */
            s->camMode = 2;
            s->camFocusX = (i16)e->x;
            s->camFocusY = (i16)e->y;
        }
        {
            u32 a = 0x43c188u; /* {vy limit, frame} x 5: the frame by the slope */
            for (int k = 0; k < 5 && e->vy >= exe_i32(t, a); k++) a += 8;
            e->animIndex = exe_i32(t, a + 4);
            e->animDelay = 0x32;
        }
        if ((i16)e->y < e->v4c) break;
        e->y = e->v4c;
        e->state = 1;
        ent_set_anim(t, e, 0xd6);
        if (pl && (u32)e->v58 == OLY_RESULT_ADDR + 4 * OLY_PLAYER) pl->sounds |= SOUND(FX_CHEER);
        if (s->game && (u32)e->v58 - OLY_RESULT_ADDR < 12) s->game->oly.result[((u32)e->v58 - OLY_RESULT_ADDR) / 4] = e->x - e->right;
        break;
    case 32: /* ent_update_32: trapdoor: keeps three tiles of floor over its hole */
        if (s->game && s->game->trapdoorsGone) {
            ent_free(e);
            break;
        }
        trapdoor_tiles((Level *)lv, e, 0x82);
        break;
    case 132: /* ent_update_132: a javelin coming down from the top of the screen */
        if (e->state == 0) {
            e->vx = 0x20000;
            e->vy = 0x8000;
            e->state++;
        }
        if (e->y > s->camY + 0xd8) {
            ent_free(e);
            break;
        }
        ent_addx(e, -e->vx);
        ent_addy(e, e->vy);
        e->vy += 0x400;
        e->vx -= 0x200;
        if (e->vx < 0) e->vx = 0;
        break;
    case 57: { /* ent_update_57: tournament rider: sends off its companion (81), turns, rides away */
        if (e->state == 0) {
            Entity *n = spawn_dynamic(s, t, 0x51, e->x + 7, e->y - 0x19);
            if (n) {
                e->partner = (int)(n - s->e);
                n->partner = (int)(e - s->e);
                n->vx = (i32)0xffff0000;
                n->vy = (i32)0xfffec000;
            }
            e->state++;
            break;
        }
        if (e->animId == 0x99) { /* the nearer of both player structs (in the game or not) within 100 px */
            int dO = (pl ? pl->x >> 16 : s->ghostX) - e->x, dA = s->ghostX - e->x;
            if (dO < 0) dO = -dO;
            if (dA < 0) dA = -dA;
            if ((dO < dA ? dO : dA) < 0x64) {
                if (e->partner >= 0) {
                    s->e[e->partner].state = 1;
                    ent_set_anim(t, &s->e[e->partner], 0x9d);
                }
                ent_set_anim(t, e, 0x9a);
            }
        } else if (e->animId == 0x9a) {
            if (e->frame == 5 && e->animDelay == 1) e->mirror = !e->mirror;
        } else if (e->animId == 0x9b) {
            e->x += 5;
            if (e->x > s->camX + 0x140 + (int)((u32)e->hitW >> 1)) ent_free(e);
        }
        break;
    }
    case 81: /* ent_update_81: thrown off: flies in an arc, gone below y 1280 */
        if (e->y >= 0x500) {
            ent_free(e);
            break;
        }
        if (e->state == 0) break;
        ent_addy(e, e->vy);
        ent_addx(e, e->vx);
        e->vx = e->vx + 0x100 < 0 ? e->vx + 0x100 : 0;
        e->vy += 0x800;
        break;
    case 87: /* ent_update_87: boy who pushes a block (184) down when a player comes within 50 px */
        if (e->state == 0) {
            Entity *n = spawn_dynamic(s, t, 0xb8, e->x, e->y + 1);
            if (n) {
                e->partner = (int)(n - s->e);
                n->partner = (int)(e - s->e);
            }
            e->state++;
        } else if (e->state == 1) {
            /* FUN_0041872a: horizontal distance only */
            dist = 0x1000;
            if (pl && !pl->absent) {
                dist = (pl->x >> 16) - e->x;
                if (dist < 0) dist = -dist;
            }
            if (dist < 0x32) {
                if (e->partner >= 0) {
                    s->e[e->partner].state++;
                    ent_set_anim(t, &s->e[e->partner], 0xa1);
                }
                ent_set_anim(t, e, 0x9f);
                e->state++;
            }
        } else if (e->state == 2) {
            if (e->frame == 0xe && e->animDelay == 1) e->state++;
        }
        break;
    case 184: /* ent_update_184: the block: slides off when pushed, falls until it lands, then is a platform */
        if (e->v4c == 0) {
            e->x += 3;
            e->v4c++;
        }
        if (e->state == 1) {
            if (e->frame != 0 || e->animDelay != 1) break;
            e->state++;
        }
        if (e->state == 2) {
            e->y++;
            int cls;
            d = probe_class(lv, e->x, e->y, &cls);
            if (cls == 7 && d <= 0) {
                e->state++;
                e->onCollide = 0x41eab5u;
            }
        } else if (e->state == 3) {
            platform_offer(e, pl);
        }
        break;
    case 73: /* ent_update_73: boy falling into the river: a splash (99) after 127 ticks */
        if (e->state == 0) {
            e->v4c = 0x7f;
            e->vy = 0x8000;
            e->state++;
            break;
        }
        ent_addy(e, e->vy);
        e->vy += 0x400;
        if (e->y > 0xdc) {
            ent_free(e);
            break;
        }
        if (--e->v4c == 0) {
            if (pl) pl->sounds |= SOUND(FX_SPLASH);
            spawn_dynamic(s, t, 0x63, e->x, e->y - 8);
        }
        break;
    case 99: /* ent_update_99: splash */
        if (e->animCtl == -2) ent_free(e);
        break;
    case 83: /* ent_update_83: walks off at 3 px/tick, gone once off the screen ahead */
        if (e->state == 0) e->vx = e->mirror ? -0x30000 : 0x30000;
        ent_addx(e, e->vx);
        ent_ground_snap(lv, e);
        off_screen_ahead(s, e);
        break;
    case 72: /* ent_update_72: sculptor: chips (149) fly on frames 3 and 12 */
        if ((e->frame == 3 || e->frame == 0xc) && e->animDelay == 1) {
            if (pl) pl->sounds |= SOUND(FX_CHISEL);
            chips(s, t, e, 0x43be88u, 0x43bed8u);
        }
        break;
    case 84: /* ent_update_84: sculptor: chips on frame 14 */
        if (e->frame == 0xe && e->animDelay == 1) {
            if (pl) pl->sounds |= SOUND(FX_CHISEL);
            chips(s, t, e, 0x43bfe0u, 0x43c030u);
        }
        break;
    case 149: /* ent_update_149: a chip */
        ent_move(e);
        e->vy += 0x400;
        if (e->y > s->camY + 0xd0) ent_free(e);
        break;
    case 26: /* ent_update_26: Roman behind a tree trunk: hops 42 px towards a player within 120 px */
        trunk(s, t, e, pl);
        break;
    case 21: /* ent_update_21: rolling rock (gone at once in MOUNTAIN) */
        if (lv->exeIndex == 7) {
            ent_free(e);
            break;
        }
        if (e->state == 0) {
            e->state++;
            e->vy = 0;
            break;
        }
        ent_addx(e, e->mirror ? -0x20000 : 0x20000);
        d = probe(lv, e->x, e->y);
        if (d > 0x10) d = 4;
        e->y += d;
        break;
    case 47: case 78: /* ent_update_47: catapult: sits where its arm is (by animation frame) */
        if (e->v4c != 1) {
            e->v54 = e->x;
            e->v58 = e->y;
        }
        if (e->v50 == 1) { /* it has just thrown a player */
            ent_set_anim(t, e, 0xae);
            e->v50 = 0;
        }
        e->x = e->v54;
        e->y = e->v58;
        if (e->frame == 0) {
            e->x += e->mirror ? 0x13 : -0x13;
            e->y += 0x3a;
            e->v4c = 1;
            sprite(s, e->depth, e->x + (e->mirror ? -0x52 : 0x52), e->y, 1, 0x74u | (e->mirror ? 0x40000000u : 0)); /* its frame */
        } else if (e->frame == 2) {
            e->x += e->mirror ? -0xc : 0xc;
            e->y += 0x3a;
            if (e->hp != 0 && e->animId != 0xbe) sprite(s, e->depth, e->x - 0x28, e->y - 0x5c, 0xc, 0x70); /* manned: the Roman */
        } else if (e->frame == 3) {
            e->x += e->mirror ? -0x3c : 0x3c;
            e->y += 0x3a;
        }
        break;
    case 89: { /* ent_update_89: the Roman working a catapult: lobs rocks (189); while he lives it throws no players */
        Entity *cat = e->partner >= 0 ? &s->e[e->partner] : NULL;
        if (cat) cat->hp = 1;
        if (e->v4c == 0) {
            e->x += e->mirror ? -5 : 5;
            e->v4c = 1;
        }
        if (e->animCtl == -2) {
            ent_set_anim(t, e, 0xac);
            bool m = e->mirror;
            int par = e->partner;
            Entity *n = spawn_dynamic(s, t, 0xbd, e->x + 4, e->y + 5);
            if (n) {
                n->vx = 0x9999;
                n->vy = (i32)0xfffd0000;
                n->mirror = m;
                n->v50 = (i32)(e - s->e);
                n->partner = par;
                next = n;
            }
        }
        break;
    }
    case 189: /* ent_update_189: his rock: an arc; at y 424 it is gone and the catapult's arm swings */
        if (e->v54 != 1) {
            e->y -= 0xa;
            e->v54 = 1;
            e->x += e->mirror ? -0xd : 0xd;
        }
        if (e->vx <= 0) e->vx = 0x45;
        e->vx -= 0x45;
        ent_addx(e, e->mirror ? -e->vx : e->vx);
        e->vy += 0x1000;
        ent_addy(e, e->vy);
        if (e->vy >= 0 && e->y >= 0x1a8) {
            if (e->partner >= 0) s->e[e->partner].v50 |= 1;
            ent_free(e);
        }
        break;
    case 50: { /* ent_update_50: barrel to stand on and to push */
        bool wasPushed = e->v4c != 0;
        bool pushed = false, blocked = false;
        i32 *off = s->game ? &s->game->pushOff : &s->pushOff; /* 0x43c058 */
        if (pl && !pl->absent) {
            /* FUN_0041e085: the player walks against its side */
            int py = pl->y >> 16, hw = (int)((u32)e->hitW >> 1);
            px = pl->x >> 16;
            for (int pass = wasPushed ? 0 : 1; pass < 2 && !pushed; pass++) {
                if (pass == 1 && wasPushed) e->v4c = 0;
                if (py > e->y || py + 0x30 < e->y) continue;
                int gap = pl->facingLeft ? px - (e->x + *off) : (e->x - *off) - px;
                if (gap < 0 || gap > hw) continue;
                if (!(pl->input & (pl->facingLeft ? IN_LEFT : IN_RIGHT))) { /* touching, not pushing: stopped */
                    pl->x -= pl->vx;
                    pl->vx = 0;
                    continue;
                }
                int tx = pl->facingLeft ? e->x + *off - 0x70 : px + 0x80;
                int ti = ((int)((u32)e->y >> 4) - 1) * lv->widthTiles + (int)((u32)tx >> 4);
                blocked = ti < 0 || ti > lv->colSize || (level_col(lv, (int)((u32)tx >> 4), (int)((u32)e->y >> 4) - 1) & 0x1f) == 2;
                pushed = pl->state == PS_WALK || pl->state == PS_RUN;
                if (pushed && pass == 1) *off = 0x20;
            }
        }
        if (pushed) {
            e->v4c = 1;
            if (pl->animLock == 0) pl->anim.bank = pl->character == 0 ? 0x1e : 0x1e + 0x96;
            bool run = (pl->input & IN_RUN) != 0;
            i32 v = run ? 0x8000 : 0x4000, o = *off;
            if (pl->facingLeft) {
                v = -v;
                o = -o;
            }
            if (!blocked) {
                if (!wasPushed || s->tick % 20 == 0) pl->sounds |= SOUND(FX_PUSH);
                ent_addx(e, v);
            }
            pl_set_x(pl, e->x - o - (v >> (run ? 0xb : 0xa)));
        } else {
            if (wasPushed && pl && pl->state != PS_JUMP && pl->state != PS_DEAD) {
                pl->state = PS_STAND;
                pl->stateFrames = 0;
            }
            e->v4c = 0;
        }
        platform_offer(e, pl);
        break;
    }
    case 79: /* ent_update_79: floating wood: a platform that a punch sends 54 px along */
        if (e->state == 0) {
            e->x += e->mirror ? -3 : 3;
            e->state++;
            break;
        }
        if (e->state == 2) {
            e->x += e->mirror ? -2 : 2;
            if (--e->v4c == 0) e->state = 1;
        }
        platform_offer(e, pl);
        break;
    case 31: /* ent_update_31: sack: by animation: 0xb5 falls to the ground, 0xb6 lies there, 0xb7 bursts */
        if (e->animId == 0xb5) {
            ent_addy(e, e->vy + 0x10000);
            e->vy += 0x100;
            if (e->vy > 0x10000) e->vy = 0x10000;
            d = probe(lv, e->x, e->y);
            if (d < 0) {
                if (e->v4c != 0) {
                    e->v4c--;
                } else {
                    e->y += d;
                    ent_set_anim(t, e, 0xb6);
                }
            }
        } else if (e->animId == 0xb6) {
            e->v4c = 0x20;
        } else if (e->animId == 0xb7 && e->animCtl == -2) {
            ent_free(e);
        }
        break;
    case 40: { /* ent_update_40: lamp swinging on a chain (a pendulum off the sine table) */
        if (e->state == 0) {
            e->v4c = e->x;
            e->v50 = e->y;
            e->state++;
        }
        /* the angle swings +-200/1024 of a turn; the lamp hangs 116 px down the chain */
        u32 ang = (u32)((exe_i32(t, 0x43c774u + ((u32)e->v54 & 0x3ff) * 4) * 0xc8) >> 15) & 0x3ff;
        /* the chain's links (table 0x43bf50: their distances, the last the lamp's) */
        for (u32 k = 0; exe_i32(t, 0x43bf50u + (k + 1) * 4) != -1; k++) {
            int len = exe_i32(t, 0x43bf50u + k * 4);
            int lx = (exe_i32(t, 0x43c374u + ang * 4) * len) >> 15, ly = (exe_i32(t, 0x43c774u + ang * 4) * len) >> 15;
            sprite(s, 1, lx + e->v4c, ly + e->v50 + 4, 9, 0x71);
        }
        int ox = (exe_i32(t, 0x43c374u + ang * 4) * 116) >> 15, oy = (exe_i32(t, 0x43c774u + ang * 4) * 116) >> 15;
        int k = 1;
        while (k < 7 && exe_i32(t, 0x43bf8cu + (u32)k * 4) - ox < 0) k++;
        e->animIndex = exe_i32(t, 0x43bfa8u + (u32)k * 4);
        e->animDelay = 0x7f;
        e->x = ox + e->v4c;
        e->y = oy + e->v50 + 0xe;
        e->v54 += 4;
        break;
    }
    case 14: /* ent_update_14: pirate: throws a bouncing ball (100) or rolls a barrel (176), by SEN byte 7 */
        anim_poke(t, 0x43b18eu, e->senByte7 == 0 ? 1 : 6);
        if (e->frame == 0) {
            e->v4c = 0;
            nearest_player(e, pl, &dist, &px);
            if (pl) e->mirror = !((pl->x >> 16) > e->x); /* (whoever was found last) */
            break;
        }
        if (e->frame != 2 || e->v4c != 0) break;
        e->v4c = 1;
        if (e->y < s->camY) break;
        {
            Entity *n = spawn_dynamic(s, t, exe_i32(t, 0x43bf34u + (u32)(e->senByte7 & 1) * 4), e->x, e->y - 0x32);
            if (n) {
                n->mirror = e->mirror;
                n->blink = 0;
                n->vy = (i32)0xfffe8000;
                n->vx = e->mirror ? (i32)0xffff0000 : 0x10000;
                n->v4c = 0x118;
                if (pl) pl->sounds |= SOUND(FX_THROW);
            }
        }
        break;
    case 100: case 101: /* ent_update_100 / _101: ball: bounces eight times, each half as high, then rolls */
        if (e->update != 0x41d833u) {
            e->v54 = e->type == 101 ? 0x2a00 : 0x2000; /* gravity */
            e->v58 = e->type == 101 ? 0xb000 : 0x8000; /* speed */
            e->update = 0x41d833u;
        }
        if (e->state < 2) {
            e->animDelay = 0;
            e->vy = (i32)0xffff0000;
            e->state = 2;
        }
        ent_addx(e, e->mirror ? -e->v58 : e->v58);
        ent_addy(e, e->vy);
        d = probe(lv, e->x, e->y);
        if (d > 0 || e->vy < 0) {
            e->v4c = 0;
            e->vy += e->v54;
            if (e->vy >= 0x40000) e->vy = 0x40000;
        } else {
            e->y += d;
            if (e->v4c >= 8) {
                e->vy = 0;
            } else {
                e->vy = -e->vy >> 1;
                e->v4c++;
            }
        }
        break;
    case 107: /* ent_update_107: rock thrown across the screen (CROSSING) */
        ent_move(e);
        e->vy += e->v4c;
        e->vx += 0x200;
        if (e->vx >= 0) e->vx = 0;
        if (e->y > s->camY + 0x108 || e->x < s->camX - 0x40 || e->x > s->camX + 0x180) {
            ent_free(e);
            *rock_out(s, 1) = 0; /* 0x4323c8: the next one may come */
        }
        break;
    case 9: case 88: /* ent_update_09 / _88: platform that sinks 70 ticks after someone stands on it */
        if (e->update != 0x41ca40u) {
            e->v4c = e->type == 9 ? 0x80 : 0x82; /* its "sinking" animation */
            e->update = 0x41ca40u;
        }
        if (e->state == 0) {
            if (stoodOn) {
                e->v50 = 0x46;
                e->state++;
            }
            platform_offer(e, pl);
        } else if (e->state == 1 && --e->v50 != 0) {
            platform_offer(e, pl);
        } else if (e->state == 1 || e->state == 2) {
            if (e->state == 1) {
                ent_set_anim(t, e, e->v4c);
                e->state = 2;
            }
            e->y += 1;
        }
        break;
    case 10: { /* ent_update_10: two platforms on a rope: the one stood on sinks, its partner rises */
        anim_poke(t, 0x43addau, lv->exeIndex == 0x12 ? 0x12 : 0x11);
        e->v50 ^= 0x10000; /* +0x52: bobs up and down by a pixel */
        Entity *o = e->partner >= 0 ? &s->e[e->partner] : NULL;
        if (e->state == 0) {
            int low = e->y + 0x20; /* how far down it may go */
            e->state = 1;
            e->v4c = low;
            if (o) {
                o->state = 1;
                o->v4c = low;
                o->y = low;
            }
        }
        bool moving = (e->v50 & 0xffff) != 0;
        if (!moving && stoodOn && e->y < e->v4c) {
            e->v50 = (i32)(((u32)e->v50 & 0xffff0000u) | 0x40);
            e->v54 = 0x4000;
            if (o) {
                o->v50 = (i32)(((u32)o->v50 & 0xffff0000u) | 0x40);
                o->v54 = -0x4000;
            }
            moving = true;
        }
        if (moving && e->y < e->v4c) {
            ent_addy(e, e->v54);
            e->v50--;
            if (o) {
                ent_addy(o, -e->v54);
                o->v50--;
            }
        }
        e->y += (e->v50 & 0xffff0000) ? 1 : -1;
        sprite(s, 0, e->x, e->y + (i16)((u32)e->v50 >> 16) + 8, e->v58 + 0xd, 0x62); /* the rope */
        if (++e->v58 >= 3) e->v58 = 0; /* rope frame */
        platform_offer(e, pl);
        break;
    }
    case 28: /* ent_update_28: old woman throwing things (187), one at a time */
        if (e->v50 == 1) {
            e->v4c = 1;
            e->v50 = 0;
            ent_set_anim(t, e, 0x95);
            break;
        }
        if (e->v4c == 0) {
            e->y += 0x18;
            e->x += e->mirror ? -4 : 4;
            e->v4c = 1;
        }
        if (e->animCtl == -2) {
            ent_set_anim(t, e, 0x97);
            bool m = e->mirror;
            Entity *n = spawn_dynamic(s, t, 0xbb, e->x + 4, e->y + 5);
            if (n) {
                n->vx = 0x4e20;
                n->mirror = m;
                n->v50 = (i32)(e - s->e);
                next = n;
            }
        }
        break;
    case 187: /* ent_update_187: what she throws */
        if (e->v4c == 1) {
            if (e->animCtl == -2) {
                int owner = e->v50;
                ent_free(e);
                if (owner >= 0 && owner < ENT_SLOTS) s->e[owner].v50 = 1;
            }
            break;
        }
        if (e->v54 != 1) {
            e->y += 0xa;
            e->v54 = 1;
            e->x += e->mirror ? -0xd : 0xd;
        }
        if (e->vx <= 0) e->vx = 0x100;
        e->vx -= 0x100;
        ent_addx(e, e->mirror ? -e->vx : e->vx);
        ent_addy(e, 0x11170);
        if (probe(lv, e->x, e->y) < 0) {
            e->v4c = 1;
            e->y += 5;
            ent_set_anim(t, e, 0x98);
        }
        break;
    case 17: { /* ent_update_17: Roman at a tent throwing pila (117) while a player is in range */
        if (e->v4c == 0) {
            e->y += 0x12;
            e->v4c = 1;
        }
        /* FUN_0041bc30: how many of the two player structs are in range */
        int ax = s->ghostX, ox = pl ? pl->x >> 16 : s->ghostX, inRange;
        if (!e->mirror) inRange = (ax >= e->x - 0x96 && ax <= e->x - 0x32) + (ox >= e->x - 0x96 && ox <= e->x - 0x32);
        else /* (sic: the mirrored test compares its own two limits with the players) */
            inRange = (e->x + 0xaa >= ax && e->x + 0xaa <= ox) + (e->x + 0x50 >= ax && e->x + 0x50 <= ox);
        if (e->state == 0) {
            if (inRange) {
                e->state = 1;
                ent_set_anim(t, e, 0x48);
            }
        } else if (e->state == 1) {
            if (e->animCtl == -2) {
                e->state = 2;
                ent_set_anim(t, e, inRange ? 0x49 : 0x4a);
            }
        } else if (e->state == 2) {
            if (e->animCtl == -2) {
                e->state = 0;
                ent_set_anim(t, e, 0x47);
            } else if (e->frame == 8 && e->animDelay == 1) {
                Entity *n = spawn_dynamic(s, t, 0x75, e->x, e->y - 0x20);
                if (n) {
                    n->mirror = !e->mirror;
                    n->vx = !e->mirror ? -0x20000 : e->v58 == 1 ? 0xa000 : 0x20000;
                    n->vy = e->mirror && e->v58 == 1 ? 0x5000 : 0x1000;
                    n->v50 = e->mirror && e->v58 == 1 ? 0x150 : 0x300;
                }
            }
        }
        break;
    }
    case 117: /* ent_update_117: pilum from the tent */
        if (e->y >= s->camY + 0xc8) {
            ent_free(e);
            break;
        }
        ent_move(e);
        e->vx += e->mirror ? -0x300 : 0x300;
        e->vy += e->v50;
        break;
    case 71: /* ent_update_71: Egyptian Roman throws a spear (118) on frame 3 */
        if (e->frame == 3 && e->animDelay == 1) {
            Entity *n = spawn_dynamic(s, t, 0x76, e->x, e->y);
            if (n) n->mirror = e->mirror;
        }
        break;
    case 118: /* ent_update_118: spear: 1 px/tick sideways, up and then ever faster down */
        if (e->state == 0) {
            e->vx = e->mirror ? -0x10000 : 0x10000;
            e->v50 = (i32)0xfffff000;
            e->y -= 0x10;
            e->state++;
        }
        if (e->y >= s->camY + 0xc8) {
            ent_free(e);
            break;
        }
        ent_move(e);
        e->vy += e->v50;
        e->v50 += 0x160;
        break;
    case 46: /* ent_update_46: bee: a looping path, turning at its bounds */
        if (!e->mirror && e->x < e->left) e->mirror = true;
        else if (e->mirror && e->x > e->right) e->mirror = false;
        path_move(e, t->beePath);
        break;
    case 60: { /* ent_update_60: centurion: patrols, strikes at 30-40 px, flinches when hit */
        int cls;
        if (e->state == 0) {
            nearest_player(e, pl, &dist, &px);
            if (dist >= 0x1e && dist <= 0x28) {
                e->state = 1;
                e->mirror = px < e->x;
                ent_set_anim(t, e, 0x24);
            } else {
                if ((s->frameCounter & 1) == 0 && ++e->v4c > 6) e->v4c = 1;
                if (e->mirror) {
                    e->x--;
                    d = probe_class(lv, e->x - 0x10, e->y, &cls);
                    if (d > 8 || cls == 6 || !(e->x > e->left)) e->mirror = false;
                } else {
                    e->x++;
                    d = probe_class(lv, e->x + 0x10, e->y, &cls);
                    if (d > 8 || cls == 6 || !(e->x < e->right)) e->mirror = true;
                }
            }
        } else if (e->state == 1) {
            e->v4c = 0;
            if (e->animIndex != 0) {
                if (e->mirror) hr->left -= 0x34;
                else hr->right += 0x34;
            }
            if (e->animCtl == -2) {
                e->state = 0;
                ent_set_anim(t, e, 0x23);
                break;
            }
        } else {
            if (e->animCtl == -2) {
                e->state = 0;
                ent_set_anim(t, e, 0x23);
            }
            break;
        }
        if (lv->exeIndex != 0x13) ent_ground_snap(lv, e);
        break;
    }
    case 29: /* ent_update_29: branch: gives way 30 ticks after someone stands on it */
        if (e->state == 0) {
            if (stoodOn) {
                e->v50 = 0x1e;
                e->state = 1;
            }
            platform_offer(e, pl);
        } else if (e->state == 1 && --e->v50 != 0) {
            platform_offer(e, pl);
        } else if (e->state == 1 || e->state == 2) {
            if (e->state == 1) {
                ent_set_anim(t, e, 0x4d);
                e->state++;
                e->vy = 0x8000;
            }
            ent_addy(e, e->vy);
            e->vy += 0x800;
            if (e->y > s->camY + 0xc8 + e->hitH) {
                e->state = 3;
                ent_set_anim(t, e, 0x4e);
            }
        }
        break;
    case 116: /* ent_update_116: thrown helmet (centurion's): up to camY-64, then falls */
        e->x += e->vx;
        e->y += e->vy;
        if (e->state == 0) {
            if (e->y <= s->camY - 0x40) {
                e->depth = 2;
                e->vx >>= 1;
                e->vy = 2;
                e->state = 1;
                ent_set_anim(t, e, 0x30);
            }
        } else if (s->camY + 0x108 <= e->y) {
            ent_free(e);
        }
        break;
    case 146: case 186: /* ent_update_146: feather: drifts 120 ticks, blinks 60 frames, gone */
        ent_move(e);
        if (e->state == 0) {
            if (e->v4c != 0) {
                e->v4c--;
            } else {
                e->blink = 0x3c;
                e->state++;
            }
        } else if (e->blink == 0) {
            ent_free(e);
        }
        break;
    case 25: /* ent_update_25: Roman hiding in a bush (states via table 0x43b8f0) */
        switch (e->state) {
        case 0:
            if (bush_sees_player(e, pl)) {
                e->state = 1;
                e->v50 = e->y;
                e->v54 = e->x;
                ent_set_anim(t, e, 0xf);
            }
            break;
        case 1:
            if (e->animCtl == -2) e->state = 2;
            break;
        case 2: /* follow the player inside the bounds, bobbing */
            if (!bush_sees_player(e, pl)) {
                e->state = 3;
                break;
            }
            if (e->mirror) {
                e->x--;
                if (e->x <= e->left) {
                    e->mirror = false;
                    e->state = 3;
                    break;
                }
            } else {
                e->x++;
                if (e->x >= e->right) {
                    e->mirror = false;
                    e->state = 3;
                    break;
                }
            }
            e->y = e->v50 - (e->x & 1);
            break;
        case 3: /* back home */
            if (bush_sees_player(e, pl)) {
                e->state = 2;
                break;
            }
            if (e->x != e->v54) {
                if (e->x > e->v54) {
                    e->mirror = true;
                    e->x--;
                } else {
                    e->mirror = false;
                    e->x++;
                }
                e->y = e->v50 - (e->x & 1);
            } else {
                e->state = 4;
                ent_set_anim(t, e, 0x10);
            }
            break;
        case 4:
            if (e->animId == 0xe) e->state = 0;
            break;
        }
        break;
    case 5: { /* ent_update_05: Roman patrols; flees at 4 px/tick when the player gets close */
        int cls;
        if (e->state == 0) {
            nearest_player(e, pl, &dist, &px);
            if (dist <= 0x20) {
                e->mirror = !e->mirror;
                e->state = 1;
                ent_set_anim(t, e, 0x26);
                e->v4c = 0x1e;
                break;
            }
            if ((s->frameCounter & 1) == 0 && ++e->v4c > 6) e->v4c = 1; /* legs */
            if (e->mirror) {
                e->x--;
                d = probe_class(lv, e->x - 0x10, e->y, &cls);
                if (d > 8 || cls == 6 || e->x <= e->left) e->mirror = false;
            } else {
                e->x++;
                d = probe_class(lv, e->x + 0x10, e->y, &cls);
                if (d > 8 || cls == 6 || e->x >= e->right) e->mirror = true;
            }
            break;
        }
        if (e->v4c != 0) {
            if (--e->v4c != 0) break;
            spawn_dynamic(s, t, 0x77, e->x, e->y);
        }
        e->x += e->mirror ? -4 : 4;
        if (probe(lv, e->x + (e->mirror ? -0x10 : 0x10), e->y) > 8) e->mirror = !e->mirror;
        break;
    }
    case 35: case 36: /* boats: 35 is Asterix's (0x432ddc), 36 Obelix's (0x432e90) */
        if (!pl || (e->type == 36) != (pl->character == 0)) {
            ent_free(e);
            break;
        }
        boat(s, t, lv, e, pl);
        break;
    case 0x6e: /* 0x41af28: Roman out of the bush faces the nearest player */
        nearest_player(e, pl, &dist, &px);
        e->mirror = !(px >= e->x);
        break;
    case 1: case 2: case 3: case 6: case 7: case 8: roman(s, t, lv, e, pl, hr); break;
    case 34:
    case 62: path_move(e, t->pathScript34); break;
    case 0x73: /* ent_update_115: thrown helmet: up to camY-64, then falls */
        e->x += e->vx;
        e->y += e->vy;
        if (e->state == 0) {
            if (e->y <= s->camY - 0x40) {
                e->depth = 2;
                e->vx >>= 1;
                e->vy = 2;
                e->state = 1;
                ent_set_anim(t, e, 0x1e);
            }
        } else if (s->camY + 0x108 <= e->y) {
            ent_free(e);
        }
        break;
    case 63: /* ent_update_63: bonus block: platform, bounce after a hit */
        if (e->state != 0 && (s->frameCounter & 3) == 0) {
            static const i8 BOUNCE[] = {-5, -4, -2, -1, 0, 1, 2, 4, 5};
            int k = e->v4c / 4;
            e->v4c += 4;
            if (k < 9) {
                e->y += BOUNCE[k];
            } else { /* 0x80 end marker: added then subtracted */
                if (e->state == 2 && ++e->v50 < 10) {
                    e->state = 0;
                    e->onHit = 0x41f09fu;
                    e->v4c = 0;
                } else {
                    ent_free(e);
                    break;
                }
            }
        }
        platform_offer(e, pl);
        break;
    case 64: case 65: case 66: case 67: case 68: case 69:
        /* ent_update_64: per-level value into shared animation data */
        if (lv->exeIndex >= 0 && lv->exeIndex < 50) anim_poke(t, 0x43a3c0u, t->levelItemAnim[lv->exeIndex]);
        break;
    case 0xa5: case 0xa6: case 0xa7: case 0xa8: case 0xa9: case 0xaa: /* ent_update_165: rising icon */
        if (e->state != 1) {
            if ((s->frameCounter & 1) == 0) break;
            e->y--;
            if (++e->v4c < 0x20) break;
            e->state = 1;
            ent_set_anim(t, e, 0x14);
        }
        if (e->animCtl == -2) ent_free(e);
        break;
    case 33: /* ent_update_33: boar charges 2 px/tick, turns at drops and bounds */
        if (lv->exeIndex == 0x12) {
            e->left = 0;
            e->right = 10000;
        }
        ent_ground_snap(lv, e);
        if (e->state == 0) {
            if (!e->mirror) {
                e->x += 2;
                if (probe(lv, e->x + 2, e->y) < 5 && e->x < e->right) break;
            } else {
                e->x -= 2;
                if (probe(lv, e->x - 2, e->y) < 5 && e->left < e->x) break;
            }
            e->state = 1;
            ent_set_anim(t, e, 0x13);
        } else if (e->animCtl == -2) {
            e->mirror = !e->mirror;
            e->state = 0;
            ent_set_anim(t, e, 0x12);
        }
        break;
    case 0x8e: /* ent_update_142: sparkle, gone when the animation holds */
    case 0x77: case 0x7c: case 0x7d: /* 0x41aef4: gone when the animation holds */
        if (e->animCtl == -2) ent_free(e);
        break;
    case 0x7f: case 0x80: /* 0x41af0b: score text floats up for 64 ticks */
        e->y--;
        if (++e->v4c == 0x40) ent_free(e);
        break;
    case 0x7e: { /* ent_update_126: knocked-out body bounces */
        if (e->state == 0) {
            ent_addx(e, e->vx);
            e->vy += 0x1000;
            ent_addy(e, e->vy);
            bool wl, wr;
            ent_walls(lv, e->x, e->y, 0x20, &wl, &wr);
            if (wl || wr) {
                e->vx = -e->vx;
                ent_addx(e, e->vx);
            }
            d = probe(lv, e->x, e->y);
            if (d < 0) {
                e->y += d;
                e->vx >>= 1;
                e->vy >>= 1;
                e->vy = -e->vy;
            }
        }
        if (e->animCtl == -2) ent_free(e);
        break;
    }
    case 80:
        /* ent_update_80 writes into the shared animation data: anim 0, entry 0
         * delay (0x43a1dc) = ((x >> 2) & 0xc) + 30. Entities spawned later
         * inherit it. The game never restores it, neither do we. */
        if (t->numAnims > 0 && t->animScripts[0]) t->animScripts[0][2] = (u16)(((e->x >> 2) & 0xc) + 0x1e);
        break;
    default:
        break;
    }
    return next;
}

/* FUN_0041ed16: the player's inner half overlaps the entity's hit range */
static bool narrow(const Player *pl, const HitRange *hr) {
    int q = (pl->x >> 16) + (pl->width >> 2);
    return q > hr->left && q - (pl->width >> 2) * 2 < hr->right;
}

/* Like jump and punch timing, incoming hits follow the selected behavior.
 * The PAL cartridge removes 5/6/8 health per ordinary hit and twice that
 * for heavy strikes. The PC collision handlers use separate damage values. */
static void contact_hit(EntitySim *s, Entity *e, Player *p, int damage) {
    bool heavy = e->type == 18 || e->type == 60 || e->type == 74;
    bool ordinary = (e->type >= 1 && e->type <= 8) || e->type == 40 || e->type == 70 ||
                    e->type == 83 || e->type == 101;
    if (!p->snes || (!ordinary && !heavy)) {
        player_hurt(p, e->x, damage, s->difficulty);
        return;
    }
    int amount = s->difficulty == 2 ? 8 : s->difficulty == 1 ? 6 : 5;
    player_hit(p, e->x, heavy ? 2 * amount : amount);
}

/* The onCollide routines (+0x64), called when the player touches the entity. */
static void ent_collide(EntitySim *s, EntityTables *t, const Level *lv, Entity *e, Player *pl, const HitRange *hr) {
    int px = pl->x >> 16, py = pl->y >> 16;
    switch (e->onCollide) {
    case 0x41ecc0u: /* ent_collide_01: Romans and the like */
        if (narrow(pl, hr)) contact_hit(s, e, pl, 10);
        break;
    case 0x41ecd9u: /* ent_collide_60: centurion */
        if (narrow(pl, hr)) contact_hit(s, e, pl, 0xf);
        break;
    case 0x41ecf2u: /* ent_collide_22: bandit, once he is up */
        if (e->state > 1 && narrow(pl, hr)) contact_hit(s, e, pl, 5);
        break;
    case 0x41f6d8u: /* ent_collide_15: rocks, only the falling ones */
        if (e->senByte7 == 0) break;
        /* fall through */
    case 0x41eae3u: /* ent_collide_14 */
    case 0x41eab6u: /* ent_collide_183 */
        if (e->hitW + e->hitH != 0 && narrow(pl, hr)) contact_hit(s, e, pl, 6);
        break;
    case 0x41eb08u: /* ent_collide_24: chariot and co. */
        contact_hit(s, e, pl, 10);
        break;
    case 0x41eb16u: /* ent_collide_176: barrel, unless the player is on top */
        if (py + 0x10 > e->y) contact_hit(s, e, pl, 10);
        break;
    case 0x41e95bu: /* ent_collide_26 */
    case 0x41e969u: /* ent_collide_117 */
        contact_hit(s, e, pl, 5);
        break;
    case 0x41f6ebu: /* ent_collide_25: bush Roman, once out */
        if (e->state != 0) contact_hit(s, e, pl, 10);
        break;
    case 0x41eb74u: /* ent_collide_126: catch the knocked-out body */
        pl->score += 100;
        collected(s, t, e);
        break;
    case 0x41eb38u: award_coin(s, e, pl); collected(s, t, e); break; /* 68 */
    case 0x41eb42u: award_star(pl); collected(s, t, e); break;      /* 67 */
    case 0x41eb4cu: award_life(pl); collected(s, t, e); break;      /* 64 */
    case 0x41eb56u: memo_take(s, e); award_health(pl); collected(s, t, e); break; /* 69 */
    case 0x41eb60u: award_potion(pl); collected(s, t, e); break;    /* 65 */
    case 0x41eb6au: pl->score += 100; collected(s, t, e); break;    /* 66 */
    case 0x41f22au: /* ent_collide_32: trap door, stamped open from above */
        if (!(py > pl->prevY) || pl->lastDelta > 0) break;
        if (--e->hp != 0) {
            ent_set_anim(t, e, 0x3c);
            break;
        }
        ent_free(e);
        trapdoor_tiles((Level *)lv, e, 0);
        break;
    case 0x41f467u: { /* ent_collide_47: catapult, once its Roman is gone: throws the player */
        if (e->hp != 0) break;
        int dx = e->x - px;
        if (e->mirror) dx = -dx;
        if (dx < 0x1e || pl->vy < 0) break;
        i32 v = lv->exeIndex == 0x30 ? 0xd0000 : 0x280000;
        if (e->mirror) v = -v;
        if (lv->exeIndex == 0x10 && e->x <= 0x267) v = 0x78000;
        else if (e->x == 0x1b2c && e->y == 0xc0) v >>= 2;
        pl->vx = v;
        pl->vy = -0x40000;
        pl->launched = true;
        player_set_state(pl, PS_JUMP);
        pl->stateFrames = 2;
        e->v50 = 1;
        break;
    }
    case 0x41e75fu: /* ent_collide_192: the tackle */
        if (pl->rugbyBall == 4 || pl->rugbyBall == 0 || pl->rugbyBall == 5 || pl->rugbyBall == 6 || e->v4c == 4) break;
        if (s->ast && pl == s->ast && pl->rugbyBall == 1) {
            const Player *obe = s->obe;
            if (obe && obe->rugbyBall == 0 && (pl->x >> 16) < (obe->x >> 16)) break;
        }
        ent_set_anim(t, e, 0xdf);
        player_set_state(pl, 0xc);
        e->v4c = 4;
        e->vx = 0x7530;
        e->vy = (i32)0xffff63c0;
        break;
    case 0x41f66au: /* ent_collide_56: running into a hurdle: down it goes, and the player too */
        if (py + 4 < e->y || px - 0xc > e->x || px + 0xc < e->x) break;
        pl->anim.bank = pl->character == 1 ? 0x25 + 0x96 : 0x25;
        pl->anim.frame = 0;
        pl->state = 5;
        e->state = 2;
        e->onCollide = 0x41eab5u;
        e->vx = pl->vx;
        e->vy = 0;
        break;
    default: break;
    }
}

void entsim_frame(EntitySim *s) {
    for (int i = 0; i < ENT_SLOTS; i++)
        if (s->e[i].type != -1 && s->e[i].blink != 0) s->e[i].blink--;
}

static void ent_turn(EntitySim *s, EntityTables *t, const Level *lv, Entity *e, Player *pl, int camX, int camY);

/* FUN_0041821d: one player against the entity; true when onCollide ran */
static bool collide_player(EntitySim *s, EntityTables *t, const Level *lv, Entity *e, Player *pl, const HitRange *hr) {
    if (!pl || pl->absent || pl->state == 9 || pl->outOfPlay != 0) return false;
    int pw = pl->width, px = pl->x >> 16;
    int c = px + (pw >> 1);
    if (!(hr->left < c && c - (pw >> 1) * 2 < hr->right)) return false;
    int ey = e->y;
    if (e->type == 0x13 || (e->type >= 0x40 && e->type <= 0x45)) ey += 0x10;
    int dy = (pl->y >> 16) - ey;
    if (dy < 0) dy = -dy;
    /* Obelix's struct (0x432e90) gets a taller reach, as do level 0x1a and type 0x20 */
    int reach = (pl->character == 0 || lv->exeIndex == 0x1a || e->type == 0x20) ? 0x1f : 0x11;
    if (dy >= reach || (e->flags && !hit_allowed(e, pl))) return false;
    ent_collide(s, t, lv, e, pl, hr);
    return true;
}

void entsim_tick(EntitySim *s, const LevelEntities *le, EntityTables *t, const Level *lv, Player *pl,
                 int camX, int camY) {
    s->camX = camX;
    s->camY = camY;
    s->noScrollLeft = false;
    if (pl) pl->platDelta = 100; /* entities_update resets 0x432e1c / 0x432ed0 */
    /* DOS renders once per 60.26 Hz timer tick and runs 1 or 2 logic ticks per
     * render (alternating), so the render-frame counter is a function of the
     * logic tick. */
    if (!s->externalFrame) s->frameCounter = (2 * s->tick + (u32)s->framePhase) / 3 + (u32)s->frameOffset;
    s->tick++;
    /* The PAL game periodically calls out visible animals. Use a fixed
     * interval within its 64..95 frame range so audio cannot change the
     * gameplay RNG. One bit per species keeps swarms from stacking. */
    if (t->cartridge && pl && s->tick % 144 == 0) {
        for (int i = 0; i < ENT_SLOTS; i++) {
            const Entity *e = &s->e[i];
            if (e->x < camX || e->x >= camX + 320 || e->y < camY || e->y >= camY + 240) continue;
            if (e->type == 19) pl->sounds |= SOUND(FX_BIRD);
            if (e->type == 46) pl->sounds |= SOUND(FX_BEES);
            if (e->type == 70) pl->sounds |= SOUND(FX_DOG);
        }
    }
    for (int i = 0; i < ENT_SLOTS; i++) {
        s->preAnimFrame[i] = s->preAnimBank[i] = -1;
        s->freedInUpdate[i] = 0;
        s->turnLogged[i] = false;
        s->handedOver[i] = false;
    }
    s->romanCount = 0;
    if (s->game) s->game->romanCount = 0;
    for (int i = 0; i < ENT_SLOTS; i++) {
        if (s->e[i].type == -1) continue;
        ent_turn(s, t, lv, &s->e[i], pl, camX, camY);
        /* the game logs a slot freed during its own turn as 0xFFFF (a later
         * turn may put a new entity there, which then waits for the next tick) */
        s->freedInUpdate[i] = s->e[i].type == -1;
    }
    spawn_edges(s, le, t, lv, camX, camY);
}

/* One entity's turn of entities_update: its handler, the despawn check, the
 * player collision, the animation step. */
static void ent_turn(EntitySim *s, EntityTables *t, const Level *lv, Entity *e, Player *pl, int camX, int camY) {
    if (e->type < 8) {
        s->romanCount++;
        if (s->game) s->game->romanCount++;
    }
    HitRange hr;
    hr.left = e->x - (int)((u32)e->hitW >> 1);
    hr.right = hr.left + (int)((u32)e->hitW >> 1) * 2;
    Entity *own = e;
    e = ent_handler(s, t, lv, e, pl, &hr);
    if (e != own) s->handedOver[own - s->e] = true;
    /* entities_update goes on with the despawn check, the collision and the
     * animation step even when the handler (or the despawn) has just freed the
     * entity: a breaking jug still hurts in its last tick */
    int slot = (int)(e - s->e);
    /* FUN_004182f5: despawn when the entity and its partner are both far */
    if (!(lv->exeIndex >= 25 && lv->exeIndex <= 27) && e->type != 0x8d && e->type != 0x2f && e->type != 0x4e) {
        bool near = in_range(e, camX, camY);
        /* the partner slot counts by its last position even when it is free (0x41834c) */
        if (e->partner >= 0 && in_range(&s->e[e->partner], camX, camY)) near = true;
        if (!near) {
            int p = e->partner;
            despawn(s, slot);
            if (p >= 0) despawn(s, p);
        }
    }
    /* FUN_004181a9: player collision -> onCollide; Asterix's struct first
     * (when it plays), and Obelix's only if that did not collide (except for
     * types 0xc0, 0x2f, 0x4e) */
    if (e->onCollide != 0x41eab5u) {
        bool hit = s->ast && collide_player(s, t, lv, e, s->ast, &hr);
        if (!hit || e->type == 0xc0 || e->type == 0x2f || e->type == 0x4e) collide_player(s, t, lv, e, pl, &hr);
    }
    if (e->type != -1) {
        s->preAnimFrame[slot] = e->frame;
        s->preAnimBank[slot] = e->bank;
        s->atTurn[slot] = *e;
        s->turnLogged[slot] = true;
    }
    ent_anim_tick(t, e);
}

/* ── Drawing (FUN_004183e8) ─────────────────────────────────────────────── */

#define BANK_ROMANS1 0x34
#define BANK_ROMANS4 0x61

static void draw_one(Framebuffer *fb, const LevelEntities *le, const EntityTables *t, const Entity *e, int camX,
                     int camY) {
    int bankIdx = e->bank - ENT_FIRST_BANK;
    if (bankIdx < 0 || bankIdx >= t->numBanks) return;
    const SprBank *b = &le->banks[bankIdx];
    int sx = e->x - camX, sy = e->y - camY;
    if (e->type == 0x1a) sy += 3;
    if (e->bank == 0x3d) sy += 4;
    if (e->bank == BANK_ROMANS1 && e->frame >= 10 && e->frame < 20) {
        int dx = t->romanBodyDx[e->frame - 10], dy = t->romanBodyDy[e->frame - 10];
        spr_draw(fb, b, e->v4c, sx, sy, e->mirror, false);
        spr_draw(fb, b, e->frame, sx + (e->mirror ? -dx : dx), sy - 10 + dy, e->mirror, false);
        return;
    }
    if (e->bank == BANK_ROMANS4) {
        spr_draw(fb, b, e->v4c, sx, sy, e->mirror, false);
        spr_draw(fb, b, e->frame, sx, sy - 10, e->mirror, false);
        return;
    }
    spr_draw(fb, b, e->frame, sx, sy, e->mirror, false);
}

static int cmp_ent_y(const void *a, const void *b) {
    const Entity *const *ea = a, *const *eb = b;
    return (*ea)->y - (*eb)->y;
}

void entsim_draw(Framebuffer *fb, const EntitySim *s, const LevelEntities *le, const EntityTables *t, int camX,
                 int camY, int pass) {
    const Entity *order[ENT_SLOTS];
    int n = 0;
    for (int i = 0; i < ENT_SLOTS; i++) {
        const Entity *e = &s->e[i];
        if (e->type == -1) continue;
        if (e->blink && !(e->blink & 2)) continue;
        if ((pass == 0) != (e->y <= le->depth)) continue;
        order[n++] = e;
    }
    qsort(order, (size_t)n, sizeof order[0], cmp_ent_y);
    for (int i = 0; i < n; i++) draw_one(fb, le, t, order[i], camX, camY);
}

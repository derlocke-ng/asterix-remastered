#include "olympics.h"
#include "game.h"
#include "drawlist.h"

#define IPART(v) ((v) >> 16)

void oly_hammer_sample(Olympics *o, u16 input) {
    o->hammerIndex++;
    u32 k = o->hammerIndex & 0x7f;
    /* player 2 has no keys here */
    o->hammer[0][k] = !(o->hammerPrev[0] & IN_RUN) && (input & IN_RUN);
    o->hammerPrev[0] = input;
    o->hammer[1][k] = 0;
    o->hammerPrev[1] = 0;
}

/* FUN_00412e1f: run-key presses among the last 128 samples (an 8-bit sum)
 * times 300 / 128, at most 40. Kept in +0x58 (the health field); returned
 * as a 16.16 speed of that many 1/16 px per tick. (A table by difficulty
 * follows, but the code jumps over it.) */
static i32 speed(Olympics *o, Player *p) {
    u8 n = 0;
    for (int k = 0; k < 128; k++) n = (u8)(n + o->hammer[0][k]);
    u32 v = (u32)n * 0x12c / 0x80;
    if (v > 0x28) v = 0x28;
    p->health = (i32)v;
    return (i32)(v << 12);
}

static int bank_of(const Player *p, int bank) { return bank + (p->character == 1 ? 0x96 : 0); }

/* FUN_00412ce8: BULL: facing left unless Right is held; the frames count
 * backwards while Left is (a negative speed reads as a fast one) */
static void anim_bull(Player *p) {
    p->facingLeft = !(p->input & IN_RIGHT);
    i32 s = (i32)((u32)p->vx >> 12);
    int x = (int)(u32)(u16)IPART(p->x), f;
    if (s < 2) {
        p->anim.frame = 0;
        p->anim.bank = bank_of(p, 0);
        return;
    }
    f = s < 0x18 ? x >> 3 : x >> 4;
    if (p->input & IN_LEFT) f = -f;
    p->anim.frame = f & 7;
    p->anim.bank = bank_of(p, s < 0x18 ? 1 : 2);
}

/* FUN_00412d6c: frame and bank from the speed and the position */
static void anim_run(Player *p) {
    if (p->level == 0x14) {
        anim_bull(p);
        return;
    }
    p->facingLeft = false;
    i32 s = (i32)((u32)p->vx >> 12);
    int x = (int)(u32)(u16)IPART(p->x);
    if (s < 2) {
        p->anim.frame = 0;
        p->anim.bank = bank_of(p, 0);
    } else if (s < 0x18) {
        p->anim.frame = (x >> 3) & 7;
        p->anim.bank = bank_of(p, 1);
    } else {
        p->anim.frame = (x >> 4) & 7;
        p->anim.bank = bank_of(p, 2);
    }
}

/* FUN_00412dda: running with the javelin */
static void anim_javelin(Player *p) {
    p->facingLeft = false;
    i32 s = (i32)((u32)p->vx >> 12);
    p->anim.frame = s > 2 ? ((int)(u32)(u16)IPART(p->x) >> 4) & 7 : 2;
    p->anim.bank = bank_of(p, 0x1f);
}

static void jump_start(Player *p) {
    p->vy = (i32)0xfffc8000;
    p->state = 4;
    p->anim.frame = 0;
    p->anim.bank = bank_of(p, 5);
    p->anim.delay = 0;
}

static bool past_finish(const Player *p) { return (i16)IPART(p->x) >= 0xa16; }

/* state 2: slowing down after the finish */
static void st_slowdown(Player *p) {
    p->vx -= 0x800;
    if (p->vx < 0) {
        p->vx = 0;
        p->state = 3;
    }
    p->x += p->vx;
    anim_run(p);
}

/* state 4 (state 0 in BULL): in the air over a hurdle */
static void st_hurdle_jump(Olympics *o, Player *p, const Level *lv) {
    p->vx = speed(o, p);
    p->x += p->vx;
    p->vy += 0x2000;
    p->y += p->vy;
    p->anim.bank = bank_of(p, 5);
    p->anim.delay = (p->anim.delay + 1) & 0xf;
    if (p->anim.delay == 0 && (u32)++p->anim.frame > 5) p->anim.frame = 5;
    if (p->vy < 0) return;
    int d = player_ground(p, lv);
    if (d >= 0) return;
    p->y += d << 16;
    p->vy = 0;
    p->state = 1;
    if (!past_finish(p)) return;
    o->result[OLY_PLAYER] = o->clock;
    p->vx = 0;
    p->state = 3;
}

/* state 5: knocked over by a hurdle, then getting up (back to state 0) */
static void st_fallen(Player *p, const Level *lv) {
    p->x += p->vx;
    p->vy += 0x2000;
    p->y += p->vy;
    if (p->anim.bank == 0x25 || p->anim.bank == 0xbb) {
        p->anim.delay = (p->anim.delay + 1) & 7;
        if (p->anim.delay == 0 && (u32)++p->anim.frame > 7) {
            p->anim.bank = bank_of(p, 0x18);
            p->anim.frame = 0;
        }
    } else {
        p->anim.delay = (p->anim.delay + 1) & 7;
        if (p->anim.delay == 0 && (u32)++p->anim.frame > 4) {
            p->anim.frame = 4;
            p->state = 0;
        }
    }
    int d = player_ground(p, lv);
    if (d < 0) {
        p->y += d << 16;
        p->vy = 0;
        p->vx >>= 1;
    }
}

/* JAVELOT state 6: Attack held raises the angle (vy) up to 2.0; on release
 * (or at the top) the javelin flies, its speed from the run-up speed */
static void st_aim(Olympics *o, Player *p, EntitySim *sim, const EntityTables *t) {
    (void)o;
    if (p->input & (p->snes ? IN_JUMP : IN_ATTACK)) {
        p->vy += 0x500;
        if (p->vy < 0x20000) {
            if (sim->draw) draw_add(sim->draw, 0, sim->camX + 128, sim->camY + 48,
                                    15 - (int)((u32)p->vy >> 13), 0x7a);
            return;
        }
    }
    int x = IPART(p->x), y = IPART(p->y);
    Entity *j = entsim_spawn(sim, t, 0x83, x, y - 0x20);
    if (j) {
        j->v4c = y;
        j->right = 0x218;
        j->v58 = (i32)(OLY_RESULT_ADDR + 4 * OLY_PLAYER);
        u32 a = 0xffu - (((u32)p->vy >> 9) & 0xff);
        i32 sn = exe_i32(t, 0x43c374u + a * 4) >> 2, cs = exe_i32(t, 0x43c774u + a * 4) >> 2;
        u32 vx = ((u32)sn * (u32)p->vx) >> 12;
        j->vx = (i32)(vx * 0x37u / 0x32u);
        j->vy = -(i32)(((u32)cs * (u32)p->vx) >> 13);
    }
    p->state = 7;
    p->anim.delay = 5;
    p->anim.bank = bank_of(p, 0x19);
    p->anim.frame = 0;
}

static void bull_air(Player *p) {
    p->vy = 0;
    p->state = 4;
    p->anim.frame = 0;
    p->anim.bank = bank_of(p, 5);
    p->anim.delay = 0;
}

/* BULL (table 0x432a50): 0 coming down (the hurdle jump), 1 running either
 * way, 2 / 3 / 5 as in the events, 4 in the air, 6 tossed by the bull
 * (player_state_12). */
static void bull_tick(Game *g, Player *p, const Level *lv) {
    Olympics *o = &g->oly;
    switch (p->state) {
    case 0: st_hurdle_jump(o, p, lv); break;
    case 1: { /* 0x4128e8 */
        i32 v = speed(o, p);
        p->vx = (p->input & IN_RIGHT) ? v : (p->input & IN_LEFT) ? -v : 0;
        p->x += p->vx;
        if (p->input & IN_JUMP) {
            jump_start(p);
        } else {
            if (past_finish(p)) {
                o->result[OLY_PLAYER] = o->clock;
                p->state = 2;
            }
            player_wall_stop(p, lv);
            anim_bull(p);
            if (p->input & IN_LEFT) p->anim.bank |= 0x40000000;
        }
        if (player_ground(p, lv) > 0) bull_air(p);
        p->prevX = IPART(p->x);
        p->prevY = IPART(p->y);
        break;
    }
    case 2: st_slowdown(p); break;
    case 3: anim_run(p); break;
    case 4: { /* 0x412a90: speed fades, lands by the wall check's ground probe */
        if (p->vx >= 0) p->vx = p->vx - 0x800 < 0 ? 0 : p->vx - 0x800;
        else p->vx = p->vx + 0x800 >= 0 ? 0 : p->vx + 0x800;
        p->x += p->vx;
        p->vy += 0x2000;
        p->y += p->vy;
        p->anim.bank = bank_of(p, 5);
        p->anim.delay = (p->anim.delay + 1) & 0xf;
        if (p->anim.delay == 0 && (u32)++p->anim.frame > 5) p->anim.frame = 5;
        int d = player_ground(p, lv);
        player_wall_stop(p, lv);
        if (p->vy >= 0 && d < 0) {
            p->y += d << 16;
            p->vy = 0;
            p->state = 1;
        }
        p->prevX = IPART(p->x);
        p->prevY = IPART(p->y);
        break;
    }
    case 5: st_fallen(p, lv); break;
    case 6: /* player_state_12: up and away; off the top of the screen it costs a life */
        if (p->stateFrames <= 1) {
            p->hurtTimer = 0x10000;
            p->camOff = true;
            anim_set(&p->anim, 0x2b);
        }
        p->vy = (i32)0xfff80000;
        if ((i32)IPART(p->y) >= 0x20) {
            p->y += p->vy;
            p->vy += 0x1000;
            break;
        }
        if (p->outOfPlay == 2) break;
        if (--p->lives < 0) p->absent = true;
        p->outOfPlay = 2;
        g->endKind = p->absent ? 9 : 2;
        if (p->absent) g->gameOver = true;
        g->endCountdown = 1;
        p->outOfPlay = 3;
        break;
    default: break;
    }
}

void oly_player_tick(Game *g, Player *p, const Level *lv, EntitySim *sim, const EntityTables *t) {
    Olympics *o = &g->oly;
    if (p->level == 0x14) {
        bull_tick(g, p, lv);
        return;
    }
    int ev = p->level - 0x19;
    bool javelin = ev == 2;
    switch (p->state) {
    case 0: /* waiting for the start */
        if (o->started) p->state = 1;
        memset(o->hammer, 0, sizeof o->hammer);
        if (javelin) anim_javelin(p);
        else anim_run(p);
        break;
    case 1:
        if (javelin) { /* the run-up: Attack (or the line, a foul: +0xa8) starts the aiming */
            p->skidCounter = 0;
            p->vx = speed(o, p);
            p->x += p->vx;
            if ((i16)IPART(p->x) >= 0x218) p->skidCounter = 0xffffffffu;
            if (p->skidCounter != 0 || (p->input & (p->snes ? IN_JUMP : IN_ATTACK))) {
                p->vy = 0;
                p->state = 6;
            } else {
                anim_javelin(p);
            }
            break;
        }
        p->vx = speed(o, p);
        p->x += p->vx;
        if (p->input & IN_JUMP) {
            jump_start(p);
            break;
        }
        if (past_finish(p)) {
            o->result[OLY_PLAYER] = o->clock;
            p->state = 2;
        }
        anim_run(p);
        break;
    case 2: st_slowdown(p); break;
    case 3: anim_run(p); break;
    case 4: st_hurdle_jump(o, p, lv); break;
    case 5: st_fallen(p, lv); break;
    case 6:
        if (javelin) st_aim(o, p, sim, t);
        break;
    case 7:
        if (!javelin) break;
        p->anim.bank = bank_of(p, 0x19);
        if (--p->anim.delay == 0) {
            p->anim.delay = 5;
            if (++p->anim.frame > 7) p->anim.frame = 7;
        }
        break;
    default: break;
    }
}

/* FUN_00411246: swap on equality too. The order of ties matters on the
 * podium and when awarding the third attempt's points. */
void oly_rank(const i32 values[3], bool byMax, int order[3]) {
    int a = 0, b = 1, c = 2;
    if (values[a] <= values[b]) { int tmp = a; a = b; b = tmp; }
    if (values[b] <= values[c]) { int tmp = b; b = c; c = tmp; }
    if (values[a] <= values[b]) { int tmp = a; a = b; b = tmp; }
    order[0] = byMax ? a : c;
    order[1] = b;
    order[2] = byMax ? c : a;
}

/* FUN_0041152a: the second alphabet of GAMEFONT, in world coordinates.
 * Leading spaces pad the string without contributing to its centred width. */
static void inscription(DrawLists *draw, int x, int y, const char *str) {
    if (!x) {
        while (*str == ' ') str++;
        x = 0xa2 - 4 * (int)strlen(str);
    }
    for (; *str; str++, x += 8)
        draw_add(draw, 0, x, y, (u8)*str - 0x20 + 0x53, 0x2d);
}

static const char *caption(const EntityTables *t, u32 addr) {
    u32 va = (u32)exe_i32(t, addr);
    u32 off = va - t->exeDataVA;
    if (!t->exeData || off >= t->exeDataSize) return "";
    const char *str = (const char *)t->exeData + off;
    return memchr(str, 0, t->exeDataSize - off) ? str : "";
}

/* FUN_00411449: times are divided by 70, even on the faster DOS timer.
 * Javelin tenths use the low nibble of the remainder, clamped to 9. */
static void result_text(DrawLists *d, int y, i32 value, bool distance) {
    u32 v = (u32)value;
    u32 whole = distance ? (v * 10) >> 8 : v / 70;
    u32 tenth = distance ? (v % 25) & 15 : (v % 70) / 7;
    char text[16];
    snprintf(text, sizeof text, "%u.%u%c", whole > 99 ? 99 : whole, tenth > 9 ? 9 : tenth, distance ? '"' : '#');
    inscription(d, 0xaa, y, text);
}

/* FUN_004105f7, 410c66, 41105a, 4112a3. The slate and podium are parts
 * of the GAMES map. Moving the camera reveals one or the other. */
void oly_stadium_draw(const Game *g, int stage, const EntityTables *t, DrawLists *d) {
    const Olympics *o = &g->oly;
    static const u32 names[3] = {0x432634, 0x43261c, 0x43264c};
    u32 lang = (u32)g->language * 4;
    u32 tab = (u32)exe_i32(t, 0x4326f4 + lang);
    if (stage < 0 || stage > 11) return;
    if (stage < 9 && stage % 3 == 0) {
        char heading[24];
        snprintf(heading,sizeof heading,"STADIUM   %d OF 3",1 + stage/3);
        inscription(d,0,0x65,heading);
        inscription(d, 0, 0x80, caption(t, tab + (u32)(stage / 3) * 4));
        inscription(d,0,0xa0,"PRESS JUMP TO START");
        return;
    }
    bool final = stage >= 9, attempt = !final && stage % 3 == 1;
    const i32 *values = final ? o->points : attempt ? o->result : o->best;
    int order[3];
    oly_rank(values, stage >= 7, order);
    if (stage >= 10) {
        static const int frames[3] = {4, 6, 0}; /* 410cc0 exchanges Greek and Roman */
        static const int x[3] = {0x260, 0x240, 0x280};
        for (int i = 0; i < 3; i++) {
            bool ast = order[i] == OLY_PLAYER && g->character == 1;
            draw_add(d, 0, x[i] + (ast ? 4 : 0), i ? 0xc0 : 0xb0,
                     frames[order[i]] + (i != 0) + (ast ? 2 : 0), 0x7d);
        }
        return;
    }
    inscription(d, 0, 0x5c, caption(t, tab + (u32)(stage / 3) * 4));
    if (attempt) {
        char label[80];
        int n = o->attempts > 0 && o->attempts <= 3 ? o->attempts - 1 : 0;
        snprintf(label, sizeof label, "%s%s", caption(t, tab + 0x10 + (u32)n * 4), caption(t, tab + 0x24));
        inscription(d, 0, 0x6b, label);
    } else inscription(d, 0, 0x6b, caption(t, tab + 0x20));
    for (int row = 0; row < 3; row++) {
        int team = order[row], y = 0x7f + 15 * row;
        draw_add(d, 0, 0x52, y, 0x57 + row, 0x2d);
        inscription(d, 0x68, y, caption(t, names[team] + lang));
        if (!final) result_text(d, y, values[team], stage >= 7);
        if (!attempt) {
            draw_add(d, 0, 0xde, y, 0x63 + (final ? values[team] : 3 - row), 0x2d);
            draw_add(d, 0, 0xed, y, !final && row == 2 ? 0x73 : 0x72, 0x2d);
        }
    }
}

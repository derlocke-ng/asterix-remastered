#include "player.h"

#define FX(v) ((i32)(v))
#include "player_int.h"

/* ── Collision map (raw COL bytes, FUN_0040c5d0) ────────────────────────── */

static int g_probeClass; /* 0x434054: class of the last probed tile */
static int g_probeShape; /* 0x434058: shape (low 5 bits) of the last probed tile */

static int col_at(const Level *lv, int x, int y) {
    if (x < 0 || y < 0) return 0;
    return level_col(lv, x >> 4, y >> 4);
}

/* FUN_00415997: refine `delta` for a tile value. Returns false when the tile
 * class makes it passable (delta = 100). */
static void tile_shape(int v, int px, int *delta) {
    int cls = (v >> 5) & 7;
    g_probeClass = cls;
    if (cls == 1) {
        *delta = 100;
        return;
    }
    g_probeShape = v & 0x1f;
    int f = px & 15;
    switch (v & 0x1f) {
    case 6: *delta += 0x10 - f; break;
    case 8: *delta += 0x10 - (f >> 1); break;
    case 9: *delta += 8 - (f >> 1); break;
    case 0xc: *delta += f >> 1; break;
    case 0xd: *delta += (f >> 1) + 8; break;
    case 0xe: *delta += f; break;
    case 0x12: *delta -= (f >> 2) - 0x10; break;
    case 0x13: *delta -= (f >> 2) - 0xc; break;
    case 0x14: *delta -= (f >> 2) - 8; break;
    case 0x15: *delta -= (f >> 2) - 4; break;
    case 0x16: *delta += f >> 2; break;
    case 0x17: *delta += (f >> 2) + 4; break;
    case 0x18: *delta += (f >> 2) + 8; break;
    case 0x19: *delta += (f >> 2) + 0xc; break;
    default: break; /* flat at the tile top */
    }
}

/* FUN_0041582d */
int ground_delta(const Level *lv, int x, int y) {
    g_probeClass = 0; /* NOTE: the EXE does not reset 0x434054 here, only 0x434058 */
    g_probeShape = 0;
    int below = 100;
    int d = -(y & 15);
    int v = col_at(lv, x, y);
    if (v == 0) {
        int v2 = col_at(lv, x, y + 16);
        d += 0x10;
        if (v2 != 0) {
            tile_shape(v2, x, &d);
            below = d;
        }
    } else {
        tile_shape(v, x, &d);
        below = d;
    }

    d = -(y & 15);
    v = col_at(lv, x, y);
    if (v == 0) {
        int v2 = col_at(lv, x, y - 16);
        d -= 0x10;
        if (v2 == 0) {
            d = 100;
            goto pick;
        }
        tile_shape(v2, x, &d);
    } else {
        tile_shape(v, x, &d);
    }
    if (d > -0xc) return d;
pick:
    /* `cmp eax,ebx; ja` in the EXE: the second comparison is unsigned, so a
     * missing surface above (d = 100 -> -d = 0xFFFFFF9C) always lets the
     * surface below win. Found with a real-game trace on GARDEN's slopes. */
    if (below <= 0x10 && (u32)below <= (u32)-d) d = below;
    return d;
}

int ground_delta_class(const Level *lv, int x, int y, int *cls) {
    int d = ground_delta(lv, x, y);
    if (cls) *cls = g_probeClass;
    return d;
}

/* FUN_00415690 wall part: raw value 2 in any of three tiles up from y-8,
 * at x -/+ width/2, probed at the player's position + (dx, dy). */
static void walls(const Level *lv, const Player *p, int dx, int dy, bool *left, bool *right) {
    int x = (i16)(IPART(p->x) + dx), y = (i16)(IPART(p->y) + dy) - 8;
    if (y < 0) y = 0;
    int lx = x - (p->width >> 1), rx = x + (p->width >> 1);
    if (lx < 0) lx = 0;
    *left = *right = false;
    for (int k = 0; k < 3; k++) {
        if (col_at(lv, lx, y - k * 16) == 2) *left = true;
        if (col_at(lv, rx, y - k * 16) == 2) *right = true;
    }
}

/* ── Animation ──────────────────────────────────────────────────────────── */

static const u16 *anim_entry(const AnimPlayer *a) { return a->scripts[a->anim] + a->index * 3; }

void anim_set(AnimPlayer *a, int id) {
    if (!a->scripts || id < 0 || id >= a->numScripts || !a->scripts[id]) return;
    a->anim = id;
    a->index = 0;
    a->ctl = 0;
    const u16 *e = anim_entry(a);
    a->frame = e[0];
    a->bank = e[1];
    a->delay = e[2];
}

void anim_tick(AnimPlayer *a) {
    a->ctl = 0;
    if (!a->scripts || !a->scripts[a->anim]) return;
    if (--a->delay > 0) {
        /* FUN_004155cd re-reads the current entry every tick (the climbing
         * state sets the index directly) */
        const u16 *e = anim_entry(a);
        if (!(e[0] & 0x8000)) {
            a->frame = e[0];
            a->bank = e[1];
            return;
        }
        if (e[0] != 0xffff && e[0] != 0xfffe && e[0] != 0xfffd) return;
    } else {
        a->index++;
    }
    for (int guard = 0; guard < 16; guard++) {
        const u16 *e = anim_entry(a);
        /* Verified against a real-game trace: a restart shows entry 0 for its
         * full delay (the decompiled code hides the delay reload). */
        if (e[0] == 0xffff) { /* restart */
            a->index = 0;
            a->ctl = -1;
            continue;
        }
        if (e[0] == 0xfffe) { /* hold: back to the last entry, shown for its delay again (0x41562a) */
            a->index--;
            a->ctl = -2;
            e = anim_entry(a);
            a->frame = e[0];
            a->bank = e[1];
            a->delay = e[2];
            return;
        }
        if (e[0] == 0xfffd) { /* switch animation */
            int id = e[1];
            if (id < 0 || id >= a->numScripts || !a->scripts[id]) return;
            a->anim = id;
            a->index = 0;
            a->ctl = -3;
            continue;
        }
        a->frame = e[0];
        a->bank = e[1];
        a->delay = e[2];
        return;
    }
}

/* ── Helpers (names follow the EXE functions) ───────────────────────────── */

static void set_state(Player *p, int s) {
    if(s!=PS_FALL || p->state!=PS_JUMP) p->palJump=false;
    p->state = s;
    p->stateFrames = 0;
}

/* FUN_00413bc2: friction 0x1000. Returns the carry flag the EXE returns:
 * set when the subtraction crossed zero. Note the asymmetry (trace-verified):
 * vx = +0x1000 lands exactly on 0 *without* the flag, vx = -0x1000 with it. */
static bool friction(Player *p) {
    i32 v = p->vx;
    if (v < 0) {
        v += 0x1000;
        if (v >= 0) { p->vx = 0; return true; }
    } else {
        v -= 0x1000;
        if (v < 0) { p->vx = 0; return true; }
    }
    p->vx = v;
    return false;
}

/* PAL motion, measured at 50.007 frames/s and sampled on the PC clock.
 * Speeds are 1.5 / 2.5 px per PAL frame on foot and 2 / 2.5 in the air.
 * Keep platform, slope and scripted impulses on their own state paths. */
enum { PAL_FRAME=10000, PAL_TICK=5532, PAL_WALK=54382, PAL_RUN=90637, PAL_AIR=72510 };

static void pal_move(Player *p,bool airborne) {
    int max=(p->input&IN_RUN)?PAL_RUN:airborne?PAL_AIR:PAL_WALK;
    int direction=p->input&IN_LEFT?-1:p->input&IN_RIGHT?1:0;
    if(direction) {
        p->facingLeft=direction<0;
        p->vx+=direction*2508;
        if(p->vx>max) p->vx=max;
        if(p->vx<-max) p->vx=-max;
    } else {
        const int drag=1280;
        if(p->vx>drag) p->vx-=drag;
        else if(p->vx<-drag) p->vx+=drag;
        else p->vx=0;
        if(!airborne && p->vx<18127 && p->vx>-18127) {
            p->vx=0;
            set_state(p,PS_STAND);
        }
    }
}

/* WRAM Y for both characters: a press drives two to eight 5-pixel
 * steps, then the same coast and descent, irrespective of button state.
 * Interpolate displacement to avoid accumulating rounded velocities. */
static int pal_height(int frame,int boost) {
    static const int tail[]={0,3,5,7,9,11,12,13,13,13,13,13,12,11,9,7,5,2,-1,-4,-8,-12,-16,-21,-26,-32,-38,-44};
    if(frame<=boost) return 5*frame;
    int i=frame-boost;
    return boost*5+(i<28?tail[i]:-44-6*(i-27));
}

static i32 pal_y(int age,int boost) {
    int t=age*PAL_TICK, i=t/PAL_FRAME, fraction=t%PAL_FRAME;
    int a=pal_height(i,boost), b=pal_height(i+1,boost);
    return -(a*65536 + (i32)((int64_t)(b-a)*65536*fraction/PAL_FRAME));
}

static void pal_flight(Player *p) {
    int age=p->palAge;
    if(!(p->input&IN_JUMP) && !p->palReleased) {
        p->palReleased=true;
        int held=((age+1)*PAL_TICK+PAL_FRAME/2)/PAL_FRAME;
        p->palBoost=held<1?2:held>7?8:held+1;
    }
    p->vy=pal_y(age+1,p->palBoost)-pal_y(age,p->palBoost);
    p->palAge++;
    if(p->palAge>=64) p->palJump=false;
}

/* FUN_00413a9d: ground acceleration */
static void ground_accel(Player *p) {
    if(p->snes) { pal_move(p,false); return; }
    i32 max = (p->input & IN_RUN) ? 0x28000 : 0x18000;
    if (p->input & IN_LEFT) {
        p->facingLeft = true;
        p->vx -= 0x2000;
        if (p->vx < -max) p->vx = -max;
    } else if (p->input & IN_RIGHT) {
        p->facingLeft = false;
        p->vx += 0x2000;
        if (p->vx > max) p->vx = max;
    } else if (friction(p)) {
        set_state(p, PS_STAND);
    }
}

/* FUN_00413b0b: air control */
static void air_accel(Player *p) {
    if(p->palJump) { pal_move(p,true); return; }
    i32 v = p->vx;
    if (v > 0x28000 || v < -0x28000) {
        if (!(p->input & IN_LEFT)) v += 0x700;
        if (!(p->input & IN_RIGHT)) v -= 0x700;
        p->vx = v;
        return;
    }
    i32 max = (p->input & IN_RUN) ? 0x17c00 : 0x11800;
    if (p->input & IN_LEFT) {
        p->facingLeft = true;
        v = p->vx - 0x1000;
        if (v < -max) v = p->vx + 0x800;
        p->vx = v;
    } else if (p->input & IN_RIGHT) {
        p->facingLeft = false;
        v = p->vx + 0x1000;
        if (v > max) v = p->vx - 0x800;
        p->vx = v;
    } else if (v < 0) {
        v += 0x800;
        p->vx = v >= 0 ? 0 : v;
    } else {
        v -= 0x800;
        p->vx = v < 0 ? 0 : v;
    }
}

/* FUN_00413be7: players cannot leave the screen */
static void screen_clamp(Player *p, int camX, int screenW) {
    int x = IPART(p->x);
    if (x <= camX || x >= camX + screenW) {
        p->x = (p->prevX << 16) | (p->x & 0xffff);
        p->vx >>= 1;
    }
}

void player_set_state(Player *p, int state) { set_state(p, state); }
void pi_set_state(Player *p, int s) { set_state(p, s); }
bool pi_friction(Player *p) { return friction(p); }
void pi_air_accel(Player *p) { air_accel(p); }
void pi_screen_clamp(Player *p, int camX, int screenW) { screen_clamp(p, camX, screenW); }
void player_screen_clamp(Player *p, int camX, int screenW) { screen_clamp(p, camX, screenW); }

/* FUN_0041320c: on the ground */
static void wall_stop(Player *p, const Level *lv) {
    bool l, r;
    walls(lv, p, 0, 0, &l, &r);
    if (p->vx == 0) return;
    if ((p->vx < 0 && l) || (p->vx > 0 && r)) {
        p->x = (p->prevX << 16) | (p->x & 0xffff);
        p->vx = 0;
    }
}

void player_wall_stop(Player *p, const Level *lv) { wall_stop(p, lv); }
void pi_wall_stop(Player *p, const Level *lv) { wall_stop(p, lv); }

/* FUN_0041324e: in the air (states 5, 6, 8, 18) the probe is 12 px lower.
 * Launched by a catapult (0x432dd8), a wall 16 px ahead already stops the
 * player, 12 px further on. */
static void wall_stop_air(Player *p, const Level *lv) {
    bool l, r;
    walls(lv, p, 0, 0xc, &l, &r);
    if (p->vx == 0) return;
    bool hit = p->vx < 0 ? l : r;
    if (!hit) {
        if (!p->launched) return;
        int step = p->vx < 0 ? -0x10 : 0x10;
        walls(lv, p, step, 0xc, &l, &r);
        if (!(p->vx < 0 ? l : r)) return;
        p->prevX += p->vx < 0 ? -0xc : 0xc;
    }
    p->x = (i32)((u32)p->prevX << 16 | ((u32)p->x & 0xffff));
    p->vx = 0;
}

/* FUN_004134a2: jump on the jump button -> state 5, or 18 when jumping off
 * a ladder (flag 0x4329e8). TOWER only allows it for 0x54 <= x < 0x1ac. */
static void check_jump(Player *p) {
    if (!(p->input & IN_JUMP)) return;
    if (p->level == 0x17 && (IPART(p->x) < 0x54 || IPART(p->x) >= 0x1ac)) return;
    p->sounds |= SOUND(p->character ? FX_JUMP_A : FX_JUMP_O);
    int s = p->ladderJump ? PS_JUMP_SPECIAL : PS_JUMP;
    p->ladderJump = false;
    set_state(p, s);
    if(p->snes && s==PS_JUMP && p->level!=4) {
        p->palJump=true;
        p->palAge=0;
        p->palReleased=false;
        p->palBoost=8;
    }
}

void pi_check_jump(Player *p) { check_jump(p); }

/* ── Ladders ── */
static int g_ladFeet, g_ladUp2, g_ladUp3; /* 0x434118, 0x434114, 0x434110 */

static int col_class(const Level *lv, int x, int y) {
    if (x < 0 || y < 0) return 0;
    return (level_col(lv, x >> 4, y >> 4) >> 5) & 7;
}

/* FUN_00415b24: tile classes at the feet, two and three tiles up */
static void ladder_probe(const Player *p, const Level *lv) {
    int x = IPART(p->x), y = IPART(p->y);
    g_ladFeet = col_class(lv, x, y);
    g_ladUp2 = col_class(lv, x, y - 32);
    g_ladUp3 = col_class(lv, x, y - 48);
}

/* FUN_004132e5: Up on a ladder (class 1 three tiles up or at the feet) or
 * Down above one (class 1/2 at the feet) -> climbing. CROSSING and LAKE
 * grab ladders without input. */
static void climb_check(Player *p, const Level *lv) {
    ladder_probe(p, lv);
    bool up;
    if (p->level == 1 || p->level == 6) up = true;
    else if (!(p->input & (IN_UP | IN_DOWN))) return;
    else up = !(p->input & IN_DOWN);
    if (up ? (g_ladUp3 == 1 || g_ladFeet == 1) : (g_ladFeet == 1 || g_ladFeet == 2)) set_state(p, PS_CLIMB);
}

/* FUN_00413c0a: vertical screen limits; falling far below -> lost */
static void vclamp(Player *p, int camY) {
    int y = IPART(p->y);
    if (y <= camY) {
        p->y = (p->prevY << 16) | (p->y & 0xffff);
        p->vy = 0;
        return;
    }
    if (y < camY + 200) return;
    if (p->state != PS_FALL) {
        p->y = (p->prevY << 16) | (p->y & 0xffff);
        p->vy = 0;
        return;
    }
    if (y >= camY + 0xe8) p->outOfPlay = 3;
}

/* FUN_00413c50: fell out of the bottom of the screen -> lost */
static void fall_out(Player *p, int camY) {
    if ((i16)IPART(p->y) >= camY + 0x118) {
        if (!p->outOfPlay) p->sounds |= SOUND(FX_FALL);
        p->outOfPlay = 3;
    }
}

int player_ground(const Player *p, const Level *lv) {
    int d = ground_delta(lv, IPART(p->x), IPART(p->y));
    int f = p->platDelta;
    if (f == 100 || (-8 < d && d < f)) {
        /* FUN_00415c80: open water in CROSSING and LAKE (x/8 ranges) */
        int u = (int)((u32)IPART(p->x) >> 3);
        if (p->level == 1 && u >= 0xe && (u < 0x1b4 || (u >= 0x23a && u < 0x314) || (u >= 0x3da && u < 0x4f2)))
            return 100;
        if (p->level == 6 && u >= 0x2d6 && (u < 0x3d6 || (u >= 0x460 && u < 0x4ec))) return 100;
        return d;
    }
    g_probeClass = 7;
    return f;
}

/* FUN_00413584: stick to the ground, or start falling */
static void ground_follow(Player *p, const Level *lv) {
    int d = player_ground(p, lv);
    if (d < 9 && d > -9) {
        p->y += d << 16;
        p->vy = 0;
    } else {
        p->lastDelta = d;
        set_state(p, PS_FALL);
    }
}

/* ── States (call order follows the EXE handlers exactly) ───────────────── */

/* Animation ids per state (from the FUN_00415590 call sites). */
enum { ANIM_STAND = 0, ANIM_CROUCH = 6, ANIM_STANDUP = 7, ANIM_CLIMB = 24, ANIM_WALK = 3, ANIM_RUN = 4, ANIM_JUMP = 8, ANIM_RUN_SLOW = 9, ANIM_SKID = 13,
       ANIM_FALL = 42, ANIM_LAND = 51 };

static void enter_anim(Player *p, int id) {
    if (p->stateFrames < 2 && p->animLock == 0) anim_set(&p->anim, id);
}

/* FUN_0041351a (ground) / FUN_0041354f (air): start the quick attack */
static void attack_start(Player *p, int anim) {
    if (p->animLock == 0 && (p->input & IN_ATTACK)) {
        p->sounds |= SOUND(FX_SWING);
        p->animLock = 1;
        anim_set(&p->anim, anim);
    }
}
#define ANIM_QUICK_PUNCH 12
#define ANIM_AIR_PUNCH 19

/* player_state_00 */
static void slide_check_ground(Player *p, const Level *lv);

static void st_stand(Player *p, const Level *lv) {
    slide_check_ground(p, lv);
    enter_anim(p, ANIM_STAND);
    p->vx = 0;
    p->vy = 0;
    p->lastDelta = 0;
    if (p->input & (IN_LEFT | IN_RIGHT)) set_state(p, (p->input & IN_RUN) ? PS_RUN : PS_WALK);
    if (p->input & IN_DOWN) set_state(p, PS_CROUCH);
    check_jump(p);
    attack_start(p, ANIM_QUICK_PUNCH);
    climb_check(p, lv);
    ground_follow(p, lv);
}

/* player_state_03: crouch. Held for more than 30 ticks, Jump drops through
 * the floor when it is class 0 and not shape 2 (not in level 1). */
static void st_crouch(Player *p, const Level *lv) {
    if (p->stateFrames <= 1 && p->animLock == 0) anim_set(&p->anim, ANIM_CROUCH);
    if (p->stateFrames > 0x1e && lv->exeIndex != 1 && (p->input & IN_JUMP)) {
        player_ground(p, lv);
        if (g_probeClass == 0 && g_probeShape != 2) {
            p->y += 1 << 16;
            p->lastDelta = -1;
            set_state(p, PS_FALL);
            return;
        }
    }
    if (!(p->input & IN_DOWN)) set_state(p, PS_STANDUP);
    attack_start(p, ANIM_QUICK_PUNCH);
    ground_follow(p, lv);
}

/* player_state_04: stand up (one tick; the frame counter is not reset) */
static void st_standup(Player *p) {
    if (p->stateFrames <= 1 && p->animLock == 0) anim_set(&p->anim, ANIM_STANDUP);
    p->state = PS_STAND;
    attack_start(p, ANIM_QUICK_PUNCH);
}

/* player_state_01 */
/* FUN_00415402 (MOUNTAIN only): standing or walking on snow (a class-3 tile)
 * starts the slide. It is called first thing in the stand, walk and run
 * states (and by a grounded punch), which then carry on for this tick. */
static void slide_check_ground(Player *p, const Level *lv) {
    if (p->level != 7) return;
    int x = IPART(p->x), y = IPART(p->y), cls;
    if (x < 0) x = 0;
    if (x > lv->widthPx - 1) x = lv->widthPx - 1;
    if (y < 0) y = 0;
    ground_delta_class(lv, x, y, &cls);
    if (cls != 3) return;
    p->animLock = 0;
    set_state(p, PS_SLIDE);
    if (p->vx < 0) p->vx = 0;
}

static void st_walk(Player *p, const Level *lv, int camX, int screenW) {
    slide_check_ground(p, lv);
    enter_anim(p, ANIM_WALK);
    ground_accel(p);
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop(p, lv);
    if (p->input & IN_RUN) set_state(p, PS_RUN);
    check_jump(p);
    ground_follow(p, lv);
    attack_start(p, ANIM_QUICK_PUNCH);
    climb_check(p, lv);
}

/* player_state_02 */
static void st_run(Player *p, const Level *lv, int camX, int screenW) {
    slide_check_ground(p, lv);
    if (p->stateFrames < 2 && p->animLock == 0) {
        i32 a = p->vx < 0 ? -p->vx : p->vx;
        anim_set(&p->anim, a > 0x4000 ? ANIM_RUN : ANIM_RUN_SLOW);
    }
    ground_accel(p);
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop(p, lv);
    bool skid=p->snes ? !(p->input & (IN_LEFT | IN_RIGHT)) && p->vx!=0 :
        (p->input & 0x13) != (p->prevInput & 0x13);
    if(p->snes && !skid && !(p->input&IN_RUN) && p->vx) set_state(p,PS_WALK);
    if (skid) {
        p->palSkid=p->snes;
        p->sounds |= SOUND(FX_SKID);
        set_state(p, PS_SKID);
        anim_set(&p->anim, ANIM_SKID);
    }
    check_jump(p);
    ground_follow(p, lv);
    attack_start(p, ANIM_QUICK_PUNCH);
    climb_check(p, lv);
}

/* player_state_14 */
static void st_skid(Player *p, const Level *lv, int camX, int screenW) {
    if(p->palSkid) {
        if(p->input&(IN_LEFT|IN_RIGHT)) set_state(p,p->input&IN_RUN?PS_RUN:PS_WALK);
        pal_move(p,false);
        p->x+=p->vx;
        screen_clamp(p,camX,screenW);
        wall_stop(p,lv);
        check_jump(p);
        ground_follow(p,lv);
        attack_start(p,ANIM_QUICK_PUNCH);
        return;
    }
    i32 a = p->vx < 0 ? -p->vx : p->vx;
    if (a < 0x2001) {
        set_state(p, PS_STAND);
        return;
    }
    p->skidCounter++;
    if ((p->skidCounter & 15) == 0) {
        p->vx >>= 2;
        if (p->character != 0) p->vx >>= 2;
    }
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop(p, lv);
    ground_follow(p, lv);
}

/* player_state_05 / player_state_18 */
/* player_state_13: sliding on snow. Always to the right, 2 px per tick,
 * following the ground; no walking, only Jump. Off the snow the player goes
 * on as a fall (2 px/tick) or, with Jump held, a jump (3 px/tick, -4 up). */
static void st_slide(Player *p, const Level *lv) {
    p->facingLeft = false;
    int tx = (int)((u32)IPART(p->x) >> 4), ty = (int)((u32)IPART(p->y) >> 4);
    if ((level_col(lv, tx, ty) | level_col(lv, tx, ty + 1) | level_col(lv, tx, ty - 1)) >> 5 != 3) {
        if (p->input & IN_JUMP) {
            set_state(p, PS_JUMP);
            p->vy = -0x40000;
            p->vx = 0x30000;
        } else {
            set_state(p, PS_FALL);
            p->vy = 0;
            p->vx = 0x20000;
        }
        p->stateFrames = 2;
        return;
    }
    p->anim.anim = 0x22; /* OSNOW, four frames picked by the frame counter */
    p->anim.index = (int)((p->frameCounter >> 1) & 3);
    int d = player_ground(p, lv);
    if (d == 100) d = 2;
    p->y += d * 0x10000;
    p->x += 2 * 0x10000;
    p->platDelta = 0;
    if (!(p->input & IN_JUMP)) return;
    /* FUN_00413fbb: jump off the slide; two tile shapes give a low hop instead */
    p->sounds |= SOUND(p->character ? FX_JUMP_A : FX_JUMP_O);
    set_state(p, PS_SLIDE_JUMP);
    p->stateFrames = 2;
    tx = (int)((u32)IPART(p->x) >> 4);
    ty = (int)((u32)IPART(p->y) >> 4);
    int shape = (level_col(lv, tx, ty) | level_col(lv, tx, ty + 1)) & 0x1f;
    if (shape == 6) {
        p->vy = -0x20000;
        p->vx = -0x20000;
    } else if (shape == 0xe) {
        p->vy = -0x20000;
        p->vx = 0x20000;
    } else {
        p->vy = -0x40000;
        p->vx = p->facingLeft ? -0x30000 : 0x30000;
    }
    p->anim.anim = 5;
    p->anim.index = 0;
}

/* FUN_00413e72, at the end of the fall states (not in LAKE): landing on snow */
static void slide_check_fall(Player *p, const Level *lv) {
    if (p->level == 6) return;
    if (player_ground(p, lv) > 0) return;
    int tile = level_col(lv, (int)((u32)IPART(p->x) >> 4), (int)((u32)IPART(p->y) >> 4));
    if (tile >> 5 != 3) return;
    set_state(p, PS_SLIDE);
    st_slide(p, lv);
}

/* FUN_00415385: steering in the air after a slide jump: only to the right */
static void slide_air(Player *p) {
    i32 max = (p->input & IN_RUN) ? 0x17c00 : 0x11800;
    if (p->input & IN_RIGHT) {
        p->facingLeft = false;
        i32 v = p->vx + 0x1000;
        if (!p->launched && v > max) v -= 0x1800;
        p->vx = v;
    } else if (p->vx >= 0) {
        p->vx = p->vx - 0x800 < 0 ? 0 : p->vx - 0x800;
    } else {
        p->vx = p->vx + 0x800 >= 0 ? 0 : p->vx + 0x800;
    }
}

/* player_state_15: the jump off a slide */
static void st_slide_jump(Player *p, const Level *lv, int camX, int screenW) {
    if (p->stateFrames < 2) {
        p->vy = (i32)0xfffd4000;
        if (p->animLock == 0) anim_set(&p->anim, ANIM_JUMP);
    }
    p->vy += 0x1000;
    p->y += p->vy;
    slide_air(p);
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop(p, lv);
    if (p->vy >= 0) set_state(p, PS_SLIDE_FALL);
    attack_start(p, ANIM_AIR_PUNCH);
    climb_check(p, lv);
}

static void st_jump(Player *p, const Level *lv, int camX, int screenW, bool special) {
    if (p->stateFrames < 2) {
        p->y &= (i32)0xffff0000;
        p->vy = (i32)0xfffd4000; /* -2.75 px/tick */
        if (p->animLock == 0) anim_set(&p->anim, ANIM_JUMP);
    }
    if(p->palJump) pal_flight(p);
    else p->vy += 0x1000;
    p->y += p->vy;
    air_accel(p);
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop_air(p, lv);
    if (p->vy >= 0) set_state(p, PS_FALL);
    attack_start(p, ANIM_AIR_PUNCH);
    if (!special) climb_check(p, lv); /* state 18 (off a ladder) does not grab */
}

/* player_state_06, and player_state_16 (`slide`: coming down from a slide
 * jump, with that jump's steering and the ground wall check) */
static void st_fall(Player *p, const Level *lv, int camX, int camY, int screenW, bool slide) {
    if (p->stateFrames < 2) {
        p->lastDelta = -1;
        if (p->animLock == 0) anim_set(&p->anim, ANIM_FALL);
    }
    if(p->palJump) pal_flight(p);
    else p->vy += 0x1000;
    if (p->vy > 0x60000) p->vy = 0x60000;
    p->y += p->vy;
    if (slide) slide_air(p);
    else air_accel(p);
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    if (slide) wall_stop(p, lv);
    else wall_stop_air(p, lv);
    int d;
    bool land;
    if (!slide && (p->level == 0xb || p->level == 0x28) && (i16)IPART(p->y) >= 0xf0) {
        p->y = (0xf0 << 16) | (p->y & 0xffff); /* OLYMPIA: flat floor at 240 */
        d = 0;
        land = true;
    } else {
        d = player_ground(p, lv);
        land = !(d >= 0 || p->lastDelta < 0 || d < -0xb);
    }
    if (land) {
        p->sounds |= SOUND(FX_LAND);
        p->launched = false;
        p->y += d << 16;
        p->vy = 0;
        if (!(p->input & (IN_LEFT | IN_RIGHT))) {
            set_state(p, PS_STAND);
            p->stateFrames = 2; /* skips the stand state's animation reset */
            if (p->animLock == 0) anim_set(&p->anim, ANIM_LAND);
            return;
        }
        i32 a = p->vx < 0 ? -p->vx : p->vx;
        bool running=p->palJump ? (p->input&IN_RUN)!=0 : a>0x18000;
        set_state(p, a <= 0x100 ? PS_STAND : running ? PS_RUN : PS_WALK);
    }
    p->lastDelta = d;
    attack_start(p, ANIM_AIR_PUNCH);
    climb_check(p, lv);
    fall_out(p, camY);
    slide_check_fall(p, lv);
}

/* player_state_07: climbing. Snapped to the tile centre; Up/Down count vy
 * by 1 (2 with Run) and every 8 counts move 4 px; the frame follows y. */
static void st_climb(Player *p, const Level *lv, int camY) {
    if (p->stateFrames <= 1) {
        p->vy = 0;
        p->y &= ~(3 << 16);
        p->animLock = 0;
        anim_set(&p->anim, ANIM_CLIMB);
    }
    p->x = ((((IPART(p->x)) & ~15) + 8) << 16) | (p->x & 0xffff);
    p->vx = 0;
    wall_stop(p, lv);
    if (p->input & IN_UP) {
        p->vy--;
        if (p->input & IN_RUN) p->vy = (p->vy - 1) & ~1;
    }
    if (p->input & IN_DOWN) {
        p->vy++;
        if (p->input & IN_RUN) p->vy = (p->vy + 1) & ~1;
    }
    if ((p->vy & 7) == 0) {
        p->y += (p->vy >> 1) << 16;
        p->vy = 0;
    }
    vclamp(p, camY);
    p->anim.index = (1 - ((u32)IPART(p->y) >> 2)) & 7;
    p->anim.delay = 10;
    /* FUN_004152bc: off the end of the ladder in the pressed direction */
    ladder_probe(p, lv);
    if (p->input & (IN_UP | IN_DOWN)) {
        bool stay;
        if (p->input & IN_DOWN) stay = g_ladFeet == 1 || g_ladFeet == 2;
        else stay = g_ladUp3 == 1 || g_ladFeet == 2 || g_ladFeet == 1 || g_ladUp2 == 1;
        if (!stay) {
            if (!(p->input & IN_DOWN) && p->level == 0x15) { /* CLIFF: step onto the top */
                p->y = (p->prevY << 16) | (p->y & 0xffff);
                int cls;
                ground_delta_class(lv, IPART(p->x), IPART(p->y), &cls);
                if (cls == 2) set_state(p, PS_STAND);
                else p->anim.index = (1 - ((u32)IPART(p->y) >> 2)) & 7, p->anim.delay = 10;
            } else {
                set_state(p, PS_FALL);
            }
        }
    }
    if (p->input & (IN_LEFT | IN_RIGHT)) {
        p->ladderJump = true;
        check_jump(p);
        p->ladderJump = false;
    }
}

/* player_state_09: knocked out. Obelix flies off with the hit's speed;
 * Asterix floats up once the animation has changed. */
static void st_dead(Player *p, int camY) {
    if (p->stateFrames <= 1) {
        p->hurtTimer = 0x10000;
        p->outOfPlay = 2;
        anim_set(&p->anim, 10);
    }
    if (p->character != 1) {
        p->vy += 0x1000;
        p->y += p->vy;
        p->x += p->vx;
        if (camY <= IPART(p->y) - 0x148) p->outOfPlay = 3;
        return;
    }
    if (p->anim.anim != 10) {
        p->y -= 1 << 16;
        if (IPART(p->y) + 0x80 <= camY) p->outOfPlay = 3;
    }
}

/* FUN_00415442: drifting out of the level after an exit */
static void exit_drift(Player *p, const Level *lv) {
    if (p->level >= 0x1d || p->state == PS_DEAD) return;
    int x = IPART(p->x), y = IPART(p->y);
    switch (p->level) {
    case 2:
        if (x < 0x1b92) {
            if (y <= lv->heightPx + 0x40) p->y += 0x4000;
            return;
        }
        /* fall through */
    case 0: case 1: case 3: case 5: case 6: case 7: case 9: case 10: case 0xb: case 0xd: case 0xe: case 0xf:
    case 0x11: case 0x12: case 0x13:
        if (x <= lv->widthPx + 0x1b0) p->x += 1 << 16;
        return;
    case 8:
        if (y <= lv->heightPx + 0x40) p->y += 0x4000;
        return;
    case 0x15:
        if (x > -0x1b1) p->x -= 1 << 16;
        return;
    case 0x18: /* COFFR: climb out only when returning to BANK */
        if (lv->vaultOpen) return;
        /* fall through */
    case 0x16:
        if (y > -0x41) p->y -= 0x4000;
        return;
    default: return;
    }
}

/* player_state_08: charged punch (hold B: wind-up anim 21 -> 39 holds; release:
 * anim 41 strikes; hit test on its second frame with delay 4) */
static void st_punch(Player *p, const Level *lv, int camX, int screenW) {
    if (p->stateFrames < 2) {
        p->animLock = 0;
        anim_set(&p->anim, 21);
    }
    if (p->input & IN_LEFT) p->facingLeft = true;
    if (p->input & IN_RIGHT) p->facingLeft = false;
    if (p->anim.anim != 21) {
        if (p->anim.anim == 39) {
            if (!(p->input & IN_ATTACK)) {
                p->sounds |= SOUND(FX_SWING);
                anim_set(&p->anim, 41);
            }
        } else {
            if (p->anim.index == 1 && p->anim.delay == 4 && p->attack) {
                p->attack(p->attackCtx, p, true);
            }
            if (p->anim.ctl == -2) set_state(p, PS_STAND);
        }
    }
    i32 v = p->vy;
    if (p->vy >= 0) {
        int d = player_ground(p, lv);
        v = d;
        if (d < 7 && p->lastDelta >= 0) {
            p->y += d << 16;
            p->vx = 0;
            slide_check_ground(p, lv);
            if (p->input & IN_JUMP) {
                p->sounds |= SOUND(p->character ? FX_JUMP_A : FX_JUMP_O);
                p->vy = (i32)0xfffd4000;
            }
            return;
        }
    }
    p->lastDelta = v;
    p->vy += 0x1000;
    p->y += p->vy;
    p->x += p->vx;
    screen_clamp(p, camX, screenW);
    wall_stop_air(p, lv);
}

/* table 0x432bb8: animation of each state, restored after an attack overlay */
static const u8 STATE_ANIM[33] = {0, 3, 4, 6, 0, 8, 8, 24, 0, 10, 0, 0, 0, 0, 0, 0, 0,
                                   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 104, 128};

/* FUN_0041ec81: potion collected */
void player_drink_potion(Player *p) {
    p->sounds |= SOUND(FX_BONUS);
    p->superPunch = 900;
    p->score += 100;
    set_state(p, PS_POTION);
    anim_set(&p->anim, 16);
}

/* player_state_17: drinking the potion */
static void st_potion(Player *p) {
    if (p->anim.ctl == -2) set_state(p, PS_STAND);
}

/* FUN_00413615: while the potion lasts the player is invulnerable and every
 * tick is a full-strength punch (anim 0x12 when it connects) */
static void super_punch(Player *p) {
    if (p->superPunch == 0) return;
    if (--p->superPunch == 0) {
        if (p->state == PS_PUNCH) p->state = PS_STAND;
        anim_set(&p->anim, STATE_ANIM[p->state < 33 ? p->state : 0]);
        p->animLock = 0;
        return;
    }
    p->hurtTimer = 0x1003c;
    if (p->attack && p->attack(p->attackCtx, p, true)) anim_set(&p->anim, 0x12);
    if (p->anim.anim == 0x12 && p->anim.ctl == -2) anim_set(&p->anim, STATE_ANIM[p->state < 33 ? p->state : 0]);
}

/* FUN_004135b8: attack overlay bookkeeping (after every state handler) */
static void attack_overlay(Player *p) {
    if (p->animLock == 0) return;
    if (!(p->input & IN_ATTACK)) p->animLock = 2;
    if (p->anim.ctl == -2) {
        if (p->animLock != 2 && (p->input & IN_ATTACK)) set_state(p, PS_PUNCH);
        anim_set(&p->anim, STATE_ANIM[p->state < 33 ? p->state : 0]);
        p->animLock = 0;
    } else if (p->anim.index == 2 && p->anim.delay == 1 && p->attack) {
        p->attack(p->attackCtx, p, false);
    }
}

void player_hit(Player *p, int attackerX, int damage) {
    if ((p->hurtTimer & 0x10000) || p->immortal) return;
    p->animLock = 0;
    p->vx = attackerX < (p->x >> 16) ? 0x14000 : -0x14000;
    p->vy = -0x12aab;
    p->lastDelta = -1;
    p->sounds |= SOUND(p->character ? FX_HURT_A : FX_HURT_O);
    p->health -= damage;
    if (p->health <= 0) {
        set_state(p, PS_DEAD);
        return;
    }
    anim_set(&p->anim, 5);
    p->palJump=false;
    p->state = PS_FALL;
    p->stateFrames = 2;
    p->hurtTimer = 0x100b4;
}

void player_hurt(Player *p, int attackerX, int damage, int difficulty) {
    int d;
    if (difficulty == 2) d = damage - (damage >> 2);
    else if (difficulty == 1) d = damage - (damage >> 2) - (damage >> 3);
    else d = damage >> 1;
    player_hit(p, attackerX, d);
}

void player_damage(Player *p, int damage, int difficulty) {
    if (p->hurtTimer != 0 || p->immortal) return;
    p->animLock = 0;
    int d = damage;
    if (difficulty == 1) d = damage - (damage >> 2);
    else if (difficulty != 2) d = damage >> 1;
    p->sounds |= SOUND(p->character ? FX_HURT_A : FX_HURT_O);
    p->health -= d;
    if (p->health > 0) {
        anim_set(&p->anim, 5);
        p->hurtTimer = 0x100b4;
    } else {
        set_state(p, PS_DEAD);
    }
}

void player_init(Player *p, int x, int y, u16 *const *animScripts, int numAnims) {
    memset(p, 0, sizeof *p);
    p->health = 0x28; /* FUN_0041ec3a caps health at 40 */
    p->platDelta = 100;
    p->anim.scripts = animScripts;
    p->anim.numScripts = numAnims;
    anim_set(&p->anim, ANIM_STAND);
    p->x = x << 16;
    p->y = y << 16;
    p->width = 0x1c;
    p->state = PS_STAND;
    p->lives = 3; /* FUN_00411a9a */
}

static bool sublevel_pair(int a, int b) {
    static const int P[][2] = {{1, 0x15}, {3, 0x17}, {2, 0x16}, {0x16, 2}, {8, 0x18}, {0x18, 8}};
    for (size_t i = 0; i < sizeof P / sizeof P[0]; i++)
        if (P[i][0] == a && P[i][1] == b) return true;
    return false;
}

void player_spawn(Player *p, int x, int y, int level, int prevLevel) {
    p->outOfPlay = 0;
    p->animLock = 0;
    p->superPunch = 0;
    p->vx = p->vy = 0;
    p->hurtTimer = 0;
    if (p->health < 1) p->health = 0x28;
    p->facingLeft = false;
    p->input = p->prevInput = 0;
    if (!sublevel_pair(prevLevel, level)) p->coins = p->stars = p->items = 0;
    p->skidCounter = 0;
    p->camOff = false;
    /* FUN_00411b33 leaves +0x38 (last ground distance) and +0x40 (a platform's
     * ground offer) alone: the first tick of a level still sees the last
     * tick's, e.g. the boat's in CROSSING. The ladder-jump flag is a global. */
    p->level = level;
    /* only the integer parts (+6, +0xc) are written: the fractions carry over */
    p->x = (i32)((u32)x << 16 | ((u32)p->x & 0xffff));
    p->y = (i32)((u32)y << 16 | ((u32)p->y & 0xffff));
    p->prevX = x;
    p->prevY = y;
    if (level == 0x18) { /* COFFR: arrive on the ladder */
        set_state(p, PS_CLIMB);
        anim_set(&p->anim, ANIM_CLIMB);
    } else {
        set_state(p, PS_STAND);
        anim_set(&p->anim, ANIM_STAND);
    }
}

/* FUN_00411fdc */
void player_tick(Player *p, const Level *lv, int camX, int camY, int screenW) {
    p->prevX = IPART(p->x);
    p->prevY = IPART(p->y);
    p->stateFrames++;
    p->width = 0x1c;
    if (p->level == 1 && IPART(p->x) > 0x2787 && IPART(p->x) < 0x27bb) p->input &= ~IN_LEFT;
    if (p->outOfPlay == 1 && p->level != 4) exit_drift(p, lv);
    else switch (p->state) {
    case PS_STAND: st_stand(p, lv); break;
    case PS_WALK: st_walk(p, lv, camX, screenW); break;
    case PS_RUN: st_run(p, lv, camX, screenW); break;
    case PS_SKID: st_skid(p, lv, camX, screenW); break;
    case PS_PUNCH:
        st_punch(p, lv, camX, screenW);
        /* Holding a wind-up in midair bypasses the normal fall state.
         * Apply its pit check here too, before 16.16 Y can wrap around
         * and turn a fall into a level exit below the map. */
        fall_out(p, camY);
        break;
    case PS_CROUCH: st_crouch(p, lv); break;
    case PS_STANDUP: st_standup(p); break;
    case PS_POTION: st_potion(p); break;
    case PS_JUMP: st_jump(p, lv, camX, screenW, false); break;
    case PS_JUMP_SPECIAL: st_jump(p, lv, camX, screenW, true); break;
    case PS_FALL: st_fall(p, lv, camX, camY, screenW, false); break;
    case PS_SLIDE: st_slide(p, lv); break;
    case PS_SLIDE_JUMP: st_slide_jump(p, lv, camX, screenW); break;
    case PS_SLIDE_FALL: st_fall(p, lv, camX, camY, screenW, true); break;
    case PS_CLIMB: st_climb(p, lv, camY); break;
    case PS_DEAD: st_dead(p, camY); break;
    default: set_state(p, PS_FALL); break;
    }
    pi_tail(p);
}

void pi_tail(Player *p) {
    attack_overlay(p); /* FUN_004135b8 */
    super_punch(p);    /* FUN_00413615 */
    p->prevInput = p->input;
    p->animTick++;
    anim_tick(&p->anim); /* FUN_004155cd */
    /* player_update: invulnerability countdown in the low 16 bits */
    if (p->hurtTimer & 0xffff) {
        p->hurtTimer--;
        if ((p->hurtTimer & 0xffff) == 0) p->hurtTimer &= ~0x10000;
    }
}

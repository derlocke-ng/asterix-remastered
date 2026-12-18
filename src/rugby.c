#include "rugby.h"
#include "game.h"
#include "player_int.h"
#include "drawlist.h"

/* the rugby ball as it flies (193), the kicked ball (196), the tackler (192),
 * the messages (194 "ball lost", 195 the try) */
enum { T_TACKLER = 0xc0, T_BALL = 0xc1, T_MSG_LOST = 0xc2, T_MSG_TRY = 0xc3, T_KICKED = 0xc4 };

static int power_int(const Rugby *r) { return (int)(r->power >> 16); }
static void power_set_int(Rugby *r, int v) { r->power = (r->power & 0xffff) | ((u32)v << 16); }

static int xi(const Player *p) { return IPART(p->x); }
static int yi(const Player *p) { return IPART(p->y); }
static void set_xi(Player *p, int x) { p->x = (i32)(((u32)x << 16) | ((u32)p->x & 0xffff)); }
static void set_yi(Player *p, int y) { p->y = (i32)(((u32)y << 16) | ((u32)p->y & 0xffff)); }

static Player *other_of(Player *p, Player *obe, Player *ast) { return p == obe ? ast : obe; }

static void free_type(EntitySim *s, int type) { /* FUN_004150bd */
    for (int i = 0; i < ENT_SLOTS; i++)
        if (s->e[i].type == type) s->e[i].type = -1;
}

static bool type_exists(const EntitySim *s, int type) { /* FUN_0040ffd1 */
    for (int i = 0; i < ENT_SLOTS; i++)
        if (s->e[i].type == type) return true;
    return false;
}

void rugby_level_start(Game *g, Player *obe, Player *ast) {
    Rugby *r = &g->rugby;
    r->autoPass = false;
    r->score = 0;
    obe->rugbyOut = ast->rugbyOut = 0;
    r->humans = r->humans2 = 1;
    if (!obe->absent && !ast->absent) {
        r->humans = r->humans2 = 2;
        r->swapCtl = r->choice != 0;
    } else {
        if (!obe->absent) {
            if (r->choice != 0) r->swapCtl = true;
        } else if (r->choice != 1) {
            r->swapCtl = true;
        }
        r->choice = obe->absent ? 1 : 0;
    }
    /* 0x41500c (also after a lost life) */
    r->crowdQuiet = true;
    obe->rugbyBall = 1;
    obe->absent = false;
    ast->rugbyBall = 0;
    ast->absent = false;
    r->swapKeys = r->choice != 0;
    g->oly.timerFrozen = true; /* 0x42cfdc */
    r->event = 0;
    r->phase = 0;
    r->lost = 0;
}

/* FUN_00414e94: on the ground; never faster than walking (no running in rugby) */
static void accel(Player *p, bool stopToStand) {
    const i32 max = 0x18000;
    if (p->input & IN_LEFT) {
        p->facingLeft = true;
        p->vx = p->vx - 0x2000 < -max ? -max : p->vx - 0x2000;
    } else if (p->input & IN_RIGHT) {
        p->facingLeft = false;
        p->vx = p->vx + 0x2000 > max ? max : p->vx + 0x2000;
    } else if (pi_friction(p) && stopToStand) {
        pi_set_state(p, 0);
    }
}

/* FUN_004150e5: in the air */
static void air(Player *p) {
    i32 max = (p->input & IN_RUN) ? 0x28000 : 0x18000;
    if (p->input & IN_LEFT) {
        p->facingLeft = true;
        i32 v = p->vx - 0x1000;
        p->vx = v < -max ? -max : v;
    } else if (p->input & IN_RIGHT) {
        p->facingLeft = false;
        i32 v = p->vx + 0x1000;
        if (!p->launched && v > max) v = max;
        p->vx = v;
    } else if (p->vx >= 0) {
        p->vx = p->vx - 0x800 < 0 ? 0 : p->vx - 0x800;
    } else {
        p->vx = p->vx + 0x800 >= 0 ? 0 : p->vx + 0x800;
    }
}

/* FUN_00414e19: Attack passes, unless the team mate without the ball is
 * not at least 20 px behind */
static void pass_check(Player *p, Player *obe, Player *ast) {
    Player *mate = obe->rugbyBall == 0 ? obe : ast->rugbyBall == 0 ? ast : NULL;
    if (mate && xi(p) < xi(mate) + 0x14) return;
    if (p->animLock != 0 || !(p->input & IN_ATTACK)) return;
    p->animLock = 0;
    anim_set(&p->anim, 0x24);
    pi_set_state(p, 4);
}

static int run_anim(const Player *p) {
    i32 s = p->vx < 0 ? -p->vx : p->vx;
    if (s > 0x4000) return p->rugbyBall == 1 ? 0x16 : 4;
    return p->rugbyBall == 1 ? 0x2d : 9;
}

/* FUN_00414b70: the computer's part: the team mate without the ball keeps
 * to the left edge of the screen; the scrum walk-ins; the kick-off pass. */
static void steer(Rugby *r, Player *p, Player *obe, Player *ast, int camX) {
    if (r->phase != 0) {
        ast->input &= 0x70;
        obe->input &= 0x70;
    }
    if (xi(ast) < 0xf) set_xi(ast, 0xf);
    if (xi(obe) < 0xf) set_xi(obe, 0xf);
    Player *follower = NULL, *carrier = NULL;
    if (obe->rugbyBall == 0) {
        follower = obe;
        carrier = ast;
    } else if (ast->rugbyBall == 0) {
        follower = ast;
        carrier = obe;
    }
    if (follower) {
        if (follower->state == 0xb || follower->state == 6) {
            follower->input = 0;
        } else if (xi(follower) - 0xf < camX) {
            follower->input = IN_RIGHT;
            follower->vx = carrier->vx;
        } else if (xi(follower) - 0x14 > camX) {
            follower->input = IN_LEFT;
        } else {
            follower->facingLeft = false;
            follower->input = 0;
        }
    } else if (p->state == 0xd) {
        Player *o = other_of(p, obe, ast);
        switch (p->rugbyMode) {
        case 1: { /* to the ball; then 100 px on */
            p->input = 0;
            int d = r->ballX - xi(p);
            if (d >= 0 && d >= 8) {
                if (d >= 0x1a4) set_xi(p, camX - 0x1e);
                p->input = IN_RIGHT;
            } else if (d < 0 && -d >= 8) {
                p->input = IN_LEFT;
            } else {
                p->facingLeft = false;
                anim_set(&p->anim, 0x16);
                p->rugbyMode = 4;
                p->skidCounter = (u32)(xi(p) + 0x64);
            }
            break;
        }
        case 2: { /* to the ball and wait there */
            o->input = 0;
            int d = r->ballX - xi(p);
            if (d >= 0 && d >= 8) {
                p->input = IN_RIGHT;
            } else if (d < 0 && -d >= 8) {
                p->input = IN_LEFT;
            } else {
                p->facingLeft = false;
                anim_set(&p->anim, 0);
                p->rugbyMode = 3;
            }
            break;
        }
        case 4:
            o->input = 0;
            p->input = IN_RIGHT;
            if (xi(p) >= (i32)p->skidCounter) {
                p->rugbyMode = 5;
                anim_set(&p->anim, 0x2e);
            }
            break;
        default: p->input = 0; break;
        }
    }
    if (r->autoPass) {
        int d = (i16)xi(obe) - (i16)xi(ast);
        if (d >= 0x7d) obe->input = IN_ATTACK;
    }
    if (obe->rugbyBall == 4) obe->input = IN_RIGHT;
    else if (ast->rugbyBall == 4) ast->input = IN_RIGHT;
}

static Entity *spawn_ball(Rugby *r, EntitySim *s, const EntityTables *t, int x, int y, i32 vx, i32 vy) {
    Entity *b = entsim_spawn(s, t, T_BALL, x, y);
    r->ballDown = false;
    if (b) {
        b->vx = vx;
        b->vy = vy;
    }
    return b;
}

static void swap_receiver(Player *obe, Player *ast) {
    if (obe->rugbyBall) {
        obe->rugbyBall = 0;
        ast->rugbyBall = 4;
    } else {
        obe->rugbyBall = 4;
        ast->rugbyBall = 0;
    }
}

void rugby_player_tick(Game *g, Player *p, Player *obe, Player *ast, const Level *lv, EntitySim *s,
                       const EntityTables *t, int camX, int screenW) {
    Rugby *r = &g->rugby;
    p->prevX = IPART(p->x);
    p->prevY = IPART(p->y);
    p->stateFrames++;
    p->width = 0x1c;
    int state = p->state;
    steer(r, p, obe, ast, camX);
    bool first = p->stateFrames <= 1;
    switch (state) {
    case 0: /* 0x414a3e */
        anim_set(&p->anim, p->rugbyBall ? 0x2e : 0);
        if (p->rugbyBall == 1) {
            switch (r->phase) {
            case 1: goto done;
            case 2: /* after a try: wait, then pass to the kicker */
                if (power_int(r)) {
                    r->power -= 0x10000;
                    goto done;
                }
                p->input |= IN_ATTACK;
                pass_check(p, obe, ast);
                r->phase = 3;
                goto done;
            case 3: /* Attack starts the conversion */
                if (r->humans != 1) r->swapKeys = r->choice != 0;
                if (!(p->input & IN_ATTACK)) goto done;
                r->powerStep = 0;
                r->phase = 4;
                free_type(s, T_MSG_TRY);
                r->power &= 0xffff;
                goto done;
            case 4: /* hold Attack: the power goes round; release to kick */
                if (r->powerStep != 2 && (p->input & IN_ATTACK)) {
                    r->kickShown = power_int(r);
                    r->power += 0x9000;
                    if (power_int(r) == 0x2d) {
                        r->powerStep++;
                        r->power &= 0xffff;
                    }
                    goto done;
                }
                anim_set(&p->anim, 0x1d);
                pi_set_state(p, 10);
                goto done;
            default: break;
            }
        }
        if (p->input & (IN_LEFT | IN_RIGHT)) pi_set_state(p, (p->input & IN_RUN) ? 2 : 1);
        if (xi(p) <= 0x995) pi_check_jump(p);
        pass_check(p, obe, ast);
        break;
    case 1: case 2: /* 0x4149ad: running (at walking speed) */
        if (xi(p) >= 0x9f2 && p->rugbyBall == 1) {
            pi_set_state(p, 3);
            break;
        }
        if (first && p->animLock == 0) anim_set(&p->anim, run_anim(p));
        accel(p, true);
        p->x += p->vx;
        pi_screen_clamp(p, camX, screenW);
        pi_wall_stop(p, lv);
        if (xi(p) <= 0x995) pi_check_jump(p);
        pass_check(p, obe, ast);
        break;
    case 3: /* 0x41491c: the dive over the line: a try */
        if (first) {
            anim_set(&p->anim, 0x17);
            p->vx = 0x493e0;
            p->vy = (i32)0xfffe5250;
            r->crowdQuiet = false;
        }
        if (yi(p) <= 0xe0) {
            p->vy += 0x1000;
            p->y += p->vy;
        }
        if (!pi_friction(p)) {
            p->x += p->vx;
            break;
        }
        if (g->endCountdown == 0) {
            g->endCountdown = 0x14;
            r->score += 3;
            r->phase = 2;
            power_set_int(r, 0x12c);
        }
        g->endKind = 0;
        break;
    case 4: { /* 0x414800: the pass */
        r->autoPass = false;
        if (p->rugbyMode == 1) {
            if (p->anim.ctl == -2) {
                pi_set_state(p, 0);
                p->rugbyMode = 0;
            }
            break;
        }
        if (p->anim.anim != 0x2f) break;
        Entity *b = spawn_ball(r, s, t, xi(p) - 0x19, yi(p) - 0x28, (i32)0xfffc2f70, 0x13880);
        p->rugbyMode = 1;
        if (yi(p) < 0xe0) break;
        if (obe->rugbyBall == 0) {
            obe->rugbyBall = 4;
            ast->rugbyBall = 0;
        } else if (ast->rugbyBall == 0) {
            obe->rugbyBall = 0;
            ast->rugbyBall = 4;
        } else {
            pi_set_state(p, 0xd);
            p->rugbyBall = 0;
            if (b) b->v50 = 2;
            r->event = 1;
        }
        break;
    }
    case 5: /* 0x4147aa: jump */
        if (first) {
            p->vy = (i32)0xfffd4000;
            if (p->animLock == 0) anim_set(&p->anim, 0x1c);
        }
        p->vy += 0x1000;
        p->y += p->vy;
        p->input &= (u16)~IN_RUN;
        air(p);
        p->x += p->vx;
        pi_wall_stop(p, lv);
        if (p->vy >= 0) pi_set_state(p, 6);
        break;
    case 6: { /* 0x4146f9: fall */
        if (first) {
            p->lastDelta = -1;
            if (p->animLock == 0) anim_set(&p->anim, p->rugbyBall ? 0x30 : 0x2a);
        }
        p->vy += 0x1000;
        p->y += p->vy;
        p->input &= (u16)~IN_RUN;
        air(p);
        p->x += p->vx;
        pi_screen_clamp(p, camX, screenW);
        pi_wall_stop(p, lv);
        int d = player_ground(p, lv);
        if (d < 0 && p->lastDelta >= 0) {
            set_yi(p, 0xe0);
            p->vy = 0;
            i32 v = p->vx < 0 ? -p->vx : p->vx;
            pi_set_state(p, v <= 0x100 ? 0 : v <= 0x18000 ? 1 : 2);
        }
        p->lastDelta = d;
        break;
    }
    case 9: /* 0x4145dc: knocked out (not reached in a match) */
        if (first) {
            p->hurtTimer = 0x10000;
            p->outOfPlay = 2;
            p->camOff = true;
            anim_set(&p->anim, 0xa);
        }
        if (p->character == 1) {
            if (p->anim.anim != 0xa) {
                set_yi(p, yi(p) - 1);
                if (yi(p) + 0x80 <= s->camY) p->outOfPlay = 3;
            }
            break;
        }
        p->vy += 0x1000;
        p->y += p->vy;
        p->x += p->vx;
        if (yi(p) - 0x148 >= s->camY) p->outOfPlay = 3;
        break;
    case 10: { /* 0x4144de: the conversion kick */
        r->kickShown = power_int(r);
        if (p->rugbyMode == 1) {
            if (p->anim.ctl == -2) {
                pi_set_state(p, 0);
                p->rugbyMode = 0;
            }
            break;
        }
        if (p->anim.anim != 0x31) break;
        Entity *b;
        if (p == obe) {
            b = entsim_spawn(s, t, T_KICKED, xi(p) + 0xa, yi(p));
            if (b) {
                b->v50 = 0x28;
                b->vx = 0x3d090;
            }
        } else {
            b = entsim_spawn(s, t, T_KICKED, xi(p) - 0x19, yi(p) - 0x14);
            if (b) b->vx = 0x7a120;
        }
        int v = power_int(r);
        if (v >= 0x29) v = 0x29;
        else if (v >= 0x22) v = 0x22;
        if (b) b->vy = -(i32)((u32)(v >> 2) * 0x1b58u + 0x2710u);
        p->rugbyMode = 1;
        swap_receiver(obe, ast);
        break;
    }
    case 11: { /* 0x414414: a pass in mid-air (its entry, FUN_00414e06, is never called) */
        if (first && p->animLock == 0) anim_set(&p->anim, 0x32);
        p->vy += 0x1000;
        p->y += p->vy;
        p->input &= (u16)~IN_RUN;
        pi_air_accel(p);
        p->x += p->vx;
        pi_wall_stop(p, lv);
        if (p->vy < 0) break;
        Entity *b = spawn_ball(r, s, t, xi(p) - 0x19, yi(p) - 0x28, (i32)0xfffdb610, 0x1fbd0);
        if (b) b->v50 = 2;
        r->event = 1;
        p->rugbyMode = 1;
        swap_receiver(obe, ast);
        pi_set_state(p, 6);
        break;
    }
    case 12: { /* 0x41427b: tackled: the ball flies off backwards */
        if (first) {
            anim_set(&p->anim, 0x25);
            p->vx = 0x2710;
            p->vy = (i32)0xffffd8f0;
            Entity *b = p == obe ? spawn_ball(r, s, t, xi(p) - 0x19, yi(p) - 0x28, (i32)0xfffc2f70, 0x13880)
                                 : spawn_ball(r, s, t, xi(p) - 0x19, yi(p) - 0x14, (i32)0xfffc2f70, 0x9c40);
            p->rugbyMode = 1;
            if (yi(p) >= 0xe0) {
                if (obe->rugbyBall == 0) {
                    obe->rugbyBall = 4;
                    ast->rugbyBall = 5;
                } else if (ast->rugbyBall == 0) {
                    obe->rugbyBall = 5;
                    ast->rugbyBall = 4;
                } else {
                    p->rugbyBall = 5;
                    r->lastLoser = p == obe ? 1 : 2;
                    if (b) b->v50 = 2;
                    r->event = 1;
                }
                break;
            }
            if (b) {
                b->vx = (i32)0xffff3cb0;
                b->vy = 0x15f90;
            }
            p->rugbyBall = 5;
            r->lastLoser = p == obe ? 1 : 2;
            if (b) b->v50 = 2;
            pi_set_state(other_of(p, obe, ast), 0xd);
            r->event = 1;
            break;
        }
        if (yi(p) < 0xe0) {
            p->vy += 0x1000;
            p->y += p->vy;
            break;
        }
        if (!pi_friction(p)) {
            p->x += p->vx;
            break;
        }
        pi_set_state(p, 0xd);
        p->rugbyMode = 0;
        g->endKind = 0;
        break;
    }
    case 13: /* 0x414113: the scrum: both walk to the ball, then play on */
        if (p->rugbyBall != 6) {
            if (obe->state != ast->state || !r->ballDown) break;
            anim_set(&p->anim, 0);
            p->rugbyBall = 6;
            p->stateFrames = 0;
            obe->rugbyMode = 1;
            ast->rugbyMode = 2;
        }
        if (p->stateFrames <= 1 && p->animLock == 0) anim_set(&p->anim, run_anim(p));
        accel(p, false);
        p->x += p->vx;
        if ((obe->rugbyMode == 5 || ast->rugbyMode == 5) && (obe->rugbyMode == 3 || ast->rugbyMode == 3)) {
            ast->state = 0;
            ast->rugbyBall = 0;
            ast->rugbyMode = 0;
            ast->rugbyA4 = 0;
            ast->stateFrames = 0;
            r->swapKeys = r->choice != 0;
            anim_set(&ast->anim, 0);
            s->camMode = 2;
            obe->state = 0;
            obe->rugbyBall = 1;
            obe->rugbyMode = 0;
            obe->rugbyA4 = 0;
            obe->stateFrames = 0;
            obe->input = IN_ATTACK;
            pass_check(p, obe, ast);
        }
        break;
    default: break; /* 7 and 8 stop the game with an error */
    }
done:
    pi_tail(p);
}

/* FUN_0041028f: a score in Roman numerals on the scoreboard (ACT.SPR; the
 * strings at 0x4322dc, 8 bytes each: frames, 0 a gap, 0xff the end) */
static void score_draw(EntitySim *s, const EntityTables *t, int x, int score) {
    if (score >= 0x50) score -= 0x50;
    for (u32 i = 0; i < 8; i++, x += 8) {
        int f = exe_u8(t, 0x4322dcu + (u32)score * 8 + i);
        if (f == 0xff) break;
        if (f && s->draw) draw_add(s->draw, 0, x, 0x60, f, 0x2e);
    }
}

void rugby_routine(Game *g, Player *obe, Player *ast, EntitySim *s, const EntityTables *t, int camX) {
    Rugby *r = &g->rugby;
    if ((i16)yi(ast) > 0xe0) set_yi(ast, 0xe0);
    if ((i16)yi(obe) > 0xe0) set_yi(obe, 0xe0);
    if (!type_exists(s, T_TACKLER)) { /* FUN_0040ff48 */
        if (--r->tacklerTimer < 0) {
            r->tacklerTimer = 0x7d;
        } else if (r->tacklerTimer == 0) {
            if (r->phase < 2 && camX <= 0x800) {
                Entity *e = entsim_spawn(s, t, T_TACKLER, camX + 0x154, 0xe0);
                if (e) {
                    e->v50 = 0x3c;
                    e->v54 = 1;
                    e->mirror = true;
                    e->v4c = 1;
                    if (game_random(g, 0xff) >= 0x50) e->v4c = 0;
                }
            }
        } else if (r->tacklerTimer > 0x7d) {
            r->tacklerTimer = 0x7d;
        }
    }
    score_draw(s, t, 0xf4, r->score);
    score_draw(s, t, 0x124, s->difficulty == 0 ? 4 : s->difficulty == 1 ? 9 : 0xe); /* what the Romans have */
    if (r->event == -1) return;
    if (r->event >= 2) { /* the try */
        /* (x: what the scoreboard's drawing leaves in EAX; its first update
         * moves it to the middle of the screen) */
        Entity *e = entsim_spawn(s, t, T_MSG_TRY, 0x124 + 4 * 8, 0x64);
        if (e) e->blink = 0xf000;
        r->event = -1;
        return;
    }
    int ev = r->event;
    if (ev == 0) r->autoPass = true;
    if (r->lost != 2) { /* "ball lost" (the message frame: language * 4 + event, poked into 0x43b59a) */
        r->lost++;
        anim_poke((EntityTables *)t, 0x43b59au, (u16)(g->language * 4 + ev));
        entsim_spawn(s, t, T_MSG_LOST, g->language * 4 + ev, 0x64); /* (x: likewise EAX, the frame) */
        r->event = -1;
        return;
    }
    if (g->endCountdown != 0) return;
    /* the third: a life (FUN_00411ee4; in RUGBY it never takes the player out) */
    if (r->humans == 1) {
        Player *p = r->choice ? ast : obe;
        p->superPunch = 0;
        bool over = false;
        if (g->endCountdown == 0) {
            p->health = 0x28;
            if (--p->lives < 0) {
                p->lives = 0;
                p->rugbyOut = 1;
                over = true;
            }
        }
        g->endKind = 2;
        if (over) {
            g->endKind = 9;
            r->score += 0x50;
        }
    }
    /* TODO(port): two players (0x4101e8) */
    g->endCountdown = 0x14;
    r->phase = 5;
}

void rugby_camera_focus(const Game *g, const Player *obe, const Player *ast, int camMode, int *fx, int *fy) {
    int ox = (i16)xi(obe), oy = (i16)yi(obe), ax = (i16)xi(ast), ay = (i16)yi(ast);
    if (camMode == 2 || (obe->rugbyBall != 1 && ast->rugbyBall == 1)) {
        *fx = ax;
        *fy = ay;
    } else if (obe->rugbyBall == 1) {
        *fx = ox;
        *fy = oy;
    } else {
        *fx = g->rugby.ballX;
        *fy = oy;
    }
}

static void reset_player(Player *p) {
    p->state = 0;
    p->stateFrames = 0;
    p->rugbyBall = 0;
    p->rugbyMode = 0;
    p->rugbyA4 = 0;
}

bool rugby_countdown_end(Game *g, Player *obe, Player *ast, EntitySim *s) {
    Rugby *r = &g->rugby;
    if (r->score >= 0x50) { /* lost */
        g->endKind = 9;
        g->gameOver = true;
        obe->absent = ast->absent = true;
        g->nextLevel = 5;
        return true;
    }
    int target = s->difficulty == 0 ? 4 : s->difficulty == 1 ? 9 : 0xe;
    if (r->score >= target) { /* won: ROAD */
        g->endKind = 0;
        g->returnLevel = 4; /* outer loop, 40e375 */
        g->nextLevel = 5;
        return true;
    }
    if (r->phase == 4 || r->phase == 5) { /* 0x40e882: kick-off again */
        set_yi(obe, 0xe0);
        set_yi(ast, 0xe0);
        r->crowdQuiet = true;
        free_type(s, T_BALL);
        free_type(s, T_TACKLER);
        reset_player(obe);
        obe->skidCounter = 0;
        reset_player(ast);
        ast->skidCounter = 0;
        set_xi(obe, 0x17c);
        set_xi(ast, 0xf0);
        /* 0x41500c */
        obe->rugbyBall = 1;
        ast->rugbyBall = 0;
        r->swapKeys = r->choice != 0;
        g->oly.timerFrozen = true;
        r->event = 0;
        r->phase = 0;
        r->lost = 0;
        return false;
    }
    if (r->phase == 2) { /* 0x40e7ab: line up for the conversion */
        r->crowdQuiet = true;
        r->event = 2;
        int ob = obe->rugbyBall == 1 ? 1 : 0, ab = ast->rugbyBall == 1 ? 1 : 0;
        obe->rugbyBall = ab;
        ast->rugbyBall = ob;
        r->swapKeys = !r->swapKeys;
        obe->state = 0;
        obe->stateFrames = 0;
        obe->rugbyMode = obe->rugbyA4 = 0;
        obe->skidCounter = 0;
        ast->state = 0;
        ast->stateFrames = 0;
        ast->rugbyMode = ast->rugbyA4 = 0;
        ast->skidCounter = 0;
        set_xi(obe, 0x73a);
        set_xi(ast, 0x73a);
        return false;
    }
    return true;
}

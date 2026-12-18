#include "game.h"

#include <string.h>

u32 game_random(Game *g, u32 range) {
    u16 a = (u16)(g->rngA << 3 | g->rngA >> 13);
    if (a & 0x8000) {
        a ^= g->rngB;
        g->rngB = (u16)(g->rngB >> 1 | g->rngB << 15);
    }
    g->rngA = a;
    u16 n = (u16)(range + 1);
    if (n == 0) return (range & 0xffff0000u) | a;
    return ((u32)a * n) >> 16;
}

void game_init(Game *g, int level, const EntityTables *t) {
    memset(g, 0, sizeof *g);
    if (t) {
        g->rngA = exe_u16(t, 0x42a1d0u);
        g->rngB = exe_u16(t, 0x42a1d2u);
    }
    g->level = g->nextLevel = level;
    g->prevLevel = -1;
    g->returnLevel = -1;
    g->respawnX = g->respawnY = -1;
    for (int i = 0; i < 29; i++) g->bonusLevel[i] = t ? t->bonusLevel[i] : -1;
    g->language = 1;
    g->numMemo = t ? t->numBankMemo : 0;
    if (g->numMemo > GAME_MEMO_MAX) g->numMemo = GAME_MEMO_MAX;
    for (int i = 0; i < g->numMemo; i++) {
        g->memo[i][0] = t->bankMemo[i][0];
        g->memo[i][1] = t->bankMemo[i][1];
    }
}

void game_begin_level(Game *g, int defaultX, int defaultY, int *x, int *y) {
    g->prevLevel = g->level;
    g->level = g->nextLevel;
    g->endCountdown = 0;
    /* player_spawn: the level start (0x42c4b4/b8) unless a respawn point is set */
    *x = defaultX;
    *y = defaultY;
    if (g->respawnX != -1) {
        *x = g->respawnX;
        *y = g->respawnY;
    }
}

static void memo_clear(Game *g) { memset(g->memoTaken, 0, sizeof g->memoTaken); } /* FUN_00417b4a */

void game_level_started(Game *g, const Player *p) {
    /* FUN_004139f0: BANK restarted at its entrance (after losing a life) */
    if (g->level == 8 && (p->x >> 16) == 0x40 && (p->y >> 16) == 0xf0) {
        memo_clear(g);
        g->vaultBroken = 0;
    }
    /* FUN_0040fba5 */
    Olympics *o = &g->oly;
    o->timerFrozen = false;
    switch (g->level) {
    case 0xc: /* 0x41056d: the stadium, by what it shows next (table 0x43242c) */
        if (o->stage == 0) {
            o->points[0] = o->points[1] = o->points[2] = 0;
            o->best[0] = o->best[1] = o->best[2] = 0x1b12;
            o->attempts = 0;
        } else if (o->stage == 6) { /* the javelin: the largest result counts */
            o->best[0] = o->best[1] = o->best[2] = 0;
            o->attempts = 0;
        } else if (o->stage == 3) {
            o->best[0] = o->best[1] = o->best[2] = 0x1b12;
            o->attempts = 0;
        }
        o->started = false;
        break;
    case 0x14: /* 0x4115a6: BULL */
        o->bullFlags = 0;
        break;
    case 0x19: case 0x1a: case 0x1b: /* 0x4104fa: an event */
        o->result[0] = o->result[1] = o->result[2] = 0;
        o->started = false;
        o->turn = !o->turn;
        break;
    case 7: /* MOUNTAIN, before BANK */
        memo_clear(g);
        g->vaultBroken = 0;
        g->objective = 0;
        break;
    case 0x10: case 0x17: g->objective = 0; break;
    default: break;
    }
}

static void leave_at(Player *p, i32 timer);

/* FUN_00410bca: one of run / jump / attack pressed and released again */
static bool oly_button(Olympics *o, u16 any) {
    if (!o->buttonDown) {
        if (any & 0x70) o->buttonDown = true;
        return false;
    }
    if (any & 0x70) return false;
    o->buttonDown = false;
    return true;
}

/* FUN_00410d23: the order on the board also decides the points. */
static void oly_award(Olympics *o) {
    int order[3];
    oly_rank(o->best, o->rankByMax, order);
    for (int i = 0; i < 3; i++) o->points[order[i]] += 3 - i;
}

static void oly_next(Game *g, int level) {
    g->nextLevel = level;
    g->endCountdown = 1;
    g->endKind = 2;
}

/* FUN_00410c1f: the stadium holds the players above the screen */
static void oly_hold(Player *p) { p->y = (i32)((u32)(i16)-10 << 16 | ((u32)p->y & 0xffff)); }

void game_stadium_tick(Game *g, Player *p, u16 anyInput) {
    Olympics *o = &g->oly;
    o->timerFrozen = true;
    static const int EVENT[3] = {0x19, 0x1a, 0x1b};
    int st = o->stage;
    switch (st) {
    case 0: case 3: case 6: /* the event's title */
        oly_hold(p);
        if (oly_button(o, anyInput)) oly_next(g, EVENT[st / 3]);
        break;
    case 1: case 4: case 7: { /* an attempt's results */
        o->rankByMax = st == 7;
        oly_hold(p);
        for (int k = 0; k < 3; k++) {
            if (st == 7) { /* the javelin: a throw short of the line counts 0 */
                if (o->result[k] < 0) o->result[k] = 0;
                if (o->result[k] >= o->best[k]) o->best[k] = o->result[k];
            } else if (o->result[k] <= o->best[k]) {
                o->best[k] = o->result[k];
            }
        }
        if (!oly_button(o, anyInput)) break;
        oly_next(g, EVENT[st / 3]);
        if (o->attempts >= 3) {
            g->nextLevel = 0xc;
            o->stage = st + 1;
        }
        break;
    }
    case 2: case 5: case 8: /* the standings after the event: points by rank */
        o->rankByMax = st == 8;
        oly_hold(p);
        if (!oly_button(o, anyInput)) break;
        if (g->endCountdown == 0) oly_award(o);
        oly_next(g, 0xc);
        o->stage = st + 1;
        break;
    case 9: /* the final standings */
        o->rankByMax = true;
        oly_hold(p);
        if (oly_button(o, anyInput)) o->stage = 10;
        break;
    case 10: /* the podium (the camera moves to x 448, nobody holds the player up any more): won,
              * on to DESERT; else the Games start over, for a life */
        o->rankByMax = true;
        if (!oly_button(o, anyInput)) break;
        if (o->points[2] >= o->points[1] && o->points[2] >= o->points[0]) {
            g->nextLevel = 0xd;
            g->returnLevel = 0xc;
            g->endCountdown = 1;
            g->endKind = 0;
            g->respawnX = -1;
            break;
        }
        /* lost: the stadium starts over (the same level runs on). (FUN_0040f772
         * is called here too, but on whatever ESI the drawing left behind - a
         * standings record - so the player stays in play.) */
        g->endKind = 2;
        g->nextLevel = 0xc;
        o->stage = 0;
        g->respawnX = g->respawnY = -1;
        o->points[0] = o->points[1] = o->points[2] = 0;
        o->best[0] = o->best[1] = o->best[2] = 0x1b12;
        o->attempts = 0;
        o->started = false;
        /* FUN_00411ee4: a life */
        p->superPunch = 0;
        if (g->endCountdown == 0) {
            p->health = 0x28;
            if (--p->lives < 0) {
                g->gameOver = true;
                g->endKind = 9;
                g->endCountdown = 1;
                o->stage = 11;
            }
        }
        break;
    default: break;
    }
}

void game_memo_take(Game *g, int x, int y) {
    for (int i = 0; i < g->numMemo; i++)
        if (g->memo[i][0] == (i16)x && g->memo[i][1] == (i16)y) {
            g->memoTaken[i] = 1;
            return;
        }
}

bool game_memo_taken(const Game *g, int x, int y) {
    for (int i = 0; i < g->numMemo; i++)
        if (g->memo[i][0] == (i16)x && g->memo[i][1] == (i16)y && g->memoTaken[i]) return true;
    return false;
}

/* FUN_0040f772: the player leaves the level (out of play, drifts off); the
 * time left is banked for the tally */
static void leave_at(Player *p, i32 timer) {
    p->outOfPlay = 1;
    p->timeBonus = (i32)((u32)timer / 0x150u);
}
#define leave(p) leave_at(p, g->timer)

/* FUN_0040f723: with all 10 stars (0x42c8e8) go to the level's bonus stage.
 * Returns true when it did. */
static bool bonus(Game *g, const Player *p) {
    if (g->level >= 0x1d || g->level < 0 || g->level >= 29) return false;
    if (p->stars <= 9 || g->bonusLevel[g->level] == -1) return false;
    g->nextLevel = g->bonusLevel[g->level];
    g->returnLevel = -1;
    return true;
}

/* 0x40ee3f: walk off the right edge -> next level */
static void exit_right(Game *g, Player *p, int x, int widthPx) {
    if (x < widthPx - 2) return;
    g->endKind = 0;
    if (!bonus(g, p)) {
        g->returnLevel = g->level;
        g->nextLevel = g->level + 1;
    }
    g->respawnX = -1;
    leave(p);
}

/* Shafts between a level and its sub-level: x in [base, base + 16) for the
 * given bases. Returns the matching base or -1. */
static int shaft(int x, const int *bases, int n) {
    for (int i = 0; i < n; i++)
        if (x >= bases[i] && x < bases[i] + 0x10) return bases[i];
    return -1;
}

static void go(Game *g, Player *p, int level, int x, int y) {
    g->respawnX = x;
    g->respawnY = y;
    g->nextLevel = level;
    leave(p);
    g->endKind = 2;
}

void game_check_exit(Game *g, Player *p, int widthPx) {
    if (p->outOfPlay != 0 || g->endCountdown != 0) return;
    int x = (i16)(p->x >> 16), y = (i16)(p->y >> 16);
    static const int BANK_SHAFTS[] = {0x100, 0x300, 0x500, 0x700};
    static const int GARDEN_HOLES[] = {0x1170, 0x1570};
    static const int SOUTER_SHAFTS[] = {0x50, 0x7a0};
    int b;
    switch (g->level) {
    case 1: /* 0x40eee8: CROSSING -> CLIFF */
        if (x >= widthPx - 2) {
            g->endKind = 0;
            g->nextLevel = 0x15;
            g->returnLevel = 1;
            g->respawnX = -1;
            leave(p);
        }
        break;
    case 2: /* 0x40ef85: GARDEN: right edge, or down a hole into SOUTER */
        exit_right(g, p, x, widthPx);
        if (y > 0xfa && (b = shaft(x, GARDEN_HOLES, 2)) >= 0) go(g, p, 0x16, b == 0x1170 ? 0x58 : 0x7a8, 0x20);
        break;
    case 3: /* 0x40f0e6: LONDON -> TOWER */
        if (x >= widthPx - 2) {
            g->nextLevel = 0x17;
            g->returnLevel = 3;
            g->respawnX = -1;
            leave(p);
            g->endKind = 0;
        }
        break;
    case 7: /* 0x40f4a3: MOUNTAIN: right edge, high up */
        if (y <= 0x78) exit_right(g, p, x, widthPx);
        break;
    case 8: /* 0x40f132: BANK: climb down a shaft into the vault (COFFR) */
        if (p->state == PS_CLIMB && y >= 0xfa && (b = shaft(x, BANK_SHAFTS, 4)) >= 0) {
            g->returnLevel = -1;
            go(g, p, 0x18, b + 8, 0x24);
        }
        break;
    case 12: break; /* 0x40f59a: GAMES has its own flow */
    case 0x19: case 0x1a: case 0x1b: /* 0x40f5ca / 0x40f63d / 0x40f6b0: all three results in -> the stadium */
        if (g->oly.result[0] && g->oly.result[1] && g->oly.result[2]) {
            g->endKind = 2;
            g->nextLevel = 0xc;
            g->oly.stage = g->level == 0x19 ? 1 : g->level == 0x1a ? 4 : 7;
            g->respawnX = -1;
            leave(p);
        }
        break;
    case 0x10: /* 0x40f4fb: PALACE: objective done -> PIRATES */
        if (g->objective >= 4) {
            g->endKind = 0;
            g->nextLevel = 0x11;
            g->returnLevel = 0x10;
            g->respawnX = -1;
            leave(p);
            g->endCountdown = 0x23;
        }
        break;
    case 0x11: /* 0x40ee8e: PIRATES: right edge at the bottom */
        if (y >= 0x5b4) exit_right(g, p, x, widthPx);
        break;
    case 0x15: /* 0x40ef34: CLIFF: top left -> GARDEN */
        if (y <= 0x40 && x <= 2) {
            g->endKind = 0;
            if (!bonus(g, p)) {
                g->nextLevel = 2;
                g->returnLevel = 0x15;
            }
            g->respawnX = -1;
            leave(p);
        }
        break;
    case 0x16: /* 0x40f02d: SOUTER: up a shaft back into GARDEN */
        if (y < 0x10 && (b = shaft(x, SOUTER_SHAFTS, 2)) >= 0) {
            g->trapdoorsGone = true;
            go(g, p, 2, b == 0x50 ? 0x1178 : 0x1578, 0xf0);
        }
        break;
    case 0x17: /* 0x40f451: TOWER: objective done -> RUGBY */
        if (g->objective >= 5) {
            g->endKind = 0;
            if (!bonus(g, p)) {
                g->nextLevel = 4;
                g->returnLevel = 3;
            }
            g->respawnX = -1;
            leave(p);
            g->endCountdown = 0x23;
        }
        break;
    case 0x18: /* 0x40f2b2: COFFR: vault open -> PORT, else climb back up into BANK */
        g->returnLevel = -1;
        if (g->objective >= 1) {
            g->nextLevel = 9;
            g->returnLevel = 8;
            g->endKind = 0;
            g->respawnX = -1;
            leave(p);
            g->endCountdown = 0x23;
        } else if (y < 0x20 && (b = shaft(x, BANK_SHAFTS, 4)) >= 0) {
            go(g, p, 8, b + 8, 0xf0);
        }
        break;
    default:
        if (g->level < 0x19) exit_right(g, p, x, widthPx);
        /* 0x40f546: a bonus stage ends when everything is collected or its time is nearly up */
        else if (g->level > 0x1c && (p->coins + p->items >= g->collectTotal || g->timer <= 5)) {
            g->nextLevel = g->level - 0x1c;
            g->returnLevel = g->level - 0x1d;
            g->respawnX = -1;
            leave(p);
        }
        break;
    }
}

void game_player_lost(Game *g, Player *p) {
    if (g->level >= 0x1d) { /* lost in a bonus stage: no life taken, on to the level after it */
        g->nextLevel = g->level - 0x1c;
        g->returnLevel = g->level - 0x1d;
        g->respawnX = -1;
        leave(p);
        p->superPunch = 0;
        p->absent = true; /* FUN_00411ee4 removes the player; FUN_004119d0 brings him back for the next level */
        g->endCountdown = 1;
        return;
    }
    /* FUN_00411ee4 */
    p->superPunch = 0;
    g->endKind = 2;
    if (g->endCountdown == 0) {
        p->health = 0x28;
        if (--p->lives < 0) {
            g->gameOver = true;
            g->endKind = 9;
            g->endCountdown = 1;
            return;
        }
    }
    if (g->level == 8) { /* BANK: back to its entrance */
        g->respawnX = 0x40;
        g->respawnY = 0xf0;
    }
    if (g->level == 2) {
        g->respawnX = 0x40;
        g->respawnY = 0x80;
    }
    g->endCountdown = 1;
    if (g->level == 0x18) { /* lost in the vault: BANK from its start */
        g->nextLevel = 8;
        g->respawnX = g->respawnY = -1;
    }
}

i32 game_timeout(Game *g, Player *p) {
    i32 timer = 0;
    if (g->level == 0x18) { /* the vault: back to BANK's entrance */
        g->level = g->nextLevel = 8;
        timer = 0x5d30;
        g->respawnX = 0x40;
        g->respawnY = 0xf0;
    }
    if (g->level == 0x16) { /* the cave: back to GARDEN's start */
        g->level = g->nextLevel = 2;
        timer = 0x63c0;
        g->respawnX = 0x40;
        g->respawnY = 0x80;
    }
    p->health = 0x28;
    g->endKind = 8;
    if (--p->lives < 0) {
        g->gameOver = true;
        g->endKind = 9;
    }
    g->endCountdown = 1;
    return timer;
}

bool game_finished(const Game *g) {
    /* 40e3ea: after BULL the outer loop returns before loading nextLevel
     * (the numerical successor, CLIFF, is a sublevel of CROSSING). */
    return g->level == 0x14 && g->endKind == 0 && g->returnLevel == 0x14 && !g->gameOver;
}

bool game_shows_tally(const Game *g) {
    /* FUN_0041f710, run with the level just left as "the level" (0x42c4a8)
     * unless a bonus stage was played */
    bool afterBonus = g->level > 0x1c;
    if (g->endKind == 9) return false;
    if (!afterBonus) {
        if (g->endKind == 2 || g->endKind == 8) return false;
        int r = g->returnLevel;
        if (r == 1 || (r == 3 && g->level != 0x17) || r == 4 || r == 8 || r == 0xc || r == 0x10 || r == 0x14) return false;
    }
    return true;
}

void game_level_ended(Game *g, Player *p) {
    if (!game_shows_tally(g)) return;
    /* FUN_0041fc83 / FUN_00420075: the counting screen */
    p->score += 50 * p->timeBonus;
    p->timeBonus = 0;
    if (p->coins > 0) {
        p->coinBank += p->coins;
        p->lives += p->coinBank / 50;
        p->coinBank %= 50;
    }
}

bool game_frame_end(Game *g, const Player *p, int spins) {
    for (int k = 0; k < spins; k++) {
        if (g->endCountdown == 0 && p->outOfPlay == 1) { /* FUN_0040ec9b */
            g->endCountdown = 1;
            if (g->level >= 0x19 && g->level <= 0x1b) { /* an Olympic attempt is over */
                g->oly.attempts++;
                g->endCountdown = 0x69;
            }
        }
        if (g->endCountdown != 0 && --g->endCountdown == 0) return true;
    }
    return false;
}

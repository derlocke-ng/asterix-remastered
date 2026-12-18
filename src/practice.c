#include "practice.h"

/* In story order, with the optional rooms next to their entrances.
 * PODIUM has art but no independent player or level routine. */
const int practice_levels[PRACTICE_COUNT] = {0,  1,  21, 2,  22, 3,  23, 4,  5,  6,  7,  8,  24, 9,  10,
                                             11, 12, 25, 26, 27, 13, 14, 15, 16, 17, 18, 19, 20, 29, 30,
                                             31, 32, 34, 35, 36, 38, 39, 40, 42, 43, 44, 46, 47, 48};
int practice_index(int level) {
    for (int i = 0; i < PRACTICE_COUNT; i++)
        if (practice_levels[i] == level) return i;
    return -1;
}

bool practice_start(World *w, int level, int difficulty, int hero) {
    if (practice_index(level) < 0) return false;
    const Assets *assets = w->assets;
    const BasePalette *base = w->basePal;
    EntityTables *tables = w->ent;
    int width = w->fbW, height = w->fbH;
    world_free(w);
    /* The two underground maps inherit a running timer and the entry
     * shaft from their parent. Their placeholder spawns are in walls. */
    int parent = level == 22 ? 2 : level == 24 ? 8 : level;
    if (!world_init_as(w, assets, base, tables, level_exe_name(parent), width, height, difficulty, hero))
        return false;
    if (parent != level) {
        w->game.nextLevel = level;
        w->game.respawnX = level == 22 ? 0x58 : 0x108;
        w->game.respawnY = level == 22 ? 0x20 : 0x24;
        if (!world_start_level(w)) return false;
    }
    if (level == 25 || level == 26)
        for (int i = 0; i < 3; i++)
            w->game.oly.best[i] = 0x1b12;
    return true;
}

bool practice_step(World *w, const Practice *s, u16 input, int *time) {
    if(s->coop && !w->coop)world_join(w);
    w->player.snes = w->ast.snes = s->snes;
    if(w->coop){
        w->partnerInput=s->partnerInput;
        if(world_dual(w))world_partner(w)->snes=s->partnerSnes;
        else input|=s->partnerInput;
    }
    w->player.immortal = w->ast.immortal = s->enabled[NO_DAMAGE];
    if (s->enabled[EXTRA_LIVES]) {
        if (w->player.lives < 3) w->player.lives = 3;
        if (w->ast.lives < 3) w->ast.lives = 3;
    }
    int level = w->game.level;
    if (s->enabled[AUTO_RUN] && (level == 20 || (level >= 25 && level <= 27)))
        input = (input & ~IN_RUN) | ((w->levelTick / 3) % 2 ? IN_RUN : 0);
    w->freezeClock = s->enabled[STOP_CLOCK];
    return world_step(w, input, time);
}

/* Rewind stays in process and in one level. The same room can have
 * fresh allocations after a lost life. Only copy mutable state, leaving
 * the live sprite banks, assets, and allocated buffers in place. */
static size_t transfer(World *w, u8 *bytes, bool restore, bool disk) {
    size_t off = 0;
#define COPY(ptr, n)                                                                                         \
    do {                                                                                                     \
        size_t len = (n);                                                                                    \
        if (bytes && len) {                                                                                  \
            if (restore)                                                                                     \
                memcpy((ptr), bytes + off, len);                                                             \
            else                                                                                             \
                memcpy(bytes + off, (ptr), len);                                                             \
        }                                                                                                    \
        off += len;                                                                                          \
    } while (0)
#define FIELD(f) COPY(&(f), sizeof(f))
    Level *lv = &w->lv;
    FIELD(w->dac);
    FIELD(lv->pal6);
    FIELD(lv->palette);
    FIELD(lv->whiten);
    FIELD(lv->fg.autoOff);
    FIELD(lv->bg.autoOff);
    FIELD(lv->cycles);
    FIELD(lv->pats);
    FIELD(lv->patHold);
    FIELD(lv->targets);
    FIELD(lv->vaultOpen);
    COPY(lv->colMap, (size_t)lv->colSize);
    if (lv->atomMap) COPY(lv->atomMap, (size_t)lv->numAtoms4 * sizeof(u16));
    /* Everything after the spawn bitset pointer is inline state or points
     * to this World or its long-lived entity tables. */
    FIELD(w->sim.e);
    COPY(w->sim.spawned, (size_t)w->sim.numSen * sizeof(bool));
    if (!disk) {
        COPY(&w->sim.numSen, sizeof(EntitySim) - offsetof(EntitySim, numSen));
        COPY(&w->player, sizeof(World) - offsetof(World, player));
    } else {
        /* Use the fresh world's allocation sizes, scripts and callbacks.
         * Skip trace-only copies of Player, which also contain pointers. */
        COPY(&w->sim.frameCounter, offsetof(EntitySim, t) - offsetof(EntitySim, frameCounter));
        FIELD(w->sim.camX);
        FIELD(w->sim.camY);
        FIELD(w->sim.camMode);
        FIELD(w->sim.camFocusX);
        FIELD(w->sim.camFocusY);
        COPY(&w->sim.palaceFlag, sizeof(EntitySim) - offsetof(EntitySim, palaceFlag));
        for (int i = 0; i < 2; i++) {
            Player *p = i ? &w->ast : &w->player;
            COPY(p, offsetof(Player, anim));
            COPY(&p->anim.anim, sizeof(AnimPlayer) - offsetof(AnimPlayer, anim));
            COPY(&p->animLock, offsetof(Player, attack) - offsetof(Player, animLock));
            COPY(&p->snes, sizeof(Player) - offsetof(Player, snes));
        }
        COPY(&w->game, sizeof(World) - offsetof(World, game));
    }
    for (int i = 0; i < w->ent->numAnims; i++)
        COPY(w->ent->animScripts[i], (size_t)w->ent->animLen[i] * sizeof(u16));
#undef FIELD
#undef COPY
    return off;
}

size_t world_snapshot(World *w, u8 *bytes, bool restore) {
    return transfer(w, bytes, restore, true);
}

void history_reset(History *h) {
    free(h->buffer);
    memset(h, 0, sizeof *h);
}

void history_record(History *h, World *w) {
    if (w->drawPending || !w->loaded) return;
    if (h->owner != w || h->level != w->game.level) {
        history_reset(h);
        h->owner = w;
        h->level = w->game.level;
        h->stride = transfer(w, NULL, false, false);
        if (h->stride && h->stride <= 256 * 1024) h->buffer = malloc(h->stride * HISTORY_COUNT);
        if (!h->buffer) logw("Rewind unavailable for %s", w->lv.name);
    }
    if (!h->buffer) return;
    if (h->divider) {
        h->divider--;
        return;
    }
    h->divider = 2; /* every third DOS frame, about 15 seconds of history */
    transfer(w, h->buffer + h->stride * h->head, false, false);
    h->head = (h->head + 1) % HISTORY_COUNT;
    if (h->count < HISTORY_COUNT) h->count++;
}

bool history_back(History *h, World *w) {
    if (!h->count || h->owner != w || !w->loaded || h->level != w->game.level ||
        h->stride != transfer(w, NULL, false, false))
        return false;
    h->head = (h->head + HISTORY_COUNT - 1) % HISTORY_COUNT;
    transfer(w, h->buffer + h->stride * h->head, true, false);
    h->count--;
    h->divider = 2;
    return true;
}

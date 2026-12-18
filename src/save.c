#include "save.h"
#include "cartridge.h"
#include "frontend.h"
#include <zlib.h>

/* Versioned local snapshot. All fields are fixed-size or sized by a freshly
 * loaded level. Never write runtime addresses, callback pointers or filenames. */
enum { FORMAT = 1, LIMIT = 512 * 1024 };
typedef struct {
    u32 magic, format, layout, bytes, cartridge, dataCRC, hero, level, score;
    u32 width, height, difficulty, behavior, checksum;
} Header;
static u32 layout(void) {
    const u32 sizes[] = {sizeof(World),         sizeof(Game),           sizeof(Entity),
                         sizeof(Player),        sizeof(EntitySim),      sizeof(Level),
                         offsetof(World, game), offsetof(Player, anim), offsetof(EntitySim, game)};
    return crc32(0, (const u8 *)sizes, sizeof sizes);
}
static char *filename(SaveSource cart, int slot) {
    if (slot < 1 || slot > SAVE_SLOTS) return NULL;
    const char *test = getenv("AO_TEST_PREFS");
    if (test && *test) {
        char *out = NULL;
        if (SDL_CreateDirectory(test)) SDL_asprintf(&out, "%s/%s-%d.sav", test, save_prefix(cart), slot);
        return out;
    }
    char *dir = SDL_GetPrefPath("AsterixRemastered", "Launcher"), *path = NULL;
    if (dir) SDL_asprintf(&path, "%s%s-%d.sav", dir, save_prefix(cart), slot);
    SDL_free(dir);
    return path;
}
static Header *read_slot(SaveSource cart, int slot, SaveInfo *info) {
    char *path = filename(cart, slot);
    SDL_PathInfo file;
    if (!path || !SDL_GetPathInfo(path, &file)) {
        SDL_free(path);
        return NULL;
    }
    info->exists = true;
    info->modified = file.modify_time;
    size_t len = 0;
    Header *h = file.size > sizeof *h && file.size <= LIMIT ? SDL_LoadFile(path, &len) : NULL;
    SDL_free(path);
    if (!h || len <= sizeof *h || len > LIMIT || h->magic != 0x31534f41 || h->format != FORMAT ||
        h->layout != layout() || h->bytes != len - sizeof *h || h->cartridge != cart || h->hero > 1 ||
        h->difficulty > 2 || h->behavior > BEHAVIOR_DOS || practice_index((int)h->level) < 0 ||
        h->width < 64 || h->width > 4096 || h->height < 64 || h->height > 2160) {
        SDL_free(h);
        return NULL;
    }
    u32 checksum = h->checksum;
    h->checksum = 0;
    if (crc32(0, (const u8 *)h, (uInt)len) != checksum) {
        SDL_free(h);
        return NULL;
    }
    info->valid = true;
    info->hero = h->hero;
    info->level = h->level;
    info->points = h->score;
    info->width = h->width;
    info->height = h->height;
    info->difficulty = h->difficulty;
    info->behavior = h->behavior;
    return h;
}
SaveInfo save_info(SaveSource cartridge, int slot) {
    SaveInfo info = {0};
    SDL_free(read_slot(cartridge, slot, &info));
    return info;
}
int save_latest(SaveSource cartridge) {
    int best = 0;
    int64_t time = 0;
    for (int i = 1; i <= SAVE_SLOTS; i++) {
        SaveInfo info = save_info(cartridge, i);
        if (info.valid && info.modified >= time) {
            best = i;
            time = info.modified;
        }
    }
    return best;
}

static u32 data_crc(const World *w) {
    if (rom_only(w->assets)) return crc32(0, w->assets->rom, CARTRIDGE_SIZE);
    const Epf *epf = &w->assets->epf;
    u32 crc = crc32(0, w->ent->exeData, (uInt)w->ent->exeDataSize);
    if (w->assets->haveEpf) crc = crc32(crc, epf->data, (uInt)epf->size);
    return crc;
}

bool save_write(World *w, int slot, int behavior) {
    if (!w->loaded || w->drawPending || practice_index(w->game.level) < 0 || w->fbW > 4096 || w->fbH > 2160)
        return false;
    size_t n = world_snapshot(w, NULL, false);
    if (!n || n > LIMIT - sizeof(Header)) return false;
    SaveSource cart = save_source(w->assets);
    char *path = filename(cart, slot), *temp = NULL;
    if (!path || SDL_asprintf(&temp, "%s.tmp", path) < 0) {
        SDL_free(path);
        return false;
    }
    Header *h = xcalloc(1, sizeof *h + n);
    *h = (Header){0x31534f41,
                  FORMAT,
                  layout(),
                  (u32)n,
                  cart,
                  data_crc(w),
                  w->game.character,
                  w->game.level,
                  world_player(w)->score,
                  w->fbW,
                  w->fbH,
                  w->difficulty,
                  behavior,
                  0};
    world_snapshot(w, (u8 *)(h + 1), false);
    h->checksum = crc32(0, (const u8 *)h, (uInt)(sizeof *h + n));
    bool ok = SDL_SaveFile(temp, h, sizeof *h + n) && SDL_RenamePath(temp, path);
    if (!ok) SDL_RemovePath(temp);
    free(h);
    SDL_free(temp);
    SDL_free(path);
    return ok;
}

static bool consistent(const World *w, const SaveInfo *s) {
    if (!w->loaded || w->game.level != s->level || w->game.character != s->hero ||
        w->difficulty != s->difficulty || w->fbW != s->width || w->fbH != s->height || w->drawPending ||
        (unsigned)w->game.numMemo > GAME_MEMO_MAX || (unsigned)w->game.oly.stage > 11 ||
        w->sim.numSen != w->lvEnt.numSen ||
        (unsigned)w->game.language > (rom_only(w->assets) ? 3u : 5u))
        return false;
    for (int k = 0; k < DRAW_LISTS; k++)
        if ((unsigned)w->draw.n[k] > DRAW_MAX) return false;
    for (int k = 0; k < ENT_SLOTS; k++) {
        const Entity *e = &w->sim.e[k];
        if (e->type == -1) continue;
        if (e->type < -1 || e->type >= w->ent->numTypes || e->partner >= ENT_SLOTS ||
            e->sen >= w->sim.numSen) {
            logw("Unexpected entity %d partner %d sen %d of %d", e->type, e->partner, e->sen, w->sim.numSen);
            return false;
        }
    }
    for (int k = 0; k < w->lv.numPats; k++) {
        const PatAnim *pat = &w->lv.pats[k];
        if ((unsigned)pat->numFrames > 8 || (unsigned)pat->count > (unsigned)w->lv.numAtoms4) return false;
    }
    return true;
}

/* Validate before replacing the active run. Loading an independent set of
 * tables keeps mutable animation scripts in the active game untouched on error. */
bool save_restore(World *w, int slot, int *behavior) {
    SaveInfo info = {0};
    Header *h = read_slot(save_source(w->assets), slot, &info);
    if (!h || h->dataCRC != data_crc(w) || w->fbW != info.width || w->fbH != info.height) {
        SDL_free(h);
        return false;
    }
    World *next = xcalloc(1, sizeof *next);
    EntityTables *tables = xcalloc(1, sizeof *tables);
    bool ok = entity_tables_load(tables, w->assets) &&
              world_init_as(next, w->assets, w->basePal, tables, level_exe_name(info.level), info.width,
                            info.height, info.difficulty, info.hero) &&
              h->bytes == world_snapshot(next, NULL, false);
    if (ok) {
        world_snapshot(next, (u8 *)(h + 1), true);
        ok = consistent(next, &info);
        if (ok && rom_only(next->assets))
            level_refresh_sprite_palette(&next->lv, &next->dac, next->basePal);
    }
    if (ok) {
        EntityTables *dest = w->ent;
        world_free(w);
        entity_tables_free(dest);
        *dest = *tables;
        *w = *next;
        w->ent = dest;
        w->player.anim.scripts = dest->playerAnim[0];
        w->ast.anim.scripts = dest->playerAnim[1];
        entsim_attach_player(&w->sim, world_player(w), dest, &w->lvEnt, &w->lv);
        w->sim.game = &w->game;
        w->sim.draw = &w->draw;
        w->sim.obe = &w->player;
        w->sim.ast = w->game.level == 4 || world_dual(w) ? &w->ast : NULL;
        *behavior = info.behavior;
    } else {
        world_free(next);
        entity_tables_free(tables);
    }
    free(next);
    free(tables);
    SDL_free(h);
    return ok;
}

#include "view.h"
#include "romrules.h"
#include "dosclock.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool view_load(View *v, const Assets *a, const EntityTables *t) {
    memset(v, 0, sizeof *v);
    for (int i = 0; i < t->numPlayerFiles && i < 64; i++) {
        if(rom_only(a)){
            rom_hero_bank(&v->pBanks[i],a->rom,0,i);
            rom_hero_bank(&v->aBanks[i],a->rom,1,i);
            continue;
        }
        char name[16];
        snprintf(name, sizeof name, "%s", t->playerFiles[i]);
        name[0] = 'O';
        if (!spr_load(&v->pBanks[i], a, name)) memset(&v->pBanks[i], 0, sizeof v->pBanks[i]);
        name[0] = 'A';
        if (!spr_load(&v->aBanks[i], a, name)) memset(&v->aBanks[i], 0, sizeof v->aBanks[i]);
    }
    return hud_load(&v->hud, a);
}

void view_free(View *v) {
    for (int i = 0; i < 64; i++) {
        spr_free(&v->pBanks[i]);
        spr_free(&v->aBanks[i]);
    }
    hud_free(&v->hud);
}

void view_animate(World *w) { level_tick(&w->lv, w->frame); }

/* A sprite slot of the EXE (0x42b860) */
static const SprBank *slot_bank(const View *v, const World *w, u32 slot) {
    slot &= 0x3fffffffu;
    const SprBank *b = NULL;
    if (slot == 0x2d) b = &v->hud.font;
    else if (slot == 0x2e) b = &v->hud.act;
    else if (slot >= 0x96 && slot < 0x96 + 64) b = &v->aBanks[slot - 0x96];
    else if (slot >= ENT_FIRST_BANK && (int)slot - ENT_FIRST_BANK < w->ent->numBanks) b = &w->lvEnt.banks[slot - ENT_FIRST_BANK];
    else if (slot < 64) b = &v->pBanks[slot];
    return b && b->numFrames ? b : NULL;
}

/* FUN_00409d1c for each entry from *from on, up to the first that stands
 * lower than maxY (FUN_0040dcc8) */
static void draw_cmds(const View *v, Framebuffer *fb, const World *w, int list, int *from, int maxY) {
    const DrawLists *d = &w->draw;
    int i = *from;
    if (getenv("AO_DRAWDUMP") && *from == 0 && (u32)atoi(getenv("AO_DRAWDUMP")) == w->frame)
        for (int k = 0; k < d->n[list]; k++)
            fprintf(stderr, "list %d: %d,%d f%d b%x key %d %s\n", list, d->c[list][k].x, d->c[list][k].y, d->c[list][k].frame,
                    d->c[list][k].bank, d->c[list][k].key, slot_bank(v, w, d->c[list][k].bank) ? "" : "NO BANK");
    for (; i < d->n[list]; i++) {
        const DrawCmd *c = &d->c[list][i];
        if (c->y > maxY) break;
        const SprBank *b = slot_bank(v, w, c->bank);
        if (!b) continue;
        int frame = c->frame;
        if (rom_only(w->assets) && (c->bank & 0xffff) == 51 && (unsigned)frame < 5) {
            /* The PAL game updates one shared coin tile every eight frames.
             * Drive it from level time so late spawns and rewinds stay in sync. */
            uint64_t palFrames = (uint64_t)w->levelTick * DOS_PIT_DIVISOR * 2 * 50007 /
                                 (3ULL * DOS_PIT_HZ * 1000);
            frame = (int)(palFrames / 8 % 5);
        }
        spr_draw(fb, b, frame, c->x - w->camX, c->y - w->camY, (c->bank & 0x40000000u) != 0,
                 (c->bank & 0x80000000u) != 0);
    }
    *from = i;
}

/* 0x42c534 as FUN_0040cfd6 sets it: where list 1 goes in front of the front tiles */
static int sprite_depth(const World *w) {
    int lv = w->game.level, d = w->lvEnt.depth;
    if (lv == 5) d = w->camX >= 0x1770 ? 0x70 : 0x50;
    if (lv == 3) d = 0x70;
    if (lv == 0x13) d = w->camX >= 0x1f40 ? 0xd0 : 0xc0;
    return d;
}

void view_render(View *v, Framebuffer *fb, World *w, const ViewLayers *f, bool play, int difficulty) {
    const Level *lv = &w->lv;
    int camX = w->camX, camY = w->camY;
    fb_clear(fb, 0);
    bool sprites = play && f->showEntities;
    int pos = 0;
    int bgY = camY + w->camBobY; /* (FUN_0040d1f4) */
    if (f->showBg) render_parallax_layer(fb, lv, &lv->bg, true, camX, bgY, 0);
    if (sprites) draw_cmds(v, fb, w, 2, &pos, 1 << 30);
    if (f->showFg) render_parallax_layer(fb, lv, &lv->fg, false, camX, bgY, f->fgAboveMap ? -1 : 0);
    if (f->showMap) render_map_layer(fb, lv, camX, camY, 0);
    pos = 0;
    if (sprites) draw_cmds(v, fb, w, 1, &pos, sprite_depth(w));
    else if (f->showEntities) entities_draw_static(fb, &w->lvEnt, w->ent, camX, camY, 0, difficulty);
    if (f->showFg && !f->fgAboveMap) render_parallax_layer(fb, lv, &lv->fg, false, camX, bgY, 1);
    if (f->showMap) render_map_layer(fb, lv, camX, camY, 1);
    if (sprites) {
        draw_cmds(v, fb, w, 1, &pos, 0xfa0);
        pos = 0;
        draw_cmds(v, fb, w, 0, &pos, 1 << 30);
    } else if (f->showEntities) {
        entities_draw_static(fb, &w->lvEnt, w->ent, camX, camY, 1, difficulty);
    }
    if (f->showBg) render_parallax_layer(fb, lv, &lv->bg, true, camX, bgY, 1);
    if (sprites) hud_draw(fb, &v->hud, w);
}

static void put32(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

bool fb_save_bmp(const Framebuffer *fb, const u8 pal[768], const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    int stride = (fb->w * 3 + 3) & ~3;
    u8 h[54] = {'B', 'M'};
    put32(h + 2, 54u + (u32)stride * (u32)fb->h);
    put32(h + 10, 54);
    put32(h + 14, 40);
    put32(h + 18, (u32)fb->w);
    put32(h + 22, (u32)fb->h);
    h[26] = 1;
    h[28] = 24;
    fwrite(h, 1, sizeof h, f);
    u8 *row = xcalloc((size_t)stride, 1);
    for (int y = fb->h - 1; y >= 0; y--) {
        for (int x = 0; x < fb->w; x++) {
            const u8 *c = pal + fb->px[(size_t)y * fb->w + x] * 3;
            row[x * 3] = c[2];
            row[x * 3 + 1] = c[1];
            row[x * 3 + 2] = c[0];
        }
        fwrite(row, 1, (size_t)stride, f);
    }
    free(row);
    return fclose(f) == 0;
}

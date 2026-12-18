#include "drawlist.h"

#include <string.h>

void draw_clear(DrawLists *d) { memset(d->n, 0, sizeof d->n); }

static int list_index(int list) {
    list &= 3;
    return list == 3 ? 2 : list;
}

static void insert(DrawLists *d, int l, int pos, const DrawCmd *c) {
    if (d->n[l] >= DRAW_MAX) return;
    memmove(&d->c[l][pos + 1], &d->c[l][pos], (size_t)(d->n[l] - pos) * sizeof *c);
    d->c[l][pos] = *c;
    d->n[l]++;
}

void draw_add(DrawLists *d, int list, int x, int y, int frame, u32 bank) {
    int l = list_index(list);
    int key = y;
    u32 lo = bank & 0xffff;
    if (lo == 0x34 || lo == 0x61) { /* the Romans' bodies go just in front of their legs */
        key++;
        if (frame > 6) key += 0xa;
    }
    if (bank == 0x41) key--;
    if ((bank & 0xbfffffffu) == 0x6d) key += 0x64;
    if (bank == 0x50) key -= 0x1e;
    /* the entries already in the list are compared by their stored key,
     * which got none of these nudges; only bank 0x34's are redone */
    int pos = d->n[l];
    for (int i = 0; i < d->n[l]; i++) {
        const DrawCmd *o = &d->c[l][i];
        int k = o->key;
        if ((o->bank & 0xffff) == 0x34) {
            k++;
            if ((i16)o->frame > 6) k += 0xa;
        }
        if (key <= k) {
            pos = i;
            break;
        }
    }
    DrawCmd c = {x, y, frame, bank, bank == 0x41 ? y - 1 : y};
    insert(d, l, pos, &c);
}

void draw_add_key(DrawLists *d, int list, int x, int y, int frame, u32 bank, int key) {
    int l = list_index(list);
    int pos = d->n[l];
    for (int i = 0; i < d->n[l]; i++)
        if (key <= d->c[l][i].key) {
            pos = i;
            break;
        }
    DrawCmd c = {x, y, frame, bank, key};
    insert(d, l, pos, &c);
}

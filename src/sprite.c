#include "sprite.h"

bool spr_load(SprBank *b, const Assets *a, const char *name) {
    memset(b, 0, sizeof *b);
    snprintf(b->name, sizeof b->name, "%s", name);
    b->data = assets_read(a, name, &b->size);
    if (!b->data || b->size < 2) {
        spr_free(b);
        return false;
    }
    b->numFrames = rd16le(b->data);
    if (2 + (size_t)b->numFrames * 8 > b->size) {
        logw("%s: frame table truncated", name);
        spr_free(b);
        return false;
    }
    b->frames = xcalloc((size_t)b->numFrames ? (size_t)b->numFrames : 1, sizeof(SprFrame));
    for (int i = 0; i < b->numFrames; i++) {
        const u8 *p = b->data + 2 + i * 8;
        b->frames[i].offset = rd32le(p);
        b->frames[i].w = rd16le(p + 4);
        b->frames[i].h = rd16le(p + 6);
    }
    return true;
}

void spr_free(SprBank *b) {
    free(b->data);
    free(b->frames);
    memset(b, 0, sizeof *b);
}

int spr_validate(const SprBank *b, char *why, size_t whyLen) {
    if (b->indexed) return 0;
    int bad = 0;
    if (why && whyLen) why[0] = 0;
    for (int f = 0; f < b->numFrames; f++) {
        const SprFrame *fr = &b->frames[f];
        size_t pos = fr->offset;
        bool ok = pos < b->size;
        for (int y = 0; ok && y < fr->h; y++) {
            int x = 0;
            for (;;) {
                if (pos >= b->size) { ok = false; break; }
                i8 op = (i8)b->data[pos++];
                if (op == 0) break;
                if (op < 0) x += -op;
                else {
                    x += op;
                    pos += (size_t)op;
                }
                if (x > fr->w) { ok = false; break; }
            }
        }
        if (!ok) {
            if (bad == 0 && why) snprintf(why, whyLen, "frame %d (%dx%d @%u)", f, fr->w, fr->h, fr->offset);
            bad++;
        }
    }
    return bad;
}

void spr_draw(Framebuffer *fb, const SprBank *b, int f, int x, int y, bool hflip, bool vflip) {
    if (f < 0 || f >= b->numFrames) return;
    const SprFrame *fr = &b->frames[f];
    int x0 = x - (fr->w >> 1);
    int y0 = y - fr->h;
    size_t pos = fr->offset;
    if (b->indexed) {
        if(pos+(size_t)fr->w*fr->h>b->size)return;
        for(int row=0;row<fr->h;row++){
            int dy=y0+(vflip?fr->h-1-row:row);
            if((unsigned)dy>=(unsigned)fb->h)continue;
            for(int col=0;col<fr->w;col++){
                int dx=x0+(hflip?fr->w-1-col:col);
                u8 c=b->data[pos+(size_t)row*fr->w+col];
                if(c && (unsigned)dx<(unsigned)fb->w)fb->px[dy*fb->w+dx]=c;
            }
        }
        return;
    }
    for (int row = 0; row < fr->h; row++) {
        int dy = y0 + (vflip ? fr->h - 1 - row : row);
        int col = 0;
        for (;;) {
            if (pos >= b->size) return;
            i8 op = (i8)b->data[pos++];
            if (op == 0) break;
            if (op < 0) {
                col += -op;
                continue;
            }
            for (int k = 0; k < op; k++, col++) {
                if (pos >= b->size) return;
                u8 c = b->data[pos++];
                int dx = x0 + (hflip ? fr->w - 1 - col : col);
                if (dy >= 0 && dy < fb->h && dx >= 0 && dx < fb->w) fb->px[(size_t)dy * fb->w + dx] = c;
            }
        }
    }
}

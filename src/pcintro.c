#include "pcintro.h"

/* PC forest sequence (4172ea). Only the opening owns these banks.
 * Draw from screen time so skipping and dropped frames never advance
 * the campaign, its random sequence or the player's input. */
enum { BUSH, BOAR, BOAR_TURN, ROMAN, O_RUN, O_WALK, O_HIT, A_RUN, A_WALK, A_HIT, COUNT };
struct PcChase {
    SprBank bank[COUNT];
};

void pc_chase_init(Screens *s) {
    static const char *const names[COUNT] = {"BUSHY1.SPR", "BOAR1.SPR",  "BOAR2.SPR",   "ROMANS1.SPR",
                                             "ORUN.SPR",   "OWALK.SPR",  "OPUNCHG.SPR", "ARUN.SPR",
                                             "AWALK.SPR",  "APUNCHG.SPR"};
    s->chase = xcalloc(1, sizeof *s->chase);
    for (int i = 0; i < COUNT; i++)
        if (!spr_load(&s->chase->bank[i], s->assets, names[i])) logw("missing %s", names[i]);
}

void pc_chase_free(Screens *s) {
    if (!s->chase) return;
    for (int i = 0; i < COUNT; i++)
        spr_free(&s->chase->bank[i]);
    free(s->chase);
    s->chase = NULL;
}

static void actor(Screens *s, int bank, int frame, int x, int y, bool flip) {
    spr_draw(&s->page, &s->chase->bank[bank], frame, x, y, flip, false);
}

/* Entities 172-174 and player actions 10/11. The boar signals each
 * crossing, then the Roman turns around when Obelix gets within reach.
 * Cue boundaries approximate the handoffs on the 60 Hz screen clock. */
void pc_chase_draw(Screens *s) {
    int t = (int)s->age;
    const int ground = 180;
    static const int peek[] = {1, 2, 3, 2, 4, 2, 1};
    int blink = t % 130;
    if (t < 2308)
        actor(s, BUSH, blink < 60 ? 0 : peek[(blink - 60) / 10], 160, 100, false);
    else if (t < 2368)
        actor(s, BUSH, 5 + (t - 2308) / 15, 160, 100, false);
    else
        actor(s, BUSH, 8, 160 + t - 2368, 100 - ((t >> 2) & 2), false);

    if (t < 256)
        actor(s, BOAR, t / 5 % 6, -128 + 2 * t, ground, false);
    else if (t < 487)
        actor(s, O_RUN, (t - 256) / 9 % 8, -128 + (t - 256) * 5 / 2, ground, false);
    else if (t < 711) {
        int x = 384 - (t - 487) * 2;
        actor(s, BOAR, t / 5 % 6, x, x / 4, true);
    } else if (t < 892) {
        int d = t > 851 ? t - 851 : 0;
        int x = 448 - (t - 711) * 5 / 2 + d * (d + 1) / 32;
        actor(s, O_RUN, (t - 711) / 9 % 8, x, ground, true);
    } else if (t < 1140)
        spr_draw(&s->page, &s->banks[15], 0, 49, ground, true, false);
    else if (t < 1188) {
        int d = t - 1140;
        int x = 49 + (d < 20 ? d * (d + 1) / 16 : d * 5 / 2 - 24);
        actor(s, O_RUN, d / 9 % 8, x, ground, false);
    } else if (t < 1223)
        actor(s, O_HIT, (t - 1188) / 5, 145 + t - 1188, ground, false);
    else if (t < 1427)
        actor(s, O_WALK, (t - 1223) / 9 % 8, 180 + t - 1223, ground, false);

    if (t >= 1012 && t < 1203)
        actor(s, ROMAN, 20 + t / 5 % 3, 208 + abs(t - 1188), ground, t >= 1188);
    else if (t >= 1203 && t < 1250)
        actor(s, ROMAN, 7, 223 + (t - 1203) * 2, ground - (t - 1203) * 4, true);

    if (t >= 1427 && t < 1547) {
        int dy = exe_i32(s->tables, 0x43bb20 + ((t - 1427) / 4 % 4) * 4);
        actor(s, BOAR_TURN, 7, 16, 48 + dy, false);
    } else if (t >= 1547 && t < 1757) {
        int x = 256 - abs(t - 1667) * 2;
        actor(s, BOAR, t / 5 % 6, x, 48 + (t - 1547) / 2, t >= 1667);
    } else if (t >= 1757 && t < 1797)
        actor(s, BOAR_TURN, 6, 76 + 2 * (t - 1757), 153 - (t - 1757) * 4, true);

    if (t >= 1667 && t < 1747)
        actor(s, A_RUN, (t - 1667) / 9 % 8, -128 + (t - 1667) * 5 / 2, ground, false);
    else if (t >= 1747 && t < 1772)
        actor(s, A_HIT, (t - 1747) / 5, 72, ground, false);
    else if (t >= 1772 && t < 2092)
        spr_draw(&s->page, &s->banks[16], 0, 72, ground, true, false);
    else if (t >= 2092 && t < 2228)
        actor(s, A_WALK, (t - 2092) / 6 % 10, 72 - (t - 2092), ground, true);
    if (t >= 1780 && t < 2228) actor(s, O_WALK, (t - 1780) / 9 % 8, 384 - (t - 1780), ground, true);

    const SprBank *tree = &s->chase->bank[BOAR_TURN];
    if (tree->numFrames > 8) actor(s, BOAR_TURN, 8, tree->frames[8].w / 2, 32 + tree->frames[8].h, false);
}

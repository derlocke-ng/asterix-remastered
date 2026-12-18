#include "pcintro.h"
#include "dosclock.h"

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

/* Time in DOS timer interrupts, relative to the first boar run. The score
 * starts before the forest fades up. Coordinates are sprite feet in the
 * 320x200 page, measured against the DOS opening. */
static void bush(Screens *s, int t) {
    static const int peek[] = {1, 2, 3, 2, 4, 2, 1, 2};
    if (t < 2307)
        actor(s, BUSH, 0, 168, 108, false);
    else if (t < 2387)
        actor(s, BUSH, peek[(t - 2307) / 10], 168, 108, false);
    else if (t < 2439)
        actor(s, BUSH, 5 + (t - 2387 + 8) / 15, 168, 108, false);
    else {
        int x = 168 + t - 2439;
        actor(s, BUSH, 8, x, 108 - (((x - 8) >> 2) & 2), false);
    }
}

static void first_pass(Screens *s, int t) {
    const int ground = 188;
    if (t < 256)
        actor(s, BOAR, (t + 1) / 5 % 6, 2 * t - 118, ground, false);
    else if (t < 487)
        actor(s, O_RUN, (t - 254) / 9 % 8, -118 + (t - 256) * 5 / 2, ground, false);
    else if (t < 711) {
        int x = 1366 - 2 * t;
        actor(s, BOAR, t / 5 % 6, x, 84 + (x - 8) / 4, true);
    } else if (t < 891) {
        int d = t > 850 ? t - 850 : 0;
        int x = 2232 - t * 5 / 2 + d * (d + 1) / 32;
        actor(s, O_RUN, (t - 688) / 9 % 8, x, ground, true);
    } else if (t < 1138) {
        static const int blink[] = {1, 2, 1};
        int frame = t >= 1091 && t < 1121 ? blink[(t - 1091) / 10] : 0;
        spr_draw(&s->page, &s->banks[15], frame, 58, ground, true, false);
    } else if (t < 1186) {
        int d = t - 1138;
        int x = 58 + (d < 20 ? d * (d + 1) / 16 : d * 5 / 2 - 24);
        actor(s, O_RUN, (d + 1) / 9 % 8, x, ground, false);
    } else if (t < 1222)
        actor(s, O_HIT, (t - 1185) / 6, t - 1031, ground, false);
    else
        actor(s, O_WALK, (t - 1221) / 9 % 8, t - 1030, ground, false);

    if (t >= 1010 && t < 1201)
        actor(s, ROMAN, 20 + (t - 1010) / 5 % 3, 216 + abs(t - 1186), ground, t < 1186);
    else if (t >= 1201 && t < 1250)
        actor(s, ROMAN, 7, 231 + (t - 1201) * 2, ground - (t - 1201) * 4, false);
}

static void second_pass(Screens *s, int t) {
    const int ground = 188;
    if (t < 1543) {
        int dy = exe_i32(s->tables, 0x43bb20 + ((t - 1423) / 4 % 4) * 4);
        actor(s, BOAR_TURN, 7, 24, 90 + dy, false);
    } else if (t < 1751) {
        int x = 264 - abs(t - 1663) * 2;
        actor(s, BOAR, (t - 1542) / 5 % 6, x, 94 + (t - 1543) / 2, t >= 1663);
    } else if (t < 1805)
        actor(s, BOAR_TURN, 6, 80 + 2 * (t - 1751), 207 - 4 * (t - 1751), true);

    if (t < 1663) return;
    if (t < 1743)
        actor(s, A_RUN, (t - 1663) / 9 % 8, -120 + (t - 1663) * 5 / 2, ground, false);
    else if (t < 1768)
        actor(s, A_HIT, (t - 1743) / 5, 80, ground, false);
    else if (t < 2114)
        spr_draw(&s->page, &s->banks[16], 0, 80, ground, true, false);
    else
        actor(s, A_WALK, (t - 2114) / 6 % 10, 80 - (t - 2114), ground, true);
    if (t >= 1801) actor(s, O_WALK, (t - 1221) / 9 % 8, 2193 - t, ground, true);
}

void pc_chase_draw(Screens *s) {
    int t = (int)dos_interrupts(s->age) - 153;
    bush(s, t);
    if (t >= 0 && t < 1423)
        first_pass(s, t);
    else if (t >= 1423 && t < 2259)
        second_pass(s, t);
    actor(s, BOAR_TURN, 8, 16, 96, false);
}

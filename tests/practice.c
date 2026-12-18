#include "practice.h"
#define CHECK(e)                                                                                             \
    do {                                                                                                     \
        if (!(e)) die("practice.c:%d: %s", __LINE__, #e);                                                    \
    } while (0)

static World w;
static EntityTables tables;
static History history;
static Practice settings;

static uint64_t frame(u16 input) {
    uint64_t sounds = 0;
    do {
        CHECK(!practice_step(&w, &settings, input, NULL));
        sounds |= w.player.sounds | w.ast.sounds;
    } while (w.drawPending);
    history_record(&history, &w);
    return sounds;
}

static void check_restore(void) {
    /* Include scripts, breakables, collision writes, and allocations
     * replaced by a same-room retry. */
    CHECK(practice_start(&w, 24, 1, 1));
    frame(0);
    int x = w.ast.x, lives = w.ast.lives;
    u8 col = w.lv.colMap[0];
    CHECK(w.sim.numSen > 0);
    bool taken = w.sim.spawned[0];
    u16 original = tables.animScripts[0][0];
    w.lv.targets[0].broken = true;
    w.game.vaultBroken = 1;
    w.ast.lives--;
    w.ast.coins = 12;
    w.ast.x += 65536;
    w.sim.spawned[0] = !taken;
    tables.animScripts[0][0]++;
    w.lv.colMap[0] ^= 1;
    CHECK(history_back(&history, &w));
    CHECK(w.ast.x == x && w.ast.lives == lives && w.ast.coins == 0);
    CHECK(w.lv.colMap[0] == col && w.sim.spawned[0] == taken && tables.animScripts[0][0] == original);
    CHECK(!w.lv.targets[0].broken && !w.game.vaultBroken);
    for (int i = 0; i < 3; i++)
        frame(0);
    CHECK(w.game.nextLevel == 24);
    CHECK(world_start_level(&w));
    CHECK(history_back(&history, &w));
    frame(0);
    history_reset(&history);
}

static void check_replay(int hero) {
    CHECK(practice_start(&w, 0, 1, hero));
    Player *p = world_player(&w);
    /* Force the circular buffer to wrap. */
    for (int i = 0; i < 920; i++)
        frame(0);
    CHECK(history.count == HISTORY_COUNT && history.stride > 0);
    CHECK(history_back(&history, &w));
    int start = p->x;
    u32 tick = w.levelTick;
    for (int pass = 0; pass < 2; pass++) {
        CHECK(tick == w.levelTick && p->x == start);
        for (int i = 0; i < 120; i++) {
            uint64_t fx = frame(IN_RIGHT | IN_RUN | (i == 0 ? IN_JUMP : 0) | (i == 12 ? IN_ATTACK : 0));
            if (!i) CHECK(fx & SOUND(hero ? FX_JUMP_A : FX_JUMP_O));
            if (i == 12) CHECK(fx & SOUND(FX_SWING));
        }
        CHECK(p->x > start);
        static World after;
        if (!pass) {
            after = w;
            for (int i = 0; i < 41; i++)
                CHECK(history_back(&history, &w));
            /* The last pop goes one record further back. Recreate
             * the original three stationary frames. */
            for (int i = 0; i < 3; i++)
                frame(0);
        } else {
            CHECK(!memcmp(&after, &w, sizeof w));
        }
    }
    history_reset(&history);
}

static void pal_movement(int hero) {
    for (int hold = 1; hold <= 7; hold++) {
        CHECK(practice_start(&w, 0, 1, hero));
        Player *p = world_player(&w);
        int start = p->y >> 16, apex = start;
        for (int tick = 0; tick < 95; tick++) {
            settings.snes = tick < 14; /* switching profiles in flight cannot change the arc */
            CHECK(!practice_step(&w, &settings, tick < (hold * 181 + 50) / 100 ? IN_JUMP : 0, NULL));
            if ((p->y >> 16) < apex) apex = p->y >> 16;
        }
        CHECK(start - apex == 18 + hold * 5 && (p->y >> 16) == start);
    }
    settings.snes = true;
    CHECK(practice_start(&w, 0, 1, hero));
    Player *p = world_player(&w);
    for (int i = 0; i < 109; i++)
        CHECK(!practice_step(&w, &settings, IN_RUN | IN_RIGHT, NULL));
    int start = p->x >> 16;
    for (int i = 0; i < 70; i++)
        CHECK(!practice_step(&w, &settings, 0, NULL));
    CHECK((p->x >> 16) - start == 46 && p->state == PS_STAND);
    settings.snes = false;
}

int main(int argc, char **argv) {
    Assets a;
    BasePalette palette;
    CHECK(argc == 2 && assets_open(&a, argv[1]) && base_palette_load(&palette, &a));
    CHECK(entity_tables_load(&tables, &a));
    CHECK(world_init(&w, &a, &palette, &tables, "VILLAGE", 320, 200, 1));
    for (int hero = 0; hero < 2; hero++) {
        for (int i = 0; i < PRACTICE_COUNT; i++) {
            int lv = practice_levels[i];
            CHECK(practice_index(lv) == i && practice_start(&w, lv, 1, hero));
            CHECK(w.game.level == lv && w.game.character == hero);
            if (lv == 22 || lv == 24)
                CHECK(w.timer > 0 && (world_player(&w)->x >> 16) == (lv == 22 ? 88 : 264));
            frame(0);
            CHECK(history_back(&history, &w));
            CHECK(!history_back(&history, &w));
            history_reset(&history);
        }
        check_replay(hero);
        pal_movement(hero);
    }
    check_restore();
    CHECK(practice_start(&w, 0, 1, 0));
    int timer = w.timer;
    settings.enabled[NO_DAMAGE] = settings.enabled[EXTRA_LIVES] = settings.enabled[STOP_CLOCK] = true;
    w.player.lives = 1;
    w.timer = 1;
    frame(0);
    player_hurt(&w.player, 100, 10, 1);
    CHECK(w.player.immortal && w.player.health == 40 && w.player.lives == 3 && timer > 0 && w.timer == 1);
    CHECK(practice_start(&w, 26, 1, 0));
    settings.enabled[AUTO_RUN] = true;
    for (int i = 0; i < 160; i++)
        frame(0);
    CHECK(w.game.oly.hammerIndex || w.game.oly.hammerPrev[0]);
    history_reset(&history);
    world_free(&w);
    entity_tables_free(&tables);
    assets_close(&a);
    puts("Practice checks passed");
    return 0;
}

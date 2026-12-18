/* Optional headless reference tool only. Build separately against the
 * Snes9x libretro headers and shared library. Never linked to the game. */
#include "libretro.h"
#include "world.h"
#include "practice.h"
#include "romui.h"
#include "disc.h"

static bool rgb565, readScore;
static World *checkHud;
static int differences;
static int points;
static bool environment(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) {
        enum retro_pixel_format fmt = *(enum retro_pixel_format *)data;
        rgb565 = fmt == RETRO_PIXEL_FORMAT_RGB565;
        return rgb565 || fmt == RETRO_PIXEL_FORMAT_0RGB1555;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_CAN_DUPE) {
        *(bool *)data = false;
        return true;
    }
    return false;
}

static unsigned buttons, frame;
static char output[1024];

static void video(const void *src, unsigned w, unsigned h, size_t pitch) {
    if (!src) return;
    if (checkHud) {
        if (w != 256 || h < 40) die("Unexpected PAL video size");
        Framebuffer hud;
        fb_init(&hud, 256, 224);
        fb_clear(&hud, 0);
        rom_hud(&hud, checkHud);
        int pixels = 0, mismatches = 0;
        for (int y = 8; y < 40; y++) {
            const u16 *row = (const u16 *)((const u8 *)src + y * pitch);
            for (int x = 0; x < 256; x++) {
                int index = hud.px[y * 256 + x];
                if (!index) continue;
                pixels++;
                const u8 *rgb = checkHud->lv.palette + 3 * index;
                int r = row[x] >> (rgb565 ? 11 : 10) & 31;
                int g = row[x] >> (rgb565 ? 6 : 5) & 31;
                if (r != rgb[0] >> 3 || g != rgb[1] >> 3 || (row[x] & 31) != rgb[2] >> 3) mismatches++;
            }
        }
        printf("Opening HUD: %d foreground pixels, %d mismatches\n", pixels, mismatches);
        if (pixels != (checkHud->game.character ? 1168 : 1216) || mismatches) differences++;
        fb_free(&hud);
        checkHud = NULL;
    }
    if (readScore && w == 256 && h >= 16) {
        /* Only the opening crate test. Count gold pixels in the hundreds
         * digit of the unscaled PAL score display (zero vs one). */
        int gold = 0;
        for (int y = 8; y < 16; y++) {
            const u16 *row = (const u16 *)((const u8 *)src + y * pitch);
            for (int x = 64; x < 72; x++) {
                int r = (row[x] >> (rgb565 ? 11 : 10)) & 31;
                int g = (row[x] >> 5) & (rgb565 ? 63 : 31);
                if (r == 31 && g >= (rgb565 ? 56 : 28) && (row[x] & 31) == 3) gold++;
            }
        }
        points = gold == 5 ? 100 : gold == 11 ? 0 : -1;
    }
    if (!output[0]) return;
    FILE *f = fopen(output, "wb");
    if (!f) {
        perror(output);
        exit(1);
    }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (unsigned y = 0; y < h; y++) {
        const uint16_t *row = (const uint16_t *)((const uint8_t *)src + y * pitch);
        for (unsigned x = 0; x < w; x++) {
            unsigned pixel = row[x], green = rgb565 ? 63 : 31;
            fputc(((pixel >> (rgb565 ? 11 : 10)) & 31) * 255 / 31, f);
            fputc(((pixel >> 5) & green) * 255 / green, f);
            fputc((pixel & 31) * 255 / 31, f);
        }
    }
    if (fclose(f)) {
        perror(output);
        exit(1);
    }
    printf("Frame %u  %s\n", frame, output);
    output[0] = 0;
}

static void poll(void) {}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port || device != RETRO_DEVICE_JOYPAD || index || id >= 16) return 0;
    return (buttons >> id) & 1;
}
static void sound(int16_t l, int16_t r) {
    (void)l;
    (void)r;
}
static size_t batch(const int16_t *samples, size_t n) {
    (void)samples;
    return n;
}

/* Compare at the same landmarks, since the PAL and DOS clocks differ.
 * Save states belong only to this external reference harness. */
static void compare(const char *rom, const char *pc, int hero, bool pal) {
    static EntityTables tables;
    static World w;
    Assets data;
    BasePalette palette;
    if (!assets_open_game(&data, rom, !strcmp(pc, "-") ? NULL : pc) || !data.rom ||
        !base_palette_load(&palette, &data) || !entity_tables_load(&tables, &data))
        die("Unable to load native comparison game");
    size_t size = retro_serialize_size();
    void *state = xmalloc(size);
    if (!size || !retro_serialize(state, size) || retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) < 0x20000)
        die("Missing save state or WRAM support");
    int addr = hero ? 0x45 : 0x71;
    const u8 *ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if (rd16le(ram + addr) != 57 || rd16le(ram + addr + 2) != 240) die("Wrong Village start");
    printf("Native profile %s. ", pal ? "SNES" : "DOS");
    printf("%s. Jump height in pixels, then first crate score.\n", hero ? "Asterix" : "Obelix");
    /* Sweep both sides of the two crates, including the gap. */
    static const int trials[] = {0,   141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151,
                                 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163,
                                 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175,
                                 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186};
    for (size_t t = 0; t < sizeof trials / sizeof *trials; t++) {
        if (!retro_unserialize(state, size)) die("Cannot rewind Village");
        if (!world_init_as(&w, &data, &palette, &tables, "VILLAGE", 320, 200, 1, hero)) die("Village failed");
        Player *p = world_player(&w);
        p->snes = pal;
        ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if (pal && !t && rom_only(&data)) checkHud = &w;
        buttons = 0x82; /* Right + Y */
        for (int i = 0; i < trials[t]; i++)
            retro_run();
        int sx = rd16le(ram + addr), sy = rd16le(ram + addr + 2);
        for (int i = 0; i < 500 && (p->x >> 16) < sx; i++)
            world_step(&w, IN_RUN | IN_RIGHT, NULL);
        int nx = p->x >> 16, ny = p->y >> 16;
        int sm = sy, nm = ny;
        buttons = t ? 0x183 : 1;
        readScore = t != 0;
        for (int i = 0; i < (t ? 13 : 60); i++) {
            retro_run();
            int y = rd16le(ram + addr + 2);
            if (y < sm) sm = y;
        }
        readScore = false;
        for (int i = 0; i < (t ? 24 : 90); i++) {
            world_step(&w, IN_JUMP | (t ? IN_RUN | IN_RIGHT | IN_ATTACK : 0), NULL);
            if ((p->y >> 16) < nm) nm = p->y >> 16;
        }
        if (pal && (t ? p->score != points : sy - sm != ny - nm)) differences++;
        if (!t)
            printf("Standing jump: SNES %d, native %d\n", sy - sm, ny - nm);
        else {
            if (points < 0) die("Unexpected score display at %d", trials[t]);
            printf("Run %d PAL frames: SNES x=%d score=%d, native x=%d score=%d%s\n", trials[t], sx, points,
                   nx, p->score, p->score == points ? "" : "   DIFFERENCE");
        }
        world_free(&w);
    }
    /* Use the same stretch of level ground, free of pickups and scenery.
     * Hold the directions alone for the braking trial's approach. */
    for (int test = 0; test < 3; test++) {
        if (!retro_unserialize(state, size) ||
            !world_init_as(&w, &data, &palette, &tables, "VILLAGE", 320, 200, 1, hero))
            die("Cannot begin movement trial");
        ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        Player *p = world_player(&w);
        p->snes = pal;
        buttons = 0x82;
        if (test)
            for (int i = 0; i < 60; i++)
                retro_run();
        int sx = rd16le(ram + addr), sy = rd16le(ram + addr + 2);
        for (int i = 0; i < 500 && (p->x >> 16) < sx; i++)
            world_step(&w, IN_RUN | IN_RIGHT, NULL);
        int nx = p->x >> 16, ny = p->y >> 16, sm = sy, nm = ny;
        for (int i = 0; i < 65; i++) {
            buttons = test == 0 ? (i == 0) : test == 1 ? 0x83 : 0;
            retro_run();
            int y = rd16le(ram + addr + 2);
            if (y < sm) sm = y;
        }
        for (int i = 0; i < 118; i++) {
            u16 in = test == 0 ? (i == 0 ? IN_JUMP : 0) : test == 1 ? (IN_RIGHT | IN_RUN | IN_JUMP) : 0;
            world_step(&w, in, NULL);
            if ((p->y >> 16) < nm) nm = p->y >> 16;
        }
        if (pal && (test == 2 ? rd16le(ram + addr) - sx != (p->x >> 16) - nx : sy - sm != ny - nm))
            differences++;
        if (test == 2)
            printf("Coast after release: SNES %d, native %d px\n", rd16le(ram + addr) - sx,
                   (p->x >> 16) - nx);
        else
            printf("%s jump: SNES %d, native %d px\n", test ? "Running" : "One-frame", sy - sm, ny - nm);
        world_free(&w);
    }
    if (!retro_unserialize(state, size)) die("Unable to restore the initial Village state");
    if (pal) {
        if (!world_init_as(&w, &data, &palette, &tables, "VILLAGE", 320, 200, 1, hero))
            die("Cannot begin timer trial");
        world_player(&w)->snes = true;
        ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        int start = ram[0x1077], raw = rd16le(ram + 0x1075);
        buttons = 0;
        for (int n = 1; n <= 5; n++) {
            for (int j = 0; j < 200; j++)
                retro_run();
            /* Sample at equal elapsed time, within one native tick. */
            while (w.levelTick < (u32)((36152 * n + 99) / 100))
                world_step(&w, 0, NULL);
            int display = world_timer_display(&w);
            printf("After %d PAL frames: SNES %d, native %d\n", n * 200, ram[0x1077], display);
            if (start != 50 || raw - rd16le(ram + 0x1075) != 200 * n || start - ram[0x1077] != n ||
                display != start - n)
                differences++;
        }
        world_free(&w);
        if (!retro_unserialize(state, size)) die("Cannot restore after timer trial");
    }
    free(state);
    entity_tables_free(&tables);
    assets_close(&data);
}

/* Development only. Restore the character menu, set the European cartridge's
 * starting stage in WRAM and let the normal loader populate VRAM and the APU.
 * Capture several points since map transitions vary between stages. */
static void sweep(const char *hero) {
    size_t size = retro_serialize_size();
    void *state = xmalloc(size);
    if (!size || !retro_serialize(state, size) || retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) < 0x20000)
        die("Missing save state or WRAM support");
    for (int i = 0; i < PRACTICE_COUNT; i++) {
        if (!retro_unserialize(state, size)) die("Cannot restore character selection");
        u8 *ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if (!ram || ram[0x1183] != 1) die("Unexpected starting stage");
        int level = practice_levels[i], stage = level + (level <= 20 ? 1 : 2);
        ram[0x1183] = stage;
        for (int t = 0; t <= 1250; t++) {
            buttons = t < 4 ? 8 : 0; /* Start */
            if (t > 370) {
                int q = t - 371;
                buttons = (q % 320 < 300 ? 128 : 0) | 2; /* Right + Y */
                if (q % 83 < 14) buttons |= 256;
                if (q % 88 < 33) buttons |= 1;
                if ((level == 12 || (level >= 25 && level <= 27)) && q % 10 >= 5) buttons &= ~2u;
                if ((level == 1 || level == 21 || level == 23 || level == 24 || level == 14 ||
                     level == 17) && q % 140 < 90)
                    buttons |= 32;
            }
            if (t == 400 || t == 600 || t == 900 || t == 1100)
                snprintf(output, sizeof output, "%s-%02d-%04d.ppm", hero, level, t);
            frame++;
            retro_run();
            if (output[0]) die("No reference video for level %d", level);
            /* The stadium selector goes straight to the first race. */
            if (t == 300 && rd16le(ram + 0x1097) != (level == 12 ? 27 : stage))
                die("Wrong stage for %s level %d", hero, level);
        }
    }
    printf("%s reached %d PAL stage selections\n", hero, PRACTICE_COUNT);
    free(state);
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 4) {
        fprintf(stderr, "usage: snescheck ROM [PC|- asterix|obelix] < buttons.txt\n");
        return 2;
    }
    ZipMember cart;
    if (cartridge_read(argv[1], &cart) != CART_OBELIX)
        die("Expected Asterix & Obelix (cartridge title OBELIX)");
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_input_poll(poll);
    retro_set_input_state(input);
    retro_set_audio_sample(sound);
    retro_set_audio_sample_batch(batch);
    retro_init();
    struct retro_game_info game = {argv[1], cart.data, cart.size, NULL};
    if (!retro_load_game(&game)) die("Unable to load cartridge");
    retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    struct retro_system_av_info info;
    retro_get_system_av_info(&info);
    printf("SNES %.3f Hz\n", info.timing.fps);

    /* Each line holds one combination for N frames. Optional third field
     * names the PPM capture at the end of the interval. */
    const char *pad = "BYsSudlrAXLR";
    char line[1200], keys[32], path[1024];
    while (fgets(line, sizeof line, stdin)) {
        if (!strncmp(line, "@stages", 7)) {
            if (argc != 4 || (strcmp(argv[3], "asterix") && strcmp(argv[3], "obelix"))) return 2;
            sweep(argv[3]);
            break;
        }
        if (!strncmp(line, "@village", 8)) {
            if (argc == 4) {
                if (strcmp(argv[3], "asterix") && strcmp(argv[3], "obelix")) return 2;
                compare(argv[1], argv[2], !strcmp(argv[3], "asterix"), false);
                compare(argv[1], argv[2], !strcmp(argv[3], "asterix"), true);
                break;
            }
            continue;
        }
        if (line[0] == '#' || line[0] == '\n') continue;
        unsigned n;
        int fields = sscanf(line, "%u %31s %1023s", &n, keys, path);
        if (fields < 2 || !n || n > 100000) return 2;
        buttons = 0;
        for (const char *k = keys; *k; k++) {
            if (*k == '-') continue;
            const char *pos = strchr(pad, *k);
            if (!pos) {
                fprintf(stderr, "Unknown key %c\n", *k);
                return 2;
            }
            buttons |= 1u << (pos - pad);
        }
        while (n--) {
            if (n == 0 && fields == 3) strcpy(output, path);
            frame++;
            retro_run();
        }
        if (output[0]) {
            fprintf(stderr, "No video at frame %u\n", frame);
            return 1;
        }
    }
    retro_unload_game();
    retro_deinit();
    free(cart.data);
    if (differences) fprintf(stderr, "%d PAL differences\n", differences);
    return differences ? 1 : 0;
}

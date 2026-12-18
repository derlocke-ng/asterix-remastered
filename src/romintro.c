#include "romintro.h"
#include "romrules.h"
#include "romui.h"
#include "cartridge.h"

/* Standalone European cartridge presentation. Decode each static layer
 * once. The scene clock runs at 60 Hz and the cartridge cues at 50 Hz. */
enum { WORD_O, WORD_A, AMP, DOG, BOAR, BUSH, BUTTERFLY, WALK, RUN, AST_RUN, SKID, ROMAN, HIT, PORTRAITS, BANKS };
typedef struct RomIntro {
    SprBank bank[BANKS];
    Blob font, tally, letters;
    LbmImage still[5];
    const u8 *story[4];
    int lines[4];
} RomIntro;

static void colours(u8 *palette, int first, const u8 *src, int count) {
    for (int i = 0; i < count; i++) {
        unsigned v = rd16le(src + i * 2);
        for (int k = 0; k < 3; k++) {
            int c = (v >> (5 * k)) & 31;
            palette[(first + i) * 3 + k] = (c << 3) | (c >> 2);
        }
    }
}

static void tile(Framebuffer *f, const Blob *b, int id, int x, int y, int bits, int base) {
    size_t off = (id & 1023) * 8 * bits;
    if (off + 8 * bits > b->size) return;
    const u8 *t = b->data + off;
    for (int row = 0; row < 8; row++) {
        if ((unsigned)(row + y) >= (unsigned)f->h) continue;
        int v = (id & 0x8000) ? 7 - row : row;
        for (int col = 0; col < 8; col++) {
            if ((unsigned)(col + x) >= (unsigned)f->w) continue;
            int u = (id & 0x4000) ? 7 - col : col;
            unsigned p = bits == 4 ? rom_pixel(t, u, v)
                                   : ((t[2 * v] >> (7 - u)) & 1) | (((t[2 * v + 1] >> (7 - u)) & 1) << 1);
            if (p) f->px[(row + y) * f->w + x + col] = base + p;
        }
    }
}

/* The foreground standard is an independent layer on the scrolling map.
 * Each row uses consecutive tiles, sharing the edge and pole tips. */
static void standard(Framebuffer *f, const Blob *tiles) {
    static const u8 rows[][2] = {{27, 1},  {25, 5}, {25, 6},  {24, 7}, {22, 9}, {22, 10}, {22, 10},
                                 {22, 10}, {22, 7}, {21, 10}, {22, 9}, {22, 7}, {21, 7},  {19, 6},
                                 {19, 5},  {19, 5}, {18, 5},  {18, 4}, {17, 4}, {17, 3},  {17, 2}};
    int id = 0x18e;
    for (int i = 0; i < 21; i++) {
        for (int j = 0; j < rows[i][1]; j++) {
            int x = rows[i][0] + j + (i == 4 && j >= 2);
            tile(f, tiles, id++, x * 8, (i + 3) * 8 - 13, 4, 64);
        }
    }
    static const int tips[][3] = {{26, 3, 0x192},  {30, 4, 0x4192},  {24, 5, 0x192},  {24, 7, 0x8192},
                                  {21, 11, 0x192}, {29, 11, 0x4192}, {23, 19, 0x1ef}, {22, 20, 0x1ef}};
    for (int i = 0; i < 8; i++)
        tile(f, tiles, tips[i][2], tips[i][0] * 8, tips[i][1] * 8 - 13, 4, 64);
}

/* The border is a mirrored layer over the password map. Shorten its
 * straight sides by two rows for the 200-line menu canvas. */
static void password_frame(Framebuffer *f, const Blob *tiles, const u8 *rom) {
    static const int edge[][3] = {{0, 0, 403}, {0, 0, 405}, {406, 407, 405},
                                 {406, 408, 409}, {406, 410, 411}, {406, 410, 0}};
    for (int i = 0; i < 4; i++) {
        int flags = i << 14;
        for (int y = 0; y < 12; y++) {
            for (int x = 1; x < 16; x++) {
                int id = x < 4 ? edge[y < 5 ? y : 5][x - 1] : y == 0 ? 404 : 0;
                if (id) tile(f, tiles, id | flags, (i & 1 ? 31 - x : x) * 8,
                             4 + (i & 2 ? 23 - y : y) * 8, 4, 48);
            }
        }
    }
    static const u8 heading[2][8] = {{60, 1, 65, 65, 73, 28, 63, 7}, {81, 30, 87, 87, 95, 58, 85, 36}};
    Blob font = cartridge_resource(rom, 0x12eada, 0);
    for (int y = 0; y < 2; y++)
        for (int x = 0; x < 16; x++)
            tile(f, &font, heading[y][x / 2] + x % 2, 64 + 8 * x, 28 + y * 8, 4, 112);
    free(font.data);
}

static void load_still(Screens *s, Screen screen) {
    static const unsigned maps[] = {0x16e451, 0x172a47, 0x177e1f, 0x14e420, 0x144502};
    static const unsigned graphics[] = {0x160000, 0x12b808, 0x159bcd, 0x4b8df, 0x7300f};
    int i = screen == PASSWORD_ENTRY ? 4 : screen - ROM_LEGAL, bits = i ? 4 : 2;
    const u8 *rom = s->assets->rom;
    LbmImage *image = &s->opening->still[i];
    Framebuffer f;
    fb_init(&f, 256, 200);
    fb_clear(&f, 0);
    Blob map = cartridge_resource(rom, maps[i], 0);
    Blob tiles = cartridge_resource(rom, graphics[i], 0);
    for (int j = 0; j < 32 * 28 && (size_t)(2 * j + 2) <= map.size; j++) {
        int id = rd16le(map.data + 2 * j), y = j / 32 * 8;
        /* Remove blank margins to fit a 200-line page without resampling
         * either the legal text or the four framed flags. */
        int shift = i == 4 ? (y < 112 ? 4 : 20) : i ? 13 : y >= 176 ? 18 : y >= 88 ? 10 : 1;
        tile(&f, &tiles, id, j % 32 * 8, y - shift, bits, ((id >> 10) & 7) << bits);
    }
    u8 *p = image->cmap;
    if (i == 0)
        colours(p, 0, rom + 0x17ce57, 16);
    else if (i == 4) {
        colours(p, 48, rom + 0x17cd25, 16);
        colours(p, 64, rom + 0x17cd03, 16);
        colours(p, 112, rom + 0x17cdad, 16);
        password_frame(&f, &tiles, rom);
        colours(p, 144, rom + 0x17cf89, 16);
        colours(p, 8, rom + 0x17cd8b, 4);
    } else if (i == 3) {
        for (int k = 0; k < 5; k++)
            colours(p, 48 + 16 * k, rom + 0x179145 + 33 * k, 16);
        colours(p, 0, rom + 0x17cd8b, 4);
        standard(&f, &tiles);
    } else {
        colours(p, 32, rom + (i == 1 ? 0x17ccbf : 0x17cce1), 16);
        memset(p, i == 1 ? 255 : 49, 3);
        if (i == 2) colours(p, 176, rom + 0x17def1, 16);
    }
    image->width = 256;
    image->height = 200;
    image->pixels = f.px;
    free(map.data);
    free(tiles.data);
}

void rom_intro_init(Screens *s) {
    const u8 *rom = s->assets->rom;
    RomIntro *a = s->opening = xcalloc(1, sizeof *a);
    a->font = cartridge_resource(rom, 0x16a682, 0);
    a->tally = cartridge_resource(rom, 0x13130c, 0);
    a->letters = cartridge_resource(rom, 0x12d710, 0);
    for (int i = 0; i < 4; i++) {
        load_still(s, ROM_LEGAL + i);
        size_t start = rd16le(rom + 0x3ef0 + i * 4) & 32767;
        a->story[i] = rom + start;
        for (size_t j = start; j < start + 2048 && rom[j] != 255; j++)
            if (!rom[j]) a->lines[i]++;
    }
    static const u8 objects[] = {128, 129, 130, 155, 64, 55, 65};
    static const u8 palette[] = {176, 192, 208, 176, 176, 192, 208};
    for (int i = WORD_O; i <= BUTTERFLY; i++)
        rom_scene_bank(&a->bank[i], rom, objects[i], palette[i]);
    rom_hero_bank(&a->bank[WALK], rom, 0, 1);
    rom_hero_bank(&a->bank[RUN], rom, 0, 2);
    rom_hero_bank(&a->bank[AST_RUN], rom, 1, 2);
    rom_hero_bank(&a->bank[SKID], rom, 0, 10);
    rom_scene_bank(&a->bank[ROMAN], rom, 112, 224);
    rom_scene_bank(&a->bank[HIT], rom, 126, 240);
    rom_scene_bank(&a->bank[PORTRAITS], rom, 121, 144);
    load_still(s, PASSWORD_ENTRY);
}

void rom_intro_free(Screens *s) {
    RomIntro *a = s->opening;
    if (!a) return;
    for (int i = 0; i < BANKS; i++)
        spr_free(&a->bank[i]);
    for (int i = 0; i < 5; i++)
        lbm_free(&a->still[i]);
    free(a->font.data);
    free(a->tally.data);
    free(a->letters.data);
    free(a);
    s->opening = NULL;
}

static void actor(Screens *s, int bank, int frame, int x, int y, bool flip) {
    const SprBank *b = &s->opening->bank[bank];
    spr_draw(&s->page, b, frame, 32 + x, y, flip, false);
}

static void idle(Screens *s, int hero, int frame, int x, int y) {
    const SprBank *b = &s->banks[15 + hero];
    if (b->numFrames) spr_draw(&s->page, b, frame % b->numFrames, x, y, hero == 1, false);
}

static void logo(Screens *s, int offset, int age) {
    const u8 *rom = s->assets->rom;
    colours(s->palette, 176, rom + 0x17cf45, 16);
    colours(s->palette, 192, rom + 0x17df35, 16);
    colours(s->palette, 208, rom + 0x17df57, 16);
    actor(s, WORD_A, 0, offset ? 139 : 128, 24 + offset, false);
    actor(s, AMP, 0, 128, 35 + offset, false);
    static const int x[] = {60, 96, 130, 157, 168, 196};
    for (int i = 0; i < 6; i++) {
        int t = age - i * 4;
        if (t < 0) continue;
        int lift = t < 18 ? (18 - t) * (18 - t) / 4 : t < 30 ? (t - 18) * (30 - t) / 5 : 0;
        actor(s, WORD_O, i, x[i], 70 + offset - (i == 2) - lift, false);
    }
}

static void lettering(Screens *s, int cx, int y, const u8 *text, int len, int base) {
    static const char glyphs[] = " !123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:/?-%&#";
    for (int j = 0; j < len; j++) {
        int c = text[j], id = 0;
        const char *g = strchr(glyphs, c == '0' ? 'O' : c);
        if (g) id = (int)(g - glyphs);
        if (c == '@') id = 41 | 0xc000;
        if (c == '(') id = 1 | 0xc000;
        if (c == 39) id = 38 | 0x8000;
        tile(&s->page, &s->opening->font, id, cx - 4 * len + 8 * j, y, 2, base);
    }
}

int rom_story_ticks(const Screens *s) {
    /* The language strings end with empty rows to let the text scroll off. */
    return s->opening ? (s->opening->lines[s->language] * 8 + 40) * 24 / 5 : 1;
}

static void story(Screens *s) {
    const u8 *text = s->opening->story[s->language], *end = text + 2048;
    int y = 199 - (int)s->age * 5 / 24;
    while (text < end && *text != 255 && y < 200) {
        const u8 *line = text;
        while (text < end && *text && *text != 255)
            text++;
        if (y > -8) lettering(s, 160, y, line, (int)(text - line), 0);
        if (text == end || *text == 255) break;
        text++;
        y += 8;
    }
}

/* Coordinates in the 256-wide forest clearing, with the ground shifted
 * up by 16 pixels for the shorter playfield. */
static void chase(Screens *s, int t) {
    const u8 *rom = s->assets->rom;
    colours(s->palette, 176, rom + 0x17cedf, 16);
    colours(s->palette, 192, rom + 0x17d5e9, 16);
    colours(s->palette, 208, rom + 0x17cf01, 16);
    colours(s->palette, 224, rom + 0x17dd7b, 16);
    colours(s->palette, 240, rom + 0x17cebd, 16);
    int floor = 192;
    if (t < 2020)
        actor(s, BUSH, 0, 119, 106, false);
    else if (t < 2190) {
        int d = t - 2020, h = (d % 24) - 12;
        actor(s, BUSH, d < 12 ? 5 : 6 + (d / 6) % 2, 119 + d, 102 + h * h / 20, false);
    }
    if (t < 350) actor(s, BUTTERFLY, t / 4 % 2, 278 - t * 7 / 8, 151 - t * 3 / 7 + (t % 23) / 4, false);
    if (t >= 340 && t < 480) actor(s, BOAR, t / 4 % 6, 290 - (t - 340) * 5 / 2, floor, true);
    if (t >= 575 && t < 720) actor(s, RUN, t / 4 % 8, 292 - (t - 575) * 3, floor, true);
    if (t >= 785 && t < 900) actor(s, BOAR, t / 4 % 6, -34 + (t - 785) * 7 / 2, 132, false);
    if (t >= 995 && t < 1095) actor(s, RUN, t / 4 % 8, -31 + (t - 995) * 5 / 2, floor, false);
    if (t >= 1095 && t < 1125) actor(s, SKID, (t - 1095) / 5, 219 - (t - 1095), floor, false);
    if (t >= 1125 && t < 1280) spr_draw(&s->page, &s->banks[15], 0, 221, floor, t >= 1240 && t < 1260, false);
    if (t >= 1200 && t < 1350) actor(s, ROMAN, t / 5 % 8, 286 - (t - 1200), floor, true);
    if (t >= 1280 && t < 1460) actor(s, WALK, t / 4 % 8, 189 + (t - 1280) * 3 / 2, floor, false);
    if (t >= 1330 && t < 1350) actor(s, HIT, 0, 174, 170, false);
    if (t >= 1440 && t < 1560) {
        int d = t - 1440;
        actor(s, BOAR, d > 90 ? 6 : t / 4 % 6, -32 + d * 5 / 2, 97 + d * d / 150, false);
    }
    if (t >= 1520 && t < 1580) actor(s, AST_RUN, t / 4 % 8, -30 + (t - 1520) * 5 / 2, floor, false);
    if (t >= 1580 && t < 1900) {
        int x = t < 1620 ? 120 - (t - 1580) : 80;
        spr_draw(&s->page, &s->banks[16], 0, 32 + x, floor, true, false);
    }
    if (t >= 1710 && t < 1900) actor(s, WALK, t / 4 % 8, 304 - (t - 1710) * 3 / 2, floor, true);
    if (t >= 1900 && t < 1960) {
        int x = 80 - (t - 1900) * 3;
        actor(s, AST_RUN, t / 4 % 8, x, floor, true);
        actor(s, RUN, t / 4 % 8, x + 20, floor, true);
    }
}

static void strip(Screens *s, int x, int row, int first, int n) {
    for (int i = 0; i < n; i++)
        tile(&s->page, &s->opening->tally, first + i, 32 + x + 8 * i, 8 * row - 1, 4, first < 65 ? 32 : 48);
}

/* Each letter starts ten PAL frames after the previous one. These are the
 * observed vertical positions until it comes to rest on scanline 72. */
static void loss(Screens *s, int t) {
    static const i8 bounce[] = {
        -16, -15, -14, -13, -11, -9, -7, -5, -3, 0, 3, 6, 10, 14, 18, 22, 26, 31, 36,
        41, 47, 53, 59, 65, 71, 68, 65, 61, 58, 55, 52, 49, 47, 45, 43, 42, 40, 39,
        38, 38, 37, 37, 37, 37, 37, 38, 39, 40, 42, 44, 46, 48, 50, 53, 56, 59, 63,
        67, 71, 69, 66, 64, 61, 59, 57, 56, 54, 53, 52, 52, 51, 51, 51, 51, 51, 52,
        53, 54, 56, 58, 60, 62, 64, 67, 70, 70, 68, 67, 65, 64, 63, 62, 62, 62, 62,
        62, 63, 64, 65, 66, 67, 69, 71, 71, 70, 69, 69, 69, 69, 69, 70, 70, 71,
    };
    static const u8 over[][2] = {{0, 65}, {1, 78}, {2, 91}, {3, 104}, {4, 136}, {5, 149}, {3, 162}, {6, 175}};
    static const u8 time[][2] = {{7, 68}, {8, 81}, {2, 94}, {3, 107}, {9, 133}, {10, 146}, {11, 159}};
    bool final = s->screen == GAME_OVER;
    const u8 (*letters)[2] = final ? over : time;
    const u8 *rom = s->assets->rom;
    fb_clear(&s->page, 0);
    memset(s->palette, 0, 3);
    colours(s->palette, 32, rom + 0x17cf67, 16);
    colours(s->palette, 48, rom + 0x17c00d, 16);
    for (int i = 0; i < (final ? 8 : 7) && t >= 0; i++, t -= 10) {
        int y = t < (int)sizeof bounce ? bounce[t] : 72;
        int x = 32 + letters[i][1], first = 51 + 4 * letters[i][0];
        for (int k = 0; k < 4; k++)
            tile(&s->page, &s->opening->letters, first + k, x + 8 * (k % 2), y + 8 * (k / 2), 4, 32);
    }
    if (final) {
        strip(s, 72, 18, 81, 5);
        rom_number(&s->page, rom + 0x1439c6, 160, 144, s->score, 6);
    }
}

static int counted(int t, int max) {
    return t < 0 ? 0 : t > max ? max : t;
}

static void tally(Screens *s, int t) {
    const u8 *rom = s->assets->rom;
    bool ast = s->character == 1;
    fb_clear(&s->page, 0);
    memset(s->palette, 0, 3);
    colours(s->palette, 32, rom + 0x17bfec, 16);
    colours(s->palette, 48, rom + 0x17c00d, 16);
    if (ast) {
        strip(s, 88, 2, 1, 10);
        strip(s, 88, 3, 22, 10);
        strip(s, 88, 4, 44, 9);
    } else {
        strip(s, 88, 2, 12, 10);
        tile(&s->page, &s->opening->tally, 0x400c, 200, 15, 4, 32);
        strip(s, 80, 3, 32, 12);
        strip(s, 80, 4, 53, 12);
    }
    strip(s, ast ? 88 : 80, 7, 65, 4);
    strip(s, 128, 7, 69, 2);
    strip(s, ast ? 96 : 88, 9, 75, 2);
    strip(s, 128, 9, 69, 2);
    strip(s, ast ? 96 : 88, 11, 71, 2);
    strip(s, ast ? 96 : 88, 12, 73, 2);
    strip(s, 128, 11, 77, 2);
    strip(s, 128, 12, 79, 2);
    strip(s, 72, 15, 81, 5);
    /* Points and extra lives have already been committed in game_level_ended.
     * Reconstruct the counters in PAL frames, including a 50-coin rollover. */
    int count = (t - 20) / 4;
    int left = s->time - counted(count, s->time);
    int coins = s->coins - s->collected + counted(count - s->time - 3, s->collected);
    int stars = counted(count - s->time - s->collected - 6, s->stars);
    const u8 *digits = rom + 0x1439c6;
    rom_number(&s->page, digits, 176, 56, left, 2);
    rom_number(&s->page, digits, 176, 72, (coins % 50 + 50) % 50, 2);
    rom_number(&s->page, digits, 176, 92, stars, 2);
    rom_number(&s->page, digits, 152, 120, s->score - 50 * left, 6);
    if (s->bonus) {
        char percent[16];
        snprintf(percent, sizeof percent, "%d", s->percent);
        colours(s->palette, 64, rom + 0x17cd8b, 4);
        lettering(s, 156, 143, (const u8 *)percent, (int)strlen(percent), 64);
        strip(s, 124 + (int)strlen(percent) * 4, 18, 94, 2);
    }
    int d = counted((t - 24) * 3 / 2, 84);
    int x = ast ? 288 - d : -26 + d;
    if (d < 84)
        actor(s, ast ? AST_RUN : WALK, t / 4 % 8, x, 193, ast);
    else
        idle(s, ast, t % 240 < 210 ? 0 : t / 5, 32 + x, 193);
}

static void option(Screens *s, int cx, int y, const char *text, bool selected) {
    int len = (int)strlen(text);
    if (selected) {
        lettering(s, cx - 4 * len - 12, y, (const u8 *)"-", 1, 8);
        lettering(s, cx + 4 * len + 12, y, (const u8 *)"-", 1, 8);
    }
    lettering(s, cx, y, (const u8 *)text, len, selected ? 8 : 12);
}

static void title(Screens *s, int t) {
    static const char *const labels[][8] = {
        {"JOUER", "MOT DE PASSE", "FACILE", "MOYEN", "DIFFICILE", "LANGUE", "QUITTER", "CHOISIS TON HEROS"},
        {"START GAME", "PASSWORD", "EASY", "MEDIUM", "HARD", "LANGUAGE", "EXIT", "CHOOSE YOUR HERO"},
        {"SPIEL STARTEN", "PASSWORT", "LEICHT", "MITTEL", "SCHWER", "SPRACHE", "ENDE", "W#HLE DEINEN HELDEN"},
        {"JUGAR", "CLAVE", "FACIL", "MEDIO", "DIFICIL", "IDIOMA", "SALIR", "ELIGE TU HEROE"}};
    const char *const *l = labels[s->language];
    logo(s, 0, s->screen == TITLE ? t : 100);
    colours(s->palette, 8, s->assets->rom + 0x17cd8b, 4);
    memcpy(s->palette + 12 * 3, s->palette + 8 * 3, 12);
    memset(s->palette + 13 * 3, 255, 3);
    if (s->screen == TITLE) {
        const char *options[] = {l[0], l[1], l[2 + s->difficulty], l[5], l[6]};
        for (int i = 0; i < 5; i++)
            option(s, 160, 88 + 19 * i, options[i], i == s->selection);
    } else {
        option(s, 160, 84, l[7], false);
        for (int i = 0; i < 2; i++) {
            int x = 95 + i * 130;
            idle(s, i, t / 9, x, 175);
            option(s, x, 181, i ? "ASTERIX" : "OBELIX", i == s->character);
        }
    }
}

/* Each chapter has two incoming messages and a single souvenir. The
 * final two pages use their own table. Four LoROM pointers per page
 * select the language. 01 separates lines, 02 ends a page. */
static void message(Screens *s) {
    const u8 *rom = s->assets->rom;
    int group = s->chapter / 4;
    int table = s->screen == CAESAR     ? 0x6712
                : s->screen == SOUVENIR ? 0x60e0 + (group - 1) * 20
                                        : 0x520e + group * 36;
    const u8 *lines = rom + (rd16le(rom + table + s->pageNo * 16 + s->language * 4) & 32767);
    const u8 *end = lines + 160;
    lines += 2;
    const LbmImage *image = &s->opening->still[ROM_STORY - ROM_LEGAL];
    memcpy(s->palette, image->cmap, 768);
    fb_clear(&s->page, 0);
    for (int y = 0; y < 200; y++) {
        u8 *row = s->page.px + y * 320;
        memcpy(row + 32, image->pixels + y * 256, 256);
        if (y >= 53 && y <= 146) memset(row + 60, y == 53 || y == 146 ? 1 : 0, 200);
    }
    for (int i = 0; i < 5; i++) {
        const u8 *start = lines;
        while (lines < end && *lines > 2)
            lines++;
        lettering(s, 160, 68 + 14 * i, start, (int)(lines - start), 0);
        if (lines == end || *lines != 1) break;
        lines++;
    }
}

bool rom_intro_draw(Screens *s) {
    if (!s->opening) return false;
    int t = (int)(s->age * 5 / 6);
    bool password = s->screen == PASSWORD_ENTRY || s->screen == PASSWORD_CARD;
    if (password || (s->screen >= ROM_LEGAL && s->screen <= ROM_STORY)) {
        const LbmImage *image = &s->opening->still[password ? 4 : s->screen - ROM_LEGAL];
        memcpy(s->palette, image->cmap, 768);
        fb_clear(&s->page, 0);
        for (int y = 0; y < 200; y++)
            memcpy(s->page.px + y * 320 + 32, image->pixels + y * 256, 256);
        if (password) {
            for (int i = 0; i < 4; i++)
                actor(s, PORTRAITS, s->faces[i], 57 + 48 * i, 132, false);
            if (s->screen == PASSWORD_ENTRY)
                actor(s, PORTRAITS, 6, 57 + 48 * s->slot, 132, false);
            if (s->screen == PASSWORD_CARD) {
                size_t record = 0xec71 + 8 * (s->chapter / 4 - 1);
                const u8 *name = s->assets->rom + rd16le(s->assets->rom + record + 5) + 3;
                int n = 0;
                while (n < 8 && name[n]) n++;
                lettering(s, 160, 159, name, n, 8);
            } else if (s->invalid) lettering(s, 160, 159, (const u8 *)"?", 1, 8);
        }
        if (s->screen == ROM_LEGAL) logo(s, 6, 100);
        if (s->screen == ROM_LANGUAGE)
            actor(s, DOG, t % 90 < 78 ? 0 : 1 + (t / 6) % 2, 96, 28 + s->language * 48, false);
        if (s->screen == ROM_STORY) story(s);
        return true;
    }
    if (s->screen == INTRO || s->screen == SOUVENIR || s->screen == CAESAR) {
        message(s);
        return true;
    }
    if (s->screen == ROM_CHASE) {
        chase(s, t);
        return true;
    }
    if (s->screen == TIME_UP || s->screen == GAME_OVER) {
        loss(s, t);
        return true;
    }
    if (s->screen == TALLY) {
        tally(s, t);
        return true;
    }
    if (s->screen == TITLE || s->screen == CHARACTER) {
        title(s, t);
        return true;
    }
    return false;
}

#include "romrules.h"
#include "world.h"

/* Only mixed sessions opt in, before either player takes a step. Keep
 * the local banks and executable for rendering. The shared action and
 * animation tables are the same ones used for standalone cartridges. */
bool world_crossplay(World *w) {
    EntityTables *t = w->ent;
    if (t->local) return true;
    const Assets *a = w->assets;
    const BasePalette *bp = w->basePal;
    const char *name = level_exe_name(w->lv.exeIndex);
    int width = w->fbW, height = w->fbH, difficulty = w->difficulty, character = w->game.character;
    if (!name) return false;
    EntityTables *local = xmalloc(sizeof *local);
    *local = *t;
    world_free(w);
    memset(t, 0, sizeof *t);
    t->local = local;
    memcpy(t->beePath, local->beePath, sizeof t->beePath);
    if (!rom_rules(t) || !world_init_as(w, a, bp, t, name, width, height, difficulty, character))
        return false;
    world_join(w);
    return true;
}

/* BONUS23 on PC has a second lane. Reassemble the two outside walls
 * from local tiles and repeat the straight descent to the SNES depth. */
static void snow_shaft(Level *lv) {
    Blob map = {xcalloc(16 * 128, 2), 16 * 128 * 2};
    u8 *col = xcalloc(16 * 128, 1);
    for (int y = 0; y < 128; y++) {
        /* The third block has the open sides and lower lip on both
         * edges. The first block has a different right-hand wall. */
        int row = y < 96 ? 32 + y % 16 : y - 16;
        int inset = (y >= 96 && y <= 100) || (y >= 108 && y <= 116);
        for (int x = 0; x < 16; x++) {
            int i = y * 16 + x, src = x < 8 ? x : x + 16;
            u16 tile = level_map_entry(lv, src, row);
            map.data[2 * i] = (u8)tile;
            map.data[2 * i + 1] = (u8)(tile >> 8);
            int edge = x < 8 ? x : 15 - x;
            if (y >= 126)
                col[i] = level_col(lv, src, row);
            else if (y < 96 && y % 16 >= 14)
                col[i] = (edge == 2 || (y % 16 == 14 && edge < 2)) ? 2 : 0;
            else if (y != 106 && y != 107 && edge == inset)
                col[i] = 2;
        }
    }
    free(lv->map.data);
    free(lv->colMap);
    lv->map = map;
    lv->colMap = col;
    lv->colSize = 16 * 128;
    lv->widthBlocks = 1;
    lv->heightBlocks = 8;
    for (int i = 0; i < 8; i++)
        lv->blockTable[i] = (u8)i;
    lv->widthTiles = 16;
    lv->heightTiles = 128;
    lv->widthPx = 256;
    lv->heightPx = 2048;
}

/* Differences remaining after deblocking the PC collision maps. In
 * the narrow rooms keep the original block stride for drawing. */
static void pc_collisions(Level *lv) {
    int id = lv->exeIndex;
    if (id == 36) snow_shaft(lv);
    if ((id == 38 || id == 46 || id == 47) && lv->widthTiles == 32) {
        for (int y = 1; y < lv->heightTiles; y++)
            memmove(lv->colMap + y * 16, lv->colMap + y * 32, 16);
        lv->widthTiles = 16;
        lv->widthPx = 256;
        lv->colSize = 16 * lv->heightTiles;
    }
    if (id == 42 && lv->tet.size > 29) lv->tet.data[29] = (lv->tet.data[29] & 15) | 0xe0;
    static const struct {
        int level, x, y, width, height, tile;
    } fixes[] = {
        {5, 124, 9, 1, 2, 0},     {5, 316, 9, 1, 2, 0},      {7, 48, 20, 1, 1, 0},
        {7, 256, 20, 1, 1, 0},    {14, 176, 9, 25, 1, 0xea}, {14, 240, 9, 1, 1, 0xea},
        {16, 148, 24, 2, 1, 0},   {16, 234, 24, 2, 1, 0},    {21, 38, 39, 1, 1, 0x22},
        {21, 77, 39, 1, 1, 0x22}, {23, 29, 79, 1, 11, 0},    {23, 30, 88, 1, 3, 0},
        {23, 0, 89, 3, 1, 0},     {23, 3, 90, 1, 1, 2},      {23, 28, 90, 1, 1, 2},
        {23, 0, 91, 4, 1, 2},     {23, 28, 91, 2, 1, 2},     {39, 26, 11, 1, 1, 0},
        {39, 15, 12, 1, 1, 0},    {39, 16, 12, 1, 1, 8},     {39, 17, 12, 1, 1, 9},
        {39, 15, 13, 1, 1, 10},   {42, 28, 12, 1, 1, 0xea},  {42, 31, 12, 1, 1, 0xea},
        {42, 57, 12, 1, 1, 0xea}, {42, 60, 12, 1, 1, 0xea},  {43, 28, 5, 1, 1, 0},
        {43, 27, 7, 1, 1, 0},     {43, 19, 8, 1, 1, 0},      {43, 20, 8, 1, 1, 0xec},
        {43, 21, 8, 1, 1, 0xed},  {43, 21, 9, 1, 1, 0},      {43, 23, 9, 1, 1, 0xea},
        {43, 25, 9, 1, 1, 0},     {43, 22, 10, 2, 1, 0},     {43, 26, 11, 2, 1, 0},
        {44, 67, 13, 3, 1, 10},   {47, 14, 3, 1, 1, 6},      {47, 15, 3, 1, 1, 10},
        {47, 14, 6, 1, 1, 8},     {47, 15, 6, 1, 1, 9},      {47, 14, 22, 1, 1, 6},
        {47, 15, 22, 1, 1, 10},   {47, 14, 36, 1, 1, 6},     {47, 15, 36, 1, 1, 10},
        {47, 14, 39, 1, 1, 0xe8}, {47, 15, 39, 1, 1, 0xe9},
    };
    for (int dx = 0; dx <= (id == 43 ? 32 : 0); dx += 32) {
        for (size_t i = 0; i < sizeof fixes / sizeof fixes[0]; i++) {
            if (fixes[i].level != id) continue;
            for (int y = 0; y < fixes[i].height; y++)
                for (int x = 0; x < fixes[i].width; x++)
                    level_col_set(lv, fixes[i].x + dx + x, fixes[i].y + y, (u8)fixes[i].tile);
        }
        if (id == 39 || id == 43)
            for (int i = 0; i < 4; i++)
                level_col_set(lv, dx + (id == 39 ? 23 : 24) + i, 10, (u8)(0x16 + i));
    }
    if (id == 48)
        for (int x = 0; x < 128; x += 16) {
            if (x == 16 || x == 64) continue;
            level_col_set(lv, x, 12, 0);
            level_col_set(lv, x + 15, 12, 0);
        }
}

bool crossplay_level(Level *lv, const Assets *a, const char *name, const BasePalette *base) {
    Assets source = *a;
    if (!rom_only(a)) source.rom = NULL;
    if (!level_load(lv, &source, name, base)) return false;
    if (!source.rom) pc_collisions(lv);
    if (lv->exeIndex == 12 && lv->colSize >= 48 * 16) {
        /* The Games menu uses different sections of the running track. */
        lv->widthPx = 768;
        lv->widthTiles = 48;
        lv->colSize = 48 * 16;
        memset(lv->colMap, 0, 48 * 15);
        memset(lv->colMap + 48 * 15, 10, 48);
    }
    return true;
}

typedef struct {
    SenRecord s;
    int original, priority;
} Spawn;

/* SEN file order differs. Actor order affects slot allocation, the random
 * stream and whether a projectile takes its first step on this tick. */
static int compare_spawn(const void *p, const void *q) {
    const Spawn *a = p, *b = q;
#define CMP(field)                                                                                           \
    if (a->field != b->field) return (int)a->field - (int)b->field
    CMP(priority);
    CMP(s.x);
    CMP(s.y);
    CMP(s.type);
    CMP(s.facing);
    CMP(s.difficulty);
    CMP(s.left);
    CMP(s.right);
    CMP(s.yParam);
    CMP(s.subType);
#undef CMP
    return 0;
}

/* Complete the narrower shaft's coin formations and bird patrols. */
static int shaft_spawns(SenRecord *out) {
    static const int rows[][3] = {{24, 464, 3},  {24, 1488, 3}, {40, 400, 2}, {40, 416, 2},
                                  {72, 1008, 4}, {120, 944, 2}, {120, 960, 2}};
    static const int items[][3] = {{8, 432, 2}, {8, 1456, 0}, {8, 1472, 0}, {24, 944, 2}, {248, 688, 0}};
    static const int birds[][3] = {{53, 1521, 0},  {81, 1040, 1},  {105, 1794, 1},
                                   {111, 1040, 0}, {135, 1794, 0}, {208, 753, 1}};
    int n = 0;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        for (int j = 0; j < rows[i][2]; j++)
            out[n++] = (SenRecord){.type = 68, .x = rows[i][0] + j * 16, .y = rows[i][1]};
    for (size_t i = 0; i < sizeof items / sizeof items[0]; i++)
        out[n++] = (SenRecord){.type = 63, .x = items[i][0], .y = items[i][1], .difficulty = items[i][2]};
    for (size_t i = 0; i < sizeof birds / sizeof birds[0]; i++)
        out[n++] = (SenRecord){
            88, birds[i][0], birds[i][1], birds[i][2], 0, 0, birds[i][0] == 111 ? 392 : 240, 256, 0, 0xffff};
    return n;
}

void crossplay_spawns(LevelEntities *le, int level, bool fromRom) {
    bool shaft = level == 36 && !fromRom;
    int count = le->numSen;
    if (!count) return;
    SenRecord extra[29];
    int add = shaft ? shaft_spawns(extra) : 0;
    Spawn *entries = xcalloc(count + add, sizeof *entries);
    int *index = xcalloc(count, sizeof *index);
    int n = 0;
    for (int i = 0; i < count; i++) {
        SenRecord s = le->sen[i];
        if (shaft && ((s.type == 68 && s.x >= 232) || (s.type == 88 && s.x > 256))) continue;
        entries[n++] = (Spawn){s, i, 0};
    }
    for (int i = 0; i < add; i++)
        entries[n++] = (Spawn){extra[i], -1, 0};
    int first = level == 23 ? 27 : level == 27 ? 52 : (level == 25 || level == 26) ? 51 : -1;
    for (int i = 0; i < n; i++) {
        SenRecord *s = &entries[i].s;
        bool pickup = s->type >= 63 && s->type <= 69;
        entries[i].priority = s->type == first ? 0 : pickup ? 2 : 1;
        if (!pickup) continue;
        int x = s->x ? ((s->x - 1) & ~15) + 8 : 0, y = s->y & ~15;
        if (level == 0 && ((x == 2344 && y == 128) || (x == 2840 && y == 224))) x++;
        *s = (SenRecord){s->type, x,   y, 0,     s->type == 63 ? s->difficulty : 0, x > 120 ? x - 120 : 0,
                         x + 120, 256, 0, 0xffff};
    }
    qsort(entries, n, sizeof *entries, compare_spawn);
    free(le->sen);
    le->sen = xcalloc(n, sizeof *le->sen);
    le->numSen = n;
    for (int i = 0; i < n; i++)
        if (entries[i].original >= 0) index[entries[i].original] = i;
    for (int i = 0; i < n; i++) {
        SenRecord s = entries[i].s;
        if (s.link < count) s.link = (u16)index[s.link];
        le->sen[i] = s;
    }
    free(index);
    free(entries);
}

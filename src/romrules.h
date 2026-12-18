#ifndef AO_ROM_RULES_H
#define AO_ROM_RULES_H
#include "entity.h"
/* HUD colours share the otherwise transparent entries of the seven OBJ
 * palettes, leaving the low interface colours available to overlays. */
static inline u8 rom_hud_index(int v) { return v < 8 ? 128 + v * 16 : v; }
u8 rom_pixel(const u8 *tile, int x, int y);
bool rom_rules(EntityTables *tables);
i32 rom_rule_value(u32 address);
bool rom_hero_bank(SprBank *bank, const u8 *rom, int hero, int action);
bool rom_scene_bank(SprBank *bank, const u8 *rom, int object, int base);
bool rom_object_bank(SprBank *bank, const u8 *rom, int slot);
#endif

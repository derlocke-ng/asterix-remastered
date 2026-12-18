#ifndef AO_ROM_RULES_H
#define AO_ROM_RULES_H
#include "entity.h"
bool rom_rules(EntityTables *tables);
i32 rom_rule_value(u32 address);
bool rom_hero_bank(SprBank *bank, const u8 *rom, int hero, int action);
bool rom_object_bank(SprBank *bank, const u8 *rom, int slot);
#endif

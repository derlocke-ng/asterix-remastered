#ifndef AO_CARTRIDGE_H
#define AO_CARTRIDGE_H
#include "level.h"

/* Supported European LoROM, excluding an optional 512-byte copier header. */
#define CARTRIDGE_SIZE 0x180000u
bool cartridge_standalone_level(Level *level, const u8 *rom);
int cartridge_score(const u8 *rom, int level);
void cartridge_palette(BasePalette *palette, const u8 *rom);
Blob cartridge_resource(const u8 *rom, size_t address, size_t raw);
bool cartridge_level(Level *level, const u8 *rom);
#endif

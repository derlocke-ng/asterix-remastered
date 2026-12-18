#ifndef AO_CARTRIDGE_H
#define AO_CARTRIDGE_H
#include "level.h"

/* Supported European LoROM, excluding an optional 512-byte copier header. */
#define CARTRIDGE_SIZE 0x180000u
bool cartridge_level(Level *level, const u8 *rom);
#endif

#ifndef AO_ROMAUDIO_H
#define AO_ROMAUDIO_H
#include "screens.h"

typedef struct RomAudio RomAudio;
RomAudio *rom_audio_new(const u8 *rom);
void rom_audio_free(RomAudio *audio);
void rom_audio_select(RomAudio *audio, Screen screen, int level);
void rom_audio_trigger(RomAudio *audio, uint64_t sounds);
void rom_audio_render(RomAudio *audio, float *out, int frames, float music, float effects);
#endif

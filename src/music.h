#ifndef AO_MUSIC_H
#define AO_MUSIC_H
#include "assets.h"

#define MIX_RATE 44100
typedef struct Music Music;
Music *music_create(const Assets *assets);
void music_free(Music *m);
bool music_load(Music *m, const u8 *data, size_t size);
void music_render(Music *m, float *stereo, int frames, float volume);
#endif

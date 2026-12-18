#ifndef AO_AUDIO_H
#define AO_AUDIO_H
#include "frontend.h"
#include "screens.h"

typedef struct Audio Audio;
Audio *audio_open(const Assets *assets);
void audio_close(Audio *audio);
void audio_pause(Audio *audio, bool paused);
void audio_trigger(Audio *audio, uint64_t sounds);
void audio_menu(Audio *audio, Screen screen, UiKey action);
void audio_update(Audio *audio, const Preferences *prefs, const Screens *ui, int level);

/* Shared with the offline playback test. */
const char *audio_track(Screen screen, int level);
void audio_mix(Audio *audio, const Preferences *prefs, float *stereo, int frames);
#endif

#include <SDL3/SDL_main.h>
#include "audio.h"
#include "music.h"
#include "practice.h"
#include "romaudio.h"
#include <math.h>

#define CHECK(e) do { if (!(e)) die("romaudio.c:%d: %s", __LINE__, #e); } while (0)
static float pcm[4 * MIX_RATE], other[4 * MIX_RATE];

static float peak(void) {
    float maximum = 0;
    for (size_t i = 0; i < SDL_arraysize(pcm); i++) {
        CHECK(isfinite(pcm[i]) && fabsf(pcm[i]) <= 1.f);
        if (fabsf(pcm[i]) > maximum) maximum = fabsf(pcm[i]);
    }
    return maximum;
}

int main(int argc, char **argv) {
    Assets a;
    CHECK(argc == 2 && assets_open(&a, argv[1]) && rom_only(&a));
    RomAudio *r = rom_audio_new(a.rom);
    CHECK(r);
    const Screen screens[] = {TITLE, CHARACTER, INTRO, CREDITS, GAME_OVER};
    for (size_t i = 0; i < SDL_arraysize(screens); i++) {
        rom_audio_select(r, screens[i], 0);
        rom_audio_render(r, pcm, 2 * MIX_RATE, 1, 0);
        CHECK(peak() > .001f);
    }
    for (int i = 0; i < PRACTICE_COUNT; i++) {
        int level = practice_levels[i];
        rom_audio_select(r, PLAY, level);
        rom_audio_render(r, pcm, 2 * MIX_RATE, 1, 0);
        CHECK(peak() > .001f);
    }
    rom_audio_free(r);

    /* The athletics events use the same PAL score. The scoreboard
     * preceding them has a separate song in that same bank. */
    for (int level = 25; level <= 27; level++) {
        r = rom_audio_new(a.rom);
        CHECK(r);
        rom_audio_select(r, PLAY, level);
        rom_audio_render(r, pcm, 2 * MIX_RATE, 1, 0);
        if (level == 25) memcpy(other, pcm, sizeof other);
        else CHECK(!memcmp(other, pcm, sizeof pcm));
        rom_audio_select(r, PLAY, 12);
        rom_audio_render(r, pcm, 2 * MIX_RATE, 1, 0);
        CHECK(memcmp(other, pcm, sizeof pcm));
        rom_audio_free(r);
    }

    /* A repeated per-frame song request must not restart playback. */
    RomAudio *reference = rom_audio_new(a.rom);
    r = rom_audio_new(a.rom);
    CHECK(r && reference);
    rom_audio_select(reference, PLAY, 0);
    for (int second = 0; second < 120; second += 2) {
        rom_audio_render(reference, other, 2 * MIX_RATE, 1, 0);
        for (int i = 0; i < 2 * MIX_RATE; i += 882) {
            rom_audio_select(r, PLAY, 0);
            rom_audio_render(r, pcm + 2 * i, 882, 1, 0);
        }
        CHECK(peak() > .001f && !memcmp(other, pcm, sizeof pcm));
    }
    rom_audio_free(reference);
    rom_audio_free(r);

    /* Exercise the real SDL path with no PC instruments or sound banks. */
    CHECK(SDL_Init(SDL_INIT_AUDIO));
    Audio *audio = audio_open(&a);
    CHECK(audio);
    Preferences prefs;
    prefs_load(&prefs, true);
    prefs.value[MUSIC_VOLUME] = 0;
    prefs.value[EFFECT_VOLUME] = 5;
    audio_update(audio, &prefs, &(Screens){.screen = PLAY}, 0);
    audio_pause(audio, true);
    const int fx[] = {FX_MENU, FX_NAVIGATE, FX_COIN, FX_STAR, FX_LIFE, FX_FALL, FX_HIT,
                      FX_HURT_A, FX_HURT_O, FX_LAND, FX_SWING, FX_SKID, FX_SAFE, FX_BIRD,
                      FX_THROW, FX_BULL, FX_BONUS, FX_JUMP_A, FX_JUMP_O, FX_PUNCH,
                      FX_CHARGED_PUNCH, FX_START, FX_CHEER, FX_SPLASH, FX_FISH, FX_BEES,
                      FX_DOG, FX_ROLL, FX_BOUNCE, FX_CHISEL, FX_PUSH, FX_WHIP};
    for (size_t i = 0; i < SDL_arraysize(fx); i++) {
        audio_trigger(audio, SOUND(fx[i]));
        audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
        CHECK(peak() > .001f);
        if (fx[i] == FX_LAND || fx[i] == FX_JUMP_A) memcpy(other, pcm, sizeof other);
        if (fx[i] == FX_SKID) CHECK(memcmp(other, pcm, sizeof pcm));
        if (fx[i] == FX_JUMP_O) CHECK(memcmp(other, pcm, sizeof pcm));
    }
    /* The language confirm uses the bark, while the D-pad and generic
     * confirm use the two menu chimes. Check the key routing and decay. */
    audio_menu(audio, ROM_LANGUAGE, UI_DOWN);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .001f);
    memcpy(other, pcm, sizeof other);
    audio_menu(audio, ROM_LANGUAGE, UI_OK);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .1f && memcmp(other, pcm, sizeof other));
    int last = 0;
    for (int i = 0; i < MIX_RATE; i++)
        if (fabsf(pcm[2 * i]) > .002f) last = i;
    CHECK(last > MIX_RATE * 12 / 100 && last < MIX_RATE * 16 / 100);
    memcpy(other, pcm, sizeof other);
    audio_menu(audio, TITLE, UI_OK);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .001f && memcmp(other, pcm, sizeof other));
    prefs.value[EFFECT_VOLUME] = 0;
    audio_trigger(audio, SOUND(FX_HIT) | SOUND(FX_STAR));
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() == 0);
    prefs.value[MUSIC_VOLUME] = 5;
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .001f);
    audio_pause(audio, false);
    audio_close(audio);
    assets_close(&a);
    SDL_Quit();
    printf("ROM audio passed for 5 screens, 44 stage selections and %zu effect triggers\n",
           SDL_arraysize(fx) + 1);
    return 0;
}

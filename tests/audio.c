#include <SDL3/SDL_main.h>
#include "audio.h"
#include "music.h"
#include "dosclock.h"
#include <math.h>

#define CHECK(e)                                                                                             \
    do {                                                                                                     \
        if (!(e)) die("audio.c:%d: %s", __LINE__, #e);                                                       \
    } while (0)
static float pcm[2 * MIX_RATE * 2];
static float peak(void) {
    float maximum = 0;
    for (size_t i = 0; i < SDL_arraysize(pcm); i++) {
        CHECK(isfinite(pcm[i]));
        if (fabsf(pcm[i]) > maximum) maximum = fabsf(pcm[i]);
    }
    return maximum;
}
int main(int argc, char **argv) {
    Assets a;
    CHECK(argc == 2 && assets_open(&a, argv[1]));
    Music *m = music_create(&a);
    CHECK(m);
    static const char *names[] = {"TITLE.MID",  "INTRO1.MID",   "INTRO2.MID",
                                  "BONUS1.MID", "COMPLETE.MID", "BRITANIA.MID"};
    for (int i = 0; i < 24; i++) {
        char name[24];
        if (i < 6)
            strcpy(name, names[i]);
        else
            snprintf(name, sizeof name, "OBELIX%d.MID", i - 5);
        size_t n = 0;
        u8 *data = assets_read(&a, name, &n);
        CHECK(data && !music_load(m, data, n - 1));
        CHECK(music_load(m, data, n));
        memset(pcm, 0, sizeof pcm);
        music_render(m, pcm, 2 * MIX_RATE, 1);
        printf("%s peak %.3f\n", name, peak());
        CHECK(peak() > .001f && peak() < 1.f);
        free(data);
        strcpy(strrchr(name, '.'), ".HMP");
        if (!assets_exists(&a, name)) continue;
        data = assets_read(&a, name, &n);
        CHECK(data && n > 0x308);
        CHECK(!music_load(m, data, 0x307));
        CHECK(!music_load(m, data, rd32le(data + 0x20) - 1));
        CHECK(music_load(m, data, n));
        memset(pcm, 0, sizeof pcm);
        music_render(m, pcm, 2 * MIX_RATE, 1);
        CHECK(peak() > .001f && peak() < 1.f);
        printf("%s peak %.3f\n", name, peak());
        for (int j = 0; j < 2 * MIX_RATE; j++) CHECK(pcm[2 * j] == pcm[2 * j + 1]);
        if (i == 1 || i == 6) {
            /* INTRO1 and the Village end at 5642 and 5447 score ticks.
             * Cross both even and odd boundaries inside a render call. */
            uint64_t irqs = i == 1 ? 2821 : 2724;
            int remaining = (int)(irqs * DOS_PIT_DIVISOR * MIX_RATE / DOS_PIT_HZ) - 2 * MIX_RATE;
            float start[2048];
            memcpy(start, pcm, sizeof start);
            while (remaining > MIX_RATE) {
                music_render(m, pcm, MIX_RATE, 0);
                remaining -= MIX_RATE;
            }
            memset(pcm, 0, sizeof pcm);
            music_render(m, pcm, remaining + 1024, 1);
            CHECK(!memcmp(start, pcm + 2 * remaining, sizeof start));
        }
        if (!i) {
            /* Replay in uneven chunks as SDL does after switching songs. */
            static float ref[SDL_arraysize(pcm)];
            memcpy(ref, pcm, sizeof pcm);
            CHECK(music_load(m, data, n));
            memset(pcm, 0, sizeof pcm);
            for (int j = 0; j < 2 * MIX_RATE; j += 431)
                music_render(m, pcm + 2 * j, SDL_min(431, 2 * MIX_RATE - j), 1);
            CHECK(!memcmp(ref, pcm, sizeof pcm));
        }
        free(data);
    }
    music_free(m);
    CHECK(!strcmp(audio_track(PC_LEGAL, 0), "INTRO1.MID"));
    CHECK(!strcmp(audio_track(PC_STORY, 0), "INTRO1.MID"));
    CHECK(!strcmp(audio_track(PC_CHASE, 0), "INTRO2.MID"));
    CHECK(!strcmp(audio_track(PLAY, 7), "OBELIX3.MID") && !strcmp(audio_track(PLAY, 46), "BONUS1.MID"));
    CHECK(SDL_Init(SDL_INIT_AUDIO));
    Audio *audio = audio_open(&a);
    CHECK(audio);
    Preferences prefs;
    prefs_load(&prefs, true);
    int counts[] = {15, 14, 10};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < counts[i]; j++) {
            audio_trigger(audio, SOUND(i * 16 + j));
            audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
            CHECK(peak() > .001f && peak() <= 1.f);
        }
    audio_pause(audio, true);
    Screens ui = {.screen = PC_STORY, .openingDuration = 3572, .age = 3541};
    audio_update(audio, &prefs, &ui, 0);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .001f);
    ui.age++;
    audio_update(audio, &prefs, &ui, 0);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() == 0);
    audio_update(audio, &prefs, &(Screens){.screen = TITLE}, 0);
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .001f);
    prefs.value[MUSIC_VOLUME] = 0;
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() == 0);
    audio_trigger(audio, SOUND(FX_JUMP_A) | SOUND(FX_SWING));
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() > .01f);
    prefs.value[EFFECT_VOLUME] = 0;
    audio_trigger(audio, SOUND(FX_HIT));
    audio_mix(audio, &prefs, pcm, 2 * MIX_RATE);
    CHECK(peak() == 0);
    audio_pause(audio, false);
    audio_close(audio);
    assets_close(&a);
    SDL_Quit();
    puts("Audio checks passed");
    return 0;
}

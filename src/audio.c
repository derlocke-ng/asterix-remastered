#include "audio.h"
#include "music.h"
#include "romaudio.h"

typedef struct {
    const u8 *data;
    size_t size, cursor;
} Sample;

struct Audio {
    SDL_AudioStream *stream;
    const Assets *assets;
    const char *song;
    bool songGap;
    Music *music;
    RomAudio *cart;
    u8 *bank[3];
    Sample sample[48];
};

/* 408513 and 4086aa. Each sample extends up to the next offset.
 * The last offset is followed by four bytes of metadata. */
static bool load_samples(Audio *a, int bank) {
    char name[16];
    snprintf(name, sizeof name, "SAMPLES%d.DAT", bank + 1);
    size_t len;
    u8 *d = a->bank[bank] = assets_read(a->assets, name, &len);
    if (!d || len < 10) return false;
    int count = rd16le(d);
    if (count < 1 || count > 16 || len < 10u + 4u * count || rd32le(d + 2) < 10u + 4u * count) return false;
    for (int i = 0; i < count; i++) {
        size_t start = rd32le(d + 2 + 4 * i), end = rd32le(d + 6 + 4 * i);
        if (start >= end || end > len) return false;
        a->sample[16 * bank + i] = (Sample){d + start, end - start, (end - start) * 4};
    }
    return true;
}

Audio *audio_open(const Assets *assets) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        logw("Audio: %s", SDL_GetError());
        return NULL;
    }
    SDL_AudioSpec format = {.format = SDL_AUDIO_F32, .freq = MIX_RATE, .channels = 2};
    Audio *a = xcalloc(1, sizeof *a);
    a->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, NULL, NULL);
    if (!a->stream || !SDL_ResumeAudioStreamDevice(a->stream)) {
        logw("Cannot start audio output: %s", SDL_GetError());
        audio_close(a);
        return NULL;
    }
    a->assets = assets;
    if (rom_only(assets)) {
        a->cart = rom_audio_new(assets->rom);
        if (!a->cart) {
            logw("Cannot load cartridge audio banks");
            audio_close(a);
            return NULL;
        }
        return a;
    }
    for (int i = 0; i < 3; i++)
        if (!load_samples(a, i)) logw("Cannot read SAMPLES%d.DAT", i + 1);
    a->music = music_create(assets);
    if (!a->music) logw("Cannot read the PC instrument banks");
    return a;
}

void audio_close(Audio *a) {
    if (!a) return;
    if (a->stream) SDL_DestroyAudioStream(a->stream);
    rom_audio_free(a->cart);
    music_free(a->music);
    for (int i = 0; i < 3; i++)
        free(a->bank[i]);
    free(a);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void audio_pause(Audio *a, bool paused) {
    if (!a) return;
    if (paused)
        SDL_PauseAudioStreamDevice(a->stream);
    else
        SDL_ResumeAudioStreamDevice(a->stream);
}

/* 40ec10 indexes 431a84 by EXE level number. Tracks are shared across
 * several acts and the stadium. Keep the score playing across those exits. */
const char *audio_track(Screen screen, int level) {
    static const char *const tracks[] = {
        "OBELIX1.MID",  "OBELIX2.MID",  "OBELIX4.MID",  "OBELIX5.MID",  "OBELIX7.MID",  "OBELIX4.MID",
        "OBELIX8.MID",  "OBELIX3.MID",  "OBELIX6.MID",  "OBELIX9.MID",  "OBELIX10.MID", "OBELIX11.MID",
        "OBELIX12.MID", "OBELIX13.MID", "OBELIX8.MID",  "OBELIX14.MID", "OBELIX15.MID", "OBELIX9.MID",
        "OBELIX18.MID", "OBELIX11.MID", "OBELIX16.MID", "OBELIX3.MID",  "OBELIX4.MID",  "OBELIX6.MID",
        "OBELIX6.MID",  "OBELIX12.MID", "OBELIX12.MID", "OBELIX12.MID", "OBELIX12.MID"};
    switch (screen) {
    case PC_LEGAL:
    case PC_PUBLISHER:
    case PC_LANGUAGE:
    case PC_STORY: return "INTRO1.MID";
    case PC_CHASE: return "INTRO2.MID";
    case TITLE:
    case PASSWORD_ENTRY:
    case CHARACTER: return "TITLE.MID";
    case CAESAR:
    case THE_END:
    case SOUVENIR:
    case CREDITS: return "COMPLETE.MID";
    case INTRO: return "BRITANIA.MID";
    case PLAY: return (unsigned)level < SDL_arraysize(tracks) ? tracks[level] : "BONUS1.MID";
    default: return NULL; /* continue current music through the tally */
    }
}

void audio_menu(Audio *audio, Screen screen, UiKey action) {
    if (action == UI_OK)
        audio_trigger(audio, SOUND(screen == ROM_LANGUAGE ? FX_BARK : FX_MENU));
    else if (action != UI_BACK)
        audio_trigger(audio, SOUND(FX_NAVIGATE));
}

void audio_trigger(Audio *a, uint64_t sounds) {
    if (!a) return;
    if (a->cart) {
        rom_audio_trigger(a->cart, sounds);
        return;
    }
    for (int i = 0; sounds && i < 48; i++, sounds >>= 1)
        if (sounds & 1) a->sample[i].cursor = 0;
}

void audio_mix(Audio *a, const Preferences *prefs, float *out, int frames) {
    if (a->cart) {
        rom_audio_render(a->cart, out, frames, prefs->value[MUSIC_VOLUME] * .2f,
                         prefs->value[EFFECT_VOLUME] * .2f);
        return;
    }
    SDL_memset(out, 0, (size_t)frames * 2 * sizeof(float));
    if (!a->songGap) music_render(a->music, out, frames, prefs->value[MUSIC_VOLUME] * .2f);
    float gain = prefs->value[EFFECT_VOLUME] * (.16f / 128);
    for (int i = 0; i < 48; i++) {
        Sample *s = a->sample + i;
        for (int j = 0; j < frames && s->cursor < 4 * s->size; j++, s->cursor++) {
            /* The DAT files store unsigned 8-bit mono at 11025 Hz. */
            size_t k = s->cursor / 4;
            int first = s->data[k], second = k + 1 < s->size ? s->data[k + 1] : 128;
            float v = gain * ((first - 128) + (second - first) * (int)(s->cursor & 3) * .25f);
            out[2 * j] += v;
            out[2 * j + 1] += v;
        }
    }
    for (int i = 0; i < 2 * frames; i++)
        out[i] = SDL_clamp(out[i], -1.f, 1.f);
}

void audio_update(Audio *a, const Preferences *prefs, const Screens *ui, int level) {
    if (!a) return;
    Screen screen = ui->screen;
    /* The DOS driver stops the score half a second before each automatic
     * song change. A manual skip changes the screen immediately. */
    bool gap = (screen == PC_STORY || screen == PC_CHASE) && ui->openingDuration > 0 &&
               (int)ui->age >= ui->openingDuration - 30;
    if (gap != a->songGap) {
        SDL_ClearAudioStream(a->stream);
        a->songGap = gap;
    }
    if (a->cart) rom_audio_select(a->cart, screen, level);
    const char *name = a->cart ? NULL : audio_track(screen, level);
    if (name && a->music && (!a->song || strcmp(name, a->song))) {
        a->song = name;
        size_t size = 0;
        /* Prefer the DOS sequence in the EPF. Windows installs may only
         * have the corresponding Standard MIDI file. */
        char hmp[24];
        SDL_snprintf(hmp, sizeof hmp, "%.*s.HMP", (int)strlen(name) - 4, name);
        u8 *d = assets_read(a->assets, hmp, &size);
        if (!music_load(a->music, d, size)) {
            free(d);
            d = assets_read(a->assets, name, &size);
            if (!music_load(a->music, d, size)) logw("Cannot play %s", name);
        }
        free(d);
    }
    /* A short queue keeps sound close to the visible action. The mixer
     * only runs on this thread, independent of simulation and SDL callbacks. */
    int queued = SDL_GetAudioStreamQueued(a->stream);
    if (queued < 0) return;
    float buf[512 * 2];
    for (int n = queued; n < 4 * (int)sizeof buf; n += sizeof buf) {
        audio_mix(a, prefs, buf, 512);
        if (!SDL_PutAudioStreamData(a->stream, buf, sizeof buf)) break;
    }
}

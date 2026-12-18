/* European cartridge score and effect sequencers. The input consists of
 * instrument records, BRR waveforms and note lists in the game's transfer
 * blocks. No CPU instructions or console state are needed for playback. */
#include "romaudio.h"
#include "cartridge.h"
#include "music.h"
#include "sound.h"
#include <math.h>

enum { INSTRUMENTS = 74, CHANNELS = 8, EFFECTS = 2, SCORE = 0x2000, BANK = 0x3900,
       DIRECTORY = 0x3b00, COMMON_END = 0x6eb5, ECHO = MIX_RATE / 4,
       DSP_RATE = 32040, CLOCK = MIX_RATE * 256 * 64 };

typedef struct {
    float *pcm;
    int count, loop;
} Wave;

typedef struct {
    int pos, length, wait, gate, duration, velocity, instrument, transpose, pitch, slide;
    int left, right, volume, pan, adsr1, adsr2;
    int repeat, pattern, resume, vibrato[3], tremolo[3], age;
    float phase, envelope, timer, modulation;
    bool release, attack, active;
} Voice;

struct RomAudio {
    const u8 *rom;
    u8 data[COMMON_END];
    Wave waves[INSTRUMENTS];
    Voice part[CHANNELS], fx[EFFECTS];
    int descriptor, order, end, transpose, tempo, master, drums, nextFx;
    int echoMask, delay, cursor;
    float feedback, wet[2], echo[ECHO][2];
    int musicClock, effectClock;
};

static size_t offset(const u8 *p) {
    return (rd16le(p) & 0x7fff) | ((p[2] & 127u) << 15);
}

/* Each transfer contains (size, destination, bytes) tuples and a zero
 * terminator. Restrict writes to the region owned by the selected bank. */
static bool transfer(RomAudio *a, size_t address, unsigned first, unsigned limit) {
    Blob b = cartridge_resource(a->rom, address, 0);
    bool ok = false;
    for (size_t i = 0; i + 4 <= b.size;) {
        unsigned n = rd16le(b.data + i), dest = rd16le(b.data + i + 2);
        i += 4;
        if (!n) {
            ok = i > 4;
            break;
        }
        if (n > b.size - i || dest < first || dest + n > limit) break;
        memcpy(a->data + dest, b.data + i, n);
        if (first == SCORE) a->end = dest + n;
        i += n;
    }
    free(b.data);
    return ok;
}

/* Signed 4-bit residuals with two samples of predictor history. Expand
 * the loop once and play it at the pitch requested by each note. */
static bool decode(Wave *wave, const u8 *src, size_t size, size_t loop) {
    if (!size || size > 65535 || loop > size || loop % 9) return false;
    int last = 0, prev = 0;
    wave->pcm = xcalloc(size / 9 * 16 + 1, sizeof(float));
    for (size_t b = 0; b + 9 <= size; b += 9) {
        int header = src[b], shift = header >> 4;
        for (int j = 0; j < 16; j++) {
            int v = (src[b + 1 + j / 2] >> ((j & 1) ? 0 : 4)) & 15;
            if (v >= 8) v -= 16;
            int x = shift <= 12 ? (v * (1 << shift)) >> 1 : (v < 0 ? -2048 : 0);
            switch ((header >> 2) & 3) {
            case 1: x += last + (-last >> 4); break;
            case 2: x += 2 * last + (-3 * last >> 5) - prev + (prev >> 4); break;
            case 3: x += 2 * last + (-13 * last >> 6) - prev + (3 * prev >> 4); break;
            }
            x = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
            prev = last;
            last = (int16_t)(x * 2) >> 1;
            wave->pcm[wave->count++] = last / 16384.f;
        }
        if (header & 1) {
            int start = (int)(loop / 9) * 16;
            wave->loop = (header & 2) && start < wave->count ? start : -1;
            wave->pcm[wave->count] = wave->loop < 0 ? 0 : wave->pcm[start];
            return true;
        }
    }
    return false;
}

RomAudio *rom_audio_new(const u8 *rom) {
    if (!rom) return NULL;
    RomAudio *a = xcalloc(1, sizeof *a);
    a->rom = rom;
    if (!transfer(a, 0x10cb10, 0x500, DIRECTORY) || !transfer(a, 0x70000, DIRECTORY, COMMON_END))
        goto fail;
    for (int i = 0; i < INSTRUMENTS; i++) {
        /* Level-specific samples have their own ROM pointer. The rest
         * are shared by all levels, including the small synthesized waves. */
        size_t p = offset(rom + 0x18215 + i * 4);
        if (p) {
            if (p > CARTRIDGE_SIZE - 4) goto fail;
            unsigned bytes = rd16le(rom + p);
            if (bytes > CARTRIDGE_SIZE - p - 4 ||
                !decode(&a->waves[i], rom + p + 4, bytes, rd16le(rom + p + 2))) goto fail;
        } else {
            const u8 *entry = a->data + DIRECTORY + 4 * i;
            unsigned start = rd16le(entry), loop = rd16le(entry + 2);
            if (start == 0x3c30) continue;
            if (start < 0x3c30 || start >= COMMON_END || loop < start ||
                !decode(&a->waves[i], a->data + start, COMMON_END - start, loop - start)) goto fail;
        }
    }
    return a;
fail:
    rom_audio_free(a);
    return NULL;
}

void rom_audio_free(RomAudio *a) {
    if (!a) return;
    for (int i = 0; i < INSTRUMENTS; i++) free(a->waves[i].pcm);
    free(a);
}

static bool next_section(RomAudio *a) {
    for (int tries = 0; tries < 8; tries++) {
        if (a->order < SCORE || a->order + 2 > a->end) return false;
        int p = rd16le(a->data + a->order);
        a->order += 2;
        if (p == 0xff && a->order + 2 <= a->end) {
            a->order = rd16le(a->data + a->order);
            continue;
        }
        if (p < SCORE || p + 16 > a->end) return false;
        for (int i = 0; i < CHANNELS; i++) {
            Voice *v = &a->part[i];
            v->pos = rd16le(a->data + p + 2 * i);
            v->wait = v->repeat = 0;
            if (!v->pos) v->release = true;
        }
        return true;
    }
    return false;
}

void rom_audio_select(RomAudio *a, Screen screen, int level) {
    int desc, song = 1;
    switch (screen) {
    case PLAY:
        desc = cartridge_score(a->rom, level);
        /* The first entry in both sports banks is silence. */
        /* PAL uses song 2 for the stadium and 3 for all three events. */
        if (desc == 0x93b7) song = level == 12 ? 2 : 3;
        if (desc == 0x9427) song = 3;
        break;
    case ROM_CHASE:
    case TITLE: desc = 0x947b; break;
    case PASSWORD_ENTRY:
    case CHARACTER: desc = 0x947b; song = 2; break;
    case ROM_STORY:
    case INTRO: desc = 0x9497; break;
    case CAESAR:
    case THE_END:
    case SOUVENIR:
    case CREDITS: desc = 0x9385; break;
    case GAME_OVER: desc = 0x9469; break;
    default: return;
    }
    int key = desc * 8 + song;
    if (key == a->descriptor) return;
    a->descriptor = key;
    memset(a->part, 0, sizeof a->part);
    memset(a->echo, 0, sizeof a->echo);
    a->order = a->transpose = a->drums = a->echoMask = a->cursor = a->delay = 0;
    if (!desc || !transfer(a, offset(a->rom + desc), SCORE, BANK)) return;
    for (int i = 0; i < CHANNELS; i++) {
        a->part[i].volume = a->part[i].velocity = 255;
        a->part[i].pan = 10;
    }
    a->tempo = 32;
    a->master = 192;
    a->musicClock = CLOCK;
    a->order = rd16le(a->data + 0x2016 + song * 2);
    if (!next_section(a)) a->order = 0;
}

static void instrument(RomAudio *a, Voice *v, int id) {
    if (id >= INSTRUMENTS) id = 0;
    v->instrument = id;
    v->adsr1 = a->data[BANK + 6 * id + 1];
    v->adsr2 = a->data[BANK + 6 * id + 2];
}

static void note(RomAudio *a, Voice *v, int key, bool fx) {
    if (key == 0xc8) return; /* tied note */
    if (key == 0xc9) {
        v->release = true;
        return;
    }
    if (key >= 0xca) {
        instrument(a, v, key - 0xca + a->drums);
        key = 0xa4;
    }
    int n = (key + v->transpose + (fx ? 0 : a->transpose)) & 127;
    if (n > 83) n = 83;
    int scale = rd16be(a->data + BANK + 6 * v->instrument + 4);
    /* Slightly stretch the outer octaves using the score player's
     * fractional semitone correction. Effects use integral notes. */
    int fine = fx ? 0 : n >= 52 ? n - 52 : n < 19 ? 2 * (n - 19) : 0;
    if (fine < 0 && n) {
        n--;
        fine += 256;
    }
    const u8 *table = a->data + 0xf01 + (n % 12) * 2;
    int base = rd16le(table);
    if (fine > 0) base += ((rd16le(table + 2) - base) * fine) >> 8;
    v->pitch = ((base * 2 >> (6 - n / 12)) * scale) >> 8;
    v->age = 0;
    v->phase = v->timer = v->envelope = 0;
    v->modulation = 1;
    v->attack = true;
    v->release = false;
    v->active = a->waves[v->instrument].count > 0;
}

static bool event(RomAudio *a, Voice *v) {
    static const u8 args[] = {1,1,2,3,0,1,2,1,2,1,1,3,0,1,2,3,1,3,3,0,1,3,0,3,3,3,1};
    for (int steps = 0; steps < 96 && v->pos >= SCORE && v->pos < a->end; steps++) {
        int op = a->data[v->pos++];
        if (!op) {
            if (!v->repeat) return false;
            v->pos = --v->repeat ? v->pattern : v->resume;
        } else if (op < 128) {
            v->length = op;
            if (v->pos < a->end && a->data[v->pos] < 128) {
                int spec = a->data[v->pos++];
                v->duration = a->data[0xf1b + (spec >> 4)];
                v->velocity = a->data[0xf23 + (spec & 15)];
            }
        } else if (op < 0xe0) {
            note(a, v, op, false);
            v->wait = v->length ? v->length : 1;
            v->gate = (v->duration * v->wait >> 8) + 1;
            if (v->pos < a->end && a->data[v->pos] == 0xc8) v->gate = 0;
            return true;
        } else {
            if (op > 0xfa || v->pos + args[op - 0xe0] > a->end) return false;
            const u8 *p = a->data + v->pos;
            v->pos += args[op - 0xe0];
            switch (op) {
            case 0xe0: instrument(a, v, p[0]); break;
            case 0xe1: v->pan = (p[0] & 31) <= 20 ? p[0] & 31 : 10; break;
            case 0xe3:
            case 0xeb:
                for (int j = 0; j < 3; j++) (op == 0xe3 ? v->vibrato : v->tremolo)[j] = p[j];
                break;
            case 0xe4: v->vibrato[2] = 0; break;
            case 0xe5: a->master = p[0]; break;
            case 0xe7: a->tempo = p[0]; break;
            case 0xe9: a->transpose = p[0]; break;
            case 0xea: v->transpose = p[0]; break;
            case 0xec: v->tremolo[2] = 0; break;
            case 0xed: v->volume = p[0]; break;
            case 0xef:
                v->pattern = v->pos = rd16le(p);
                v->repeat = p[2];
                v->resume = (int)(p - a->data) + 3;
                break;
            case 0xf5:
                a->echoMask = p[0];
                a->wet[0] = (int8_t)p[1] / 128.f;
                a->wet[1] = (int8_t)p[2] / 128.f;
                break;
            case 0xf6: a->echoMask = 0; break;
            case 0xf7:
                a->delay = (p[0] & 15) * 16 * MIX_RATE / 1000;
                a->feedback = (int8_t)p[1] / 128.f;
                a->cursor = 0;
                break;
            case 0xfa: a->drums = p[0]; break;
            }
        }
    }
    return false;
}

static float triangle(int age, const int params[3]) {
    if (age < params[0] || !params[2]) return 0;
    int t = ((age - params[0]) * params[1]) & 255;
    return (t < 64 ? t : t < 192 ? 128 - t : t - 256) * params[2] / 16384.f;
}

static void music_tick(RomAudio *a) {
    for (int section = 0; section < 4 && a->order; section++) {
        int i;
        for (i = 0; i < CHANNELS; i++) {
            Voice *v = &a->part[i];
            if (!v->pos) continue;
            if (v->wait <= 1) {
                if (!event(a, v)) break;
            } else {
                v->wait--;
                if (v->gate > 0 && !--v->gate) v->release = true;
            }
            float gain = (a->master * v->velocity * v->volume) / 16777216.f;
            gain *= 1.f - fabsf(triangle(v->age, v->tremolo));
            v->left = (int)(gain * gain * a->data[0xeb8 + v->pan]);
            v->right = (int)(gain * gain * a->data[0xeb8 + 20 - v->pan]);
            v->modulation = 1.f + .058f * triangle(v->age, v->vibrato);
            v->age = (v->age + 1) & 65535;
        }
        if (i == CHANNELS) return;
        if (!next_section(a)) break;
    }
    a->order = 0;
    for (int i = 0; i < CHANNELS; i++) a->part[i].release = true;
}

/* Game events are shared with the PC engine. Values here are cartridge
 * effect numbers, not indexes into the PC sample files. */
void rom_audio_trigger(RomAudio *a, uint64_t sounds) {
    static const u8 cues[] = {
        [FX_MENU] = 0x3b, [FX_BULL] = 0x1f, [FX_BIRD] = 0x2c, [FX_COIN] = 0x14,
        [FX_JUMP_A] = 0x24, [FX_SKID] = 0x26, [FX_THROW] = 0x20, [FX_HURT_A] = 0x0c,
        [FX_FALL] = 0x13, [FX_BONUS] = 0x17, [FX_SAFE] = 0x22, [FX_LIFE] = 0x11,
        [FX_STAR] = 0x10, [FX_JUMP_O] = 0x25, [FX_SWING] = 0x31, [FX_HIT] = 0x16,
        [FX_HURT_O] = 0x0d, [FX_LAND] = 0x32, [FX_NAVIGATE] = 0x3a,
        [FX_BARK] = 0x0e, [FX_PUNCH] = 0x23, [FX_CHARGED_PUNCH] = 0x22,
        [FX_START] = 0x0b, [FX_CHEER] = 0x06, [FX_SPLASH] = 0x2e,
        [FX_FISH] = 0x2f, [FX_BEES] = 0x2b, [FX_DOG] = 0x18, [FX_ROLL] = 0x29,
        [FX_BOUNCE] = 0x30, [FX_CHISEL] = 0x37, [FX_PUSH] = 0x27, [FX_WHIP] = 0x1e
    };
    for (unsigned i = 0; i < sizeof cues && sounds; i++, sounds >>= 1) {
        if (!(sounds & 1) || !cues[i]) continue;
        /* The crowd is a pair of separately panned effects (06 and 07). */
        for (int j = 0; j < (i == FX_CHEER ? 2 : 1); j++) {
            Voice *v = &a->fx[a->nextFx];
            a->nextFx ^= 1;
            *v = (Voice){.pos = rd16le(a->data + 0x13d9 + 2 * (cues[i] + j)), .length = 90,
                         .left = 90, .right = 90};
        }
    }
}

static void effect_tick(RomAudio *a, Voice *v) {
    if (!v->pos) return;
    if (v->wait) {
        v->wait--;
        v->pitch += v->slide;
        if (v->pitch < 0) v->pitch = 0;
        if (v->pitch > 16383) v->pitch = 16383;
        return;
    }
    for (int steps = 0; steps < 32 && v->pos >= 0x1451 && v->pos < 0x1914; steps++) {
        int op = a->data[v->pos++];
        if (op < 128) {
            v->length = op;
        } else if (op < 0xe0) {
            note(a, v, op, true);
            v->wait = v->length;
            return;
        } else {
            const u8 *p = a->data + v->pos;
            switch (op) {
            case 0xe0: instrument(a, v, *p); v->pos++; break;
            case 0xe1: v->left = p[0]; v->right = p[1]; v->pos += 2; break;
            case 0xea: v->transpose = *p; v->pos++; break;
            case 0xf1: v->slide = *p & 128 ? (*p & 127) * 2 : -2 * *p - 1; v->pos++; break;
            case 0xf3: v->slide = 0; break;
            case 0xfa: v->pos++; break;
            case 0xfd: v->adsr1 = p[0]; v->adsr2 = p[1]; v->pos += 2; break;
            default: goto stop; /* fb ends the effect */
            }
        }
    }
stop:
    v->pos = 0;
    v->release = true;
}

/* Approximate the DSP envelope at the mixer's rate. */
static float sample(RomAudio *a, Voice *v) {
    static const unsigned periods[32] = {0,2048,1536,1280,1024,768,640,512,384,320,256,
        192,160,128,96,80,64,48,40,32,24,20,16,12,10,8,6,5,4,3,2,1};
    if (!v->active) return 0;
    Wave *w = &a->waves[v->instrument];
    if (v->phase >= w->count) {
        if (w->loop < 0) {
            v->active = false;
            return 0;
        }
        v->phase = w->loop + fmodf(v->phase - w->count, (float)(w->count - w->loop));
    }
    if (v->release) {
        v->envelope -= 8.f * DSP_RATE / MIX_RATE;
        if (v->envelope <= 0) {
            v->active = false;
            return 0;
        }
    } else {
        int rate = v->attack ? (v->adsr1 & 15) * 2 + 1 :
            (v->envelope > ((v->adsr2 >> 5) + 1) * 256 ? 16 + ((v->adsr1 >> 3) & 14) : v->adsr2 & 31);
        v->timer += (float)DSP_RATE / MIX_RATE;
        if (rate && v->timer >= periods[rate]) {
            v->timer -= periods[rate];
            if (v->attack) {
                v->envelope += rate == 31 ? 1024 : 32;
                if (v->envelope >= 2047) {
                    v->envelope = 2047;
                    v->attack = false;
                }
            } else if (v->envelope > 0) {
                v->envelope -= 1 + ((int)(v->envelope - 1) >> 8);
            }
        }
    }
    int k = (int)v->phase;
    float x = w->pcm[k] + (w->pcm[k + 1] - w->pcm[k]) * (v->phase - k);
    v->phase += v->pitch * v->modulation * ((float)DSP_RATE / (4096.f * MIX_RATE));
    return x * v->envelope / (2048.f * 128.f);
}

void rom_audio_render(RomAudio *a, float *out, int frames, float music, float effects) {
    /* The cartridge timer advances at DSP rate / 64. Each sequencer has its own
     * fractional clock. Muting either mix does not freeze its timeline. */
    for (int j = 0; j < frames; j++) {
        if (a->musicClock >= CLOCK) {
            a->musicClock -= CLOCK;
            if (a->order) music_tick(a);
        }
        if (a->effectClock >= CLOCK) {
            a->effectClock -= CLOCK;
            for (int i = 0; i < EFFECTS; i++) effect_tick(a, &a->fx[i]);
        }
        a->musicClock += DSP_RATE * a->tempo;
        a->effectClock += DSP_RATE * 48;
        float dry[2] = {0}, send[2] = {0}, fx[2] = {0};
        for (int i = 0; i < CHANNELS; i++) {
            Voice *v = &a->part[i];
            float x = sample(a, v);
            dry[0] += x * v->left;
            dry[1] += x * v->right;
            if (a->echoMask & (1 << i)) {
                send[0] += x * v->left;
                send[1] += x * v->right;
            }
        }
        for (int i = 0; i < EFFECTS; i++) {
            Voice *v = &a->fx[i];
            float x = sample(a, v);
            fx[0] += x * v->left;
            fx[1] += x * v->right;
        }
        for (int c = 0; c < 2; c++) {
            float delayed = a->delay ? a->echo[a->cursor][c] : 0;
            a->echo[a->cursor][c] = send[c] + delayed * a->feedback;
            float x = music * (dry[c] * (46.f / 128) + delayed * a->wet[c]) + effects * fx[c] * (46.f / 128);
            *out++ = x < -1 ? -1 : x > 1 ? 1 : x;
        }
        if (++a->cursor >= a->delay) a->cursor = 0;
    }
}

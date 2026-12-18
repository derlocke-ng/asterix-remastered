/* Standard MIDI score player for the PC releases. The DOS AdLib banks
 * supply the instrument parameters. This is a lightweight two-operator
 * synthesizer, with its own envelopes, polyphony and stereo mix. */
#include "music.h"
#include <math.h>

#define VOICES 48
#define TWO_PI 6.28318530718f
typedef struct {
    u32 tick, order, sample, tempo;
    u8 status, a, b;
} Event;

typedef struct {
    u8 program;
    bool pedal;
    float volume, pan, bend, vibrato;
} Channel;

typedef struct {
    float phase, step, attack, decay, sustain, release, gain, env;
    int wave;
    bool rising;
} Operator;

typedef struct {
    int channel, key;
    float gain, feedback, last;
    bool active, released, held, additive;
    Operator mod, carrier;
} Note;

struct Music {
    u8 bank[2][128][30];
    u8 drumPitch[128];
    Event *events;
    size_t count, next;
    u32 sample, length;
    Channel channels[16];
    Note notes[VOICES];
};

static bool read_bank(Music *m, const Assets *a, int bank) {
    size_t len;
    u8 *d = assets_read(a, bank ? "DRUM.BNK" : "MELODIC.BNK", &len);
    bool ok = d && len >= 28 && !memcmp(d + 2, "ADLIB-", 6) && rd16le(d + 10) == 128 && len >= 128 * 30 &&
              rd32le(d + 12) <= len - 128 * 12 && rd32le(d + 16) <= len - 128 * 30;
    if (ok) {
        memcpy(m->bank[bank], d + rd32le(d + 16), 128 * 30);
        if (bank)
            for (int i = 0; i < 128; i++)
                m->drumPitch[i] = d[rd32le(d + 12) + i * 12 + 2] & 127;
    }
    free(d);
    return ok;
}

Music *music_create(const Assets *assets) {
    Music *m = xcalloc(1, sizeof *m);
    if (!read_bank(m, assets, 0) || !read_bank(m, assets, 1)) {
        free(m);
        return NULL;
    }
    return m;
}

void music_free(Music *m) {
    if (!m) return;
    free(m->events);
    free(m);
}

static bool variable(const u8 **p, const u8 *end, u32 *value) {
    *value = 0;
    for (int i = 0; i < 4 && *p < end; i++) {
        unsigned b = *(*p)++;
        *value = *value * 128 + (b & 127);
        if (!(b & 128)) return true;
    }
    return false;
}

static int earlier(const void *left, const void *right) {
    const Event *a = left, *b = right;
    if (a->tick != b->tick) return a->tick < b->tick ? -1 : 1;
    return (int)a->order - (int)b->order;
}

static void rewind_song(Music *m) {
    m->next = m->sample = 0;
    memset(m->notes, 0, sizeof m->notes);
    for (int i = 0; i < 16; i++)
        m->channels[i] = (Channel){.volume = 100.f / 127, .pan = 0.5f, .bend = 1};
}

/* Merge format 1 tracks, retaining simultaneous note-off / note-on order.
 * Convert the tempo map once, with no accumulated rounding per delta. */
bool music_load(Music *m, const u8 *d, size_t size) {
    if (!m) return false;
    free(m->events);
    m->events = NULL;
    m->length = m->count = 0;
    if (!d || size < 14 || size > 256 * 1024 || memcmp(d, "MThd", 4) || rd32be(d + 4) != 6 ||
        rd16be(d + 8) > 1)
        return false;
    int tracks = rd16be(d + 10), ppqn = rd16be(d + 12);
    if (!tracks || tracks > 64 || !ppqn || ppqn >= 32768) return false;
    const u8 *p = d + 14;
    m->events = xcalloc(size / 2 + 1, sizeof(Event));
    for (int i = 0; i < tracks; i++) {
        if (d + size - p < 8 || memcmp(p, "MTrk", 4)) return false;
        size_t len = rd32be(p + 4);
        p += 8;
        if (len > (size_t)(d + size - p)) return false;
        const u8 *end = p + len;
        u32 tick = 0;
        u8 running = 0;
        while (p < end) {
            u32 delta;
            if (!variable(&p, end, &delta) || p == end || delta > UINT32_MAX - tick) return false;
            tick += delta;
            u8 op = *p >= 128 ? *p++ : running;
            Event ev = {.tick = tick, .order = (u32)m->count, .status = op};
            if (op == 255 || op == 240 || op == 247) {
                if (p == end) return false;
                int type = op == 255 ? *p++ : -1;
                u32 n;
                if (!variable(&p, end, &n) || (size_t)(end - p) < n) return false;
                if (type == 0x51 && n == 3) ev.tempo = p[0] * 65536u + rd16be(p + 1);
                p += n;
                if (type != 0x2f && !ev.tempo) continue;
            } else {
                if (op < 128 || op >= 240 || p == end || *p >= 128) return false;
                running = op;
                ev.a = *p++;
                if ((op & 0xe0) != 0xc0) {
                    if (p == end || *p >= 128) return false;
                    ev.b = *p++;
                }
            }
            m->events[m->count++] = ev;
        }
    }
    qsort(m->events, m->count, sizeof(Event), earlier);
    u32 tick = 0, tempo = 500000;
    double samples = 0;
    for (size_t i = 0; i < m->count; i++) {
        Event *e = m->events + i;
        samples += (e->tick - tick) * (double)tempo * MIX_RATE / (1000000.0 * ppqn);
        if (samples > 600.0 * MIX_RATE) return false;
        e->sample = (u32)samples;
        tick = e->tick;
        if (e->tempo) tempo = e->tempo;
    }
    rewind_song(m);
    m->length = (u32)samples;
    return m->length != 0;
}

static Operator instrument(const u8 *p, int wave, float freq) {
    static const float ratios[16] = {.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15};
    /* BNK operator bytes: KSL, multiplier, feedback, AR, SL, sustain
     * enable, DR, RR, level, vibrato, tremolo, scaling, connection. */
    float attack = .002f * exp2f((15 - (p[3] & 15)) * .60f);
    float decay = .004f * exp2f((15 - (p[6] & 15)) * .83f);
    float release = .005f * exp2f((15 - (p[7] & 15)) * .67f);
    return (Operator){.step = freq * TWO_PI / MIX_RATE * ratios[p[1] & 15],
                      .wave = wave & 3,
                      .attack = 1 / (attack * MIX_RATE),
                      .decay = expf(-1 / (MIX_RATE * decay)),
                      .sustain = p[5] ? exp2f(-.5f * (p[4] & 15)) : 0,
                      .release = expf(-1 / (MIX_RATE * release)),
                      .gain = exp2f(-.125f * (p[8] & 63)),
                      .rising = true};
}

static void start_note(Music *m, int channel, int key, int velocity) {
    bool drum = channel == 9;
    const u8 *patch = m->bank[drum][drum ? key : m->channels[channel].program];
    int pitch = drum ? m->drumPitch[key] : key;
    float freq = 440.f * exp2f((pitch - 69) / 12.f);
    Note *v = m->notes;
    for (int j = 0; j < VOICES; j++) {
        Note *n = m->notes + j;
        if (!n->active) {
            v = n;
            break;
        }
        if (n->gain * n->carrier.env < v->gain * v->carrier.env) v = n;
    }
    *v = (Note){.channel = channel,
                .key = key,
                .active = true,
                .gain = velocity / 127.f,
                .mod = instrument(patch + 2, patch[28], freq),
                .carrier = instrument(patch + 15, patch[29], freq),
                .feedback = (patch[4] & 7) * .14f,
                .additive = patch[14] != 0};
}

static void event(Music *m, const Event *e) {
    int ch = e->status & 15, op = e->status >> 4;
    Channel *c = m->channels + ch;
    if (op == 9 && e->b)
        start_note(m, ch, e->a, e->b);
    else if (op == 8 || op == 9) {
        for (int i = 0; i < VOICES; i++) {
            Note *v = m->notes + i;
            if (v->active && v->channel == ch && v->key == e->a && !v->released && !v->held) {
                v->held = c->pedal;
                v->released = !c->pedal;
                break;
            }
        }
    } else if (op == 12)
        c->program = e->a;
    else if (op == 14)
        c->bend = exp2f((e->a + e->b * 128 - 8192) / 49152.f);
    else if (op == 11)
        switch (e->a) {
        case 1: c->vibrato = e->b * .00004f; break;
        case 7: c->volume = e->b / 127.f; break;
        case 10: c->pan = e->b / 127.f; break;
        case 64:
            c->pedal = e->b >= 64;
            if (!c->pedal)
                for (int i = 0; i < VOICES; i++) {
                    Note *v = m->notes + i;
                    if (v->held && v->channel == ch) v->released = true;
                }
            break;
        }
}

static float oscillator(Operator *o, float speed, float offset, bool release) {
    if (release)
        o->env *= o->release;
    else if (o->rising) {
        o->env += o->attack;
        if (o->env >= 1) {
            o->env = 1;
            o->rising = false;
        }
    } else if (o->env > o->sustain)
        o->env *= o->decay;
    o->phase += o->step * speed;
    if (o->phase > TWO_PI) o->phase -= TWO_PI;
    float phase = o->phase + offset;
    float wave = sinf(phase);
    if (o->wave == 1) wave = wave > 0 ? wave : 0;
    if (o->wave == 2) wave = fabsf(wave) - .63662f;
    if (o->wave == 3) wave = cosf(phase) * wave > 0 ? fabsf(wave) : 0;
    return wave * o->env * o->gain;
}

void music_render(Music *m, float *out, int frames, float volume) {
    if (!m || !m->length) return;
    for (int i = 0; i < frames; i++) {
        if (m->sample >= m->length) rewind_song(m);
        while (m->next < m->count && m->events[m->next].sample <= m->sample)
            event(m, &m->events[m->next++]);
        float vibrato = sinf(m->sample * (5.f * TWO_PI / MIX_RATE));
        m->sample++;
        for (int j = 0; j < VOICES; j++) {
            Note *n = m->notes + j;
            if (!n->active) continue;
            Channel *c = m->channels + n->channel;
            float speed = c->bend + c->vibrato * vibrato;
            float mod = oscillator(&n->mod, speed, n->feedback * n->last, n->released);
            n->last = mod;
            float v = oscillator(&n->carrier, speed, n->additive ? 0 : mod * 4, n->released);
            if (n->additive) v += mod;
            if ((n->released || !n->carrier.rising) && n->carrier.env < .0005f) n->active = false;
            v *= volume * .13f * c->volume * n->gain;
            out[2 * i] += v * (1.5f - c->pan);
            out[2 * i + 1] += v * (.5f + c->pan);
        }
    }
}

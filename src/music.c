/* PC HMI and Standard MIDI scores and the disc's AdLib instrument banks. */
#include "music.h"
#include "opal/opal.h"
#include <math.h>

#define VOICES OPAL_CHANNEL_COUNT
typedef struct {
    u32 tick, order, sample, tempo;
    u8 status, a, b;
} Event;

typedef struct {
    u8 program, pan, volume, expression;
    bool pedal, vibrato;
    float bend;
} Channel;

typedef struct {
    const u8 *patch;
    u32 order;
    u8 channel, key, velocity, pitch;
    bool released, held;
} Note;

struct Music {
    u8 bank[2][128][30];
    u8 drumPitch[128];
    Event *events;
    size_t count, next;
    u32 sample, length;
    Channel channels[16];
    Note notes[VOICES];
    Opal chip;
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

/* HMI stores least-significant groups first, with bit 7 on the last
 * group. MIDI sets bit 7 on every group except the last. */
static bool variable(const u8 **p, const u8 *end, u32 *value, bool hmp) {
    *value = 0;
    for (int i = 0; i < 4 && *p < end; i++) {
        unsigned b = *(*p)++;
        if (hmp)
            *value |= (b & 127) << (7 * i);
        else
            *value = *value * 128 + (b & 127);
        if (((b & 128) != 0) == hmp) return true;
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
    opalInit(&m->chip, MIX_RATE);
    opalWriteReg(&m->chip, 0x105, 1); /* OPL3, both banks of two-operator channels */
    memset(m->notes, 0, sizeof m->notes);
    for (int i = 0; i < 16; i++)
        m->channels[i] = (Channel){.volume = 100, .expression = 127, .pan = 64};
}

/* Merge format 1 tracks, retaining simultaneous note-off / note-on order.
 * Convert the tempo map once, with no accumulated rounding per delta. */
bool music_load(Music *m, const u8 *d, size_t size) {
    if (!m) return false;
    free(m->events);
    m->events = NULL;
    m->length = m->count = 0;
    if (!d || size < 14 || size > 256 * 1024) return false;
    bool hmp = !memcmp(d, "HMIMIDIP", 8);
    if (hmp) {
        if (size < 0x308 || rd32le(d + 0x20) > size) return false;
        size = rd32le(d + 0x20); /* EPF entries can also have a trailing channel map. */
        if (size < 0x308) return false;
    } else if (memcmp(d, "MThd", 4) || rd32be(d + 4) != 6 || rd16be(d + 8) > 1)
        return false;
    u32 tracks = hmp ? rd32le(d + 0x30) : rd16be(d + 10);
    /* HMP events are already timed in ticks per second. */
    u32 division = hmp ? rd32le(d + 0x38) : rd16be(d + 12);
    if (!tracks || tracks > 64 || !division || division >= 32768) return false;
    const u8 *p = d + (hmp ? 0x308 : 14);
    m->events = xcalloc(size / 2 + 1, sizeof(Event));
    for (u32 i = 0; i < tracks; i++) {
        if (d + size - p < (hmp ? 12 : 8)) return false;
        size_t len;
        if (hmp) {
            len = rd32le(p + 4);
            if (len < 12 || rd32le(p) != i) return false;
            p += 12;
            len -= 12;
        } else {
            if (memcmp(p, "MTrk", 4)) return false;
            len = rd32be(p + 4);
            p += 8;
        }
        if (len > (size_t)(d + size - p)) return false;
        const u8 *end = p + len;
        u32 tick = 0;
        u8 running = 0;
        while (p < end) {
            u32 delta;
            if (!variable(&p, end, &delta, hmp) || p == end || delta > UINT32_MAX - tick) return false;
            tick += delta;
            u8 op = *p >= 128 ? *p++ : running;
            Event ev = {.tick = tick, .order = (u32)m->count, .status = op};
            if (op == 255 || op == 240 || op == 247) {
                if (p == end) return false;
                int type = op == 255 ? *p++ : -1;
                u32 n;
                if (!variable(&p, end, &n, false) || (size_t)(end - p) < n) return false;
                if (!hmp && type == 0x51 && n == 3) ev.tempo = p[0] * 65536u + rd16be(p + 1);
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
    u32 tick = 0, tempo = hmp ? 1000000 : 500000;
    double samples = 0;
    for (size_t i = 0; i < m->count; i++) {
        Event *e = m->events + i;
        samples += (e->tick - tick) * (double)tempo * MIX_RATE / (1000000.0 * division);
        if (samples > 600.0 * MIX_RATE) return false;
        e->sample = (u32)samples;
        tick = e->tick;
        if (e->tempo) tempo = e->tempo;
    }
    rewind_song(m);
    m->length = (u32)samples;
    return m->length != 0;
}

static int reg_channel(int voice) {
    return voice < 9 ? voice : 0x100 + voice - 9;
}

/* The two operators of a voice are three slots apart. Each BNK entry
 * contains two 13-byte parameter sets followed by the two waveforms. */
static void instrument(Music *m, int voice) {
    static const int slots[] = {0, 1, 2, 8, 9, 10, 16, 17, 18};
    const Note *n = &m->notes[voice];
    const Channel *c = &m->channels[n->channel];
    int reg = reg_channel(voice);
    const u8 *patch = n->patch;
    int connection = patch[14] & 1;
    opalWriteReg(&m->chip, 0xc0 + reg, 0x30 | ((patch[4] & 7) << 1) | connection);
    opalPan(&m->chip, voice, c->pan);
    float gain = (float)n->velocity * c->volume * c->expression / (127.f * 127 * 127);
    int attenuation = gain > 0 ? (int)lroundf(-8 * log2f(gain)) : 63;
    for (int i = 0; i < 2; i++) {
        const u8 *p = patch + 2 + i * 13;
        int offset = (reg & 0x100) + slots[voice % 9] + 3 * i;
        /* Changing an FM modulator's level would change the timbre. */
        int level = (p[8] & 63) + (i || connection ? attenuation : 0);
        int flags = (p[10] ? 128 : 0) | (p[9] || c->vibrato ? 64 : 0) | (p[5] ? 32 : 0) | (p[11] ? 16 : 0);
        opalWriteReg(&m->chip, 0x20 + offset, flags | (p[1] & 15));
        opalWriteReg(&m->chip, 0x40 + offset, (p[0] << 6) | (level > 63 ? 63 : level));
        opalWriteReg(&m->chip, 0x60 + offset, (p[3] << 4) | (p[6] & 15));
        opalWriteReg(&m->chip, 0x80 + offset, (p[4] << 4) | (p[7] & 15));
        opalWriteReg(&m->chip, 0xe0 + offset, patch[28 + i] & 7);
    }
}

static void pitch(Music *m, int voice) {
    Note *n = &m->notes[voice];
    const Channel *c = &m->channels[n->channel];
    double hz = 440 * exp2((n->pitch - 69 + c->bend) / 12.);
    double number = hz * 1048576 / OPAL_OPL3_SAMPLE_RATE;
    int block = 0;
    while (number > 1023 && block < 7) {
        number *= .5;
        block++;
    }
    int f = number > 1023 ? 1023 : (int)lround(number);
    int reg = reg_channel(voice);
    opalWriteReg(&m->chip, 0xa0 + reg, f & 255);
    opalWriteReg(&m->chip, 0xb0 + reg, (n->released ? 0 : 32) | (block << 2) | (f >> 8));
}

static void release(Music *m, int voice) {
    Note *n = &m->notes[voice];
    n->held = false;
    n->released = true;
    pitch(m, voice);
}

static void start_note(Music *m, int channel, const Event *e) {
    /* Use empty slots first, then let the longest release tail go. */
    int voice = 0;
    for (int i = 0; i < VOICES; i++) {
        Note *n = &m->notes[i], *best = &m->notes[voice];
        if (!n->patch) {
            voice = i;
            break;
        }
        if (n->released != best->released ? n->released : n->order < best->order) voice = i;
    }
    Note *n = &m->notes[voice];
    if (n->patch && !n->released) release(m, voice);
    bool drum = channel == 9;
    *n = (Note){.channel = channel,
                .key = e->a,
                .velocity = e->b,
                .order = (u32)m->next,
                .patch = m->bank[drum][drum ? e->a : m->channels[channel].program],
                .pitch = drum ? m->drumPitch[e->a] : e->a};
    instrument(m, voice);
    pitch(m, voice);
}

static void event(Music *m, const Event *e) {
    int ch = e->status & 15, op = e->status >> 4;
    Channel *c = m->channels + ch;
    if (op == 9 && e->b) {
        start_note(m, ch, e);
    } else if (op == 8 || op == 9) {
        int first = -1;
        for (int i = 0; i < VOICES; i++) {
            Note *n = &m->notes[i];
            if (n->patch && n->channel == ch && n->key == e->a && !n->released && !n->held &&
                (first < 0 || n->order < m->notes[first].order))
                first = i;
        }
        if (first < 0) return;
        if (c->pedal)
            m->notes[first].held = true;
        else
            release(m, first);
    } else if (op == 12) {
        c->program = e->a;
    } else if (op == 14 || op == 11) {
        if (op == 14)
            c->bend = (e->a + e->b * 128 - 8192) / 4096.f;
        else
            switch (e->a) {
            case 1: c->vibrato = e->b != 0; break;
            case 7: c->volume = e->b; break;
            case 10: c->pan = e->b; break;
            case 11: c->expression = e->b; break;
            case 64: c->pedal = e->b >= 64; break;
            case 123: break;
            default: return;
            }
        for (int i = 0; i < VOICES; i++) {
            Note *n = &m->notes[i];
            if (!n->patch || n->released || n->channel != ch) continue;
            if (op == 14)
                pitch(m, i);
            else if (e->a == 123 || (n->held && !c->pedal))
                release(m, i);
            else if (e->a != 64)
                instrument(m, i);
        }
    }
}

void music_render(Music *m, float *out, int frames, float volume) {
    if (!m || !m->length) return;
    for (int i = 0; i < frames; i++) {
        if (m->sample >= m->length) rewind_song(m);
        while (m->next < m->count && m->events[m->next].sample <= m->sample)
            event(m, &m->events[m->next++]);
        m->sample++;
        int16_t left, right;
        opalSample(&m->chip, &left, &right);
        out[2 * i] += left * (volume / 32768.f);
        out[2 * i + 1] += right * (volume / 32768.f);
    }
}

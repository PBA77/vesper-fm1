/* SPDX-License-Identifier: GPL-3.0-only */
#include "vesper_tables.h"

enum { VOICES = 4, KEY_COUNT = 27, KEY_SOURCE = 0, SEQ_SOURCE = 3 };
enum { FM, CLOUD, RING, DRIFT, TUNE, DAMP, SPACE, WET, ATTACK, RELEASE, TONE, EXCITE, PARAMETERS };

typedef struct {
    const char *name;
    uint16_t mod_ratio, body_ratio;       /* oscillator ratios in Q8 */
    uint16_t comb_scale[3];              /* delay-length ratios in Q8 */
    uint8_t harmonics, breath, strike, wind_shift, grain_mode;
    uint8_t values[PARAMETERS];
    int8_t output;
    uint8_t output_values[4];
    uint16_t amplitude_loss, fm_loss;    /* exponential loss per sample, Q24 */
    uint8_t fm_bite;                     /* peak phase modulation from the strike */
} Patch;

static const Patch patches[] = {
/* Convert the struck programs' positive time constants to Q24 at compile time. */
#define LOSS_PER_SAMPLE(ms) ((uint16_t)(16777216000ULL / (FS * (ms))))
#define VESPER_PATCH(name, ...) VESPER_ENTRY(name, 0, 0, 0, __VA_ARGS__)
#define VESPER_HIT(name, amp_ms, fm_ms, bite, ...) \
    VESPER_ENTRY(name, LOSS_PER_SAMPLE(amp_ms), LOSS_PER_SAMPLE(fm_ms), bite, __VA_ARGS__)
#define VESPER_ENTRY(name, amp_loss, fm_loss, bite, mr, br, d1, d2, d3, h, b, s, w, g, fm, cl, r, dr, t, da, sp, we, a, re, to, ex, fx, mix, time, regen, detail) \
    {name, mr, br, {d1, d2, d3}, h, b, s, w, g, {fm, cl, r, dr, t, da, sp, we, a, re, to, ex}, fx, {mix, time, regen, detail}, \
     amp_loss, fm_loss, bite},
#include "presets.def"
#undef VESPER_ENTRY
#undef VESPER_HIT
#undef VESPER_PATCH
#undef LOSS_PER_SAMPLE
};
#define PATCH_COUNT (sizeof patches / sizeof patches[0])
_Static_assert(PATCH_COUNT <= 128, "MIDI program numbers must fit in seven bits");

typedef struct {
    uint32_t phase, mod_phase, body_phase, increment, age;
    int32_t level;
    uint16_t amplitude, fm_strike;       /* velocity-scaled per-note envelopes, Q15 */
    uint8_t note, source, velocity;
} Voice;

enum { COMB_SIZE = 2048, CLOUD_SIZE = 32768, GRAINS = 4 };
typedef struct {
    uint32_t read, speed, phase, step, gap;
    int32_t pan, gain;
} Grain;
typedef struct {
    uint32_t head, filled, rng;
    int32_t delay[3], damped[3], previous[3], dispersed[3], dc;
    int32_t cloud_low[2];
    Grain grain[GRAINS];
} Texture;
typedef struct {
    int32_t fm_depth, drift, tone, attack, release;
    int32_t breath, strike, excite, harmonics;
    int32_t comb_delay[3], feedback, damp, coupling, cloud, spread, wet;
    uint32_t fm_ratio, body_ratio, wind_shift, grain_mode;
} RenderParams;

typedef struct {
    int16_t comb[3][COMB_SIZE], cloud[CLOUD_SIZE];
} TextureMemory;

typedef struct {
    Voice voices[VOICES];
    uint8_t params[PARAMETERS], preset, root;
    uint32_t voice_age, drift_phase, sway_phase, wander_left, voice_rng;
    int32_t smooth[PARAMETERS], motion_smooth, envelope, filter[2], impact;
    int32_t fibers, pressure, wander, wander_target;
    RenderParams render;
    Texture texture;
    TextureMemory *memory;
    int16_t exciter[HALF_FRAMES], dry_out[HALF_FRAMES], texture_out[2 * HALF_FRAMES];
} Layer;

static TextureMemory texture_memory[2] FM1_POOL;
static Layer layers[2] __attribute__((aligned(64)));
static uint8_t motion = 64;

static int32_t bound(int32_t value, int32_t lo, int32_t hi)
{
    return value < lo ? lo : value > hi ? hi : value;
}

static int32_t slew(int32_t current, int32_t target, unsigned shift)
{
    int32_t diff = target - current;
    /* Round away from zero so even very slow ramps reach their destination. */
    return current + (diff >= 0 ? (diff + ((1 << shift) - 1)) >> shift : -((-diff + ((1 << shift) - 1)) >> shift));
}

static int32_t sine(uint32_t phase)
{
    unsigned index = phase >> 24;
    int32_t value = sine_table[index];
    return value + ((sine_table[index + 1] - value) * (int32_t)((phase >> 16) & 255u) >> 8);
}

static int32_t soft_limit(int32_t x)
{
    if (x > 20000)
        return bound(20000 + ((x - 20000) >> 2), 0, 32000);
    if (x < -20000)
        return bound(-20000 + ((x + 20000) >> 2), -32000, 0);
    return x;
}

static uint32_t random_next(uint32_t state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void strike_voice(Layer *layer, unsigned velocity)
{
    int32_t level = (int32_t)velocity * 255;
    if (level > layer->impact) layer->impact = level;
}

static void voice_on(Layer *layer, unsigned source, unsigned note, unsigned velocity)
{
    Voice *slot = 0;
    for (unsigned i = 0; i < VOICES; ++i) {
        Voice *v = &layer->voices[i];
        if (v->age && v->source == source && v->note == note) {
            if (!v->velocity || patches[layer->preset].amplitude_loss) {
                strike_voice(layer, velocity);
                v->amplitude = v->fm_strike = (uint16_t)(velocity * 255u);
            }
            v->velocity = (uint8_t)velocity;
            return;
        }
        /* An unused voice wins, then a released one, then the sequencer. */
        if (!v->age) {
            if (!slot || slot->age) slot = v;
        } else if (slot && !slot->age) {
            continue;
        } else if (!v->velocity || v->source == SEQ_SOURCE) {
            if (!slot || (slot->velocity && slot->source != SEQ_SOURCE)
                || layer->voice_age - v->age > layer->voice_age - slot->age)
                slot = v;
        } else if (source != SEQ_SOURCE &&
                   (!slot || (slot->velocity && slot->source != SEQ_SOURCE &&
                              layer->voice_age - v->age > layer->voice_age - slot->age))) {
            slot = v;
        }
    }
    if (slot) {
        if (!++layer->voice_age) ++layer->voice_age;
        strike_voice(layer, velocity);
        layer->voice_rng = random_next(layer->voice_rng);
        /* In the struck patches the body often doubles the carrier. Starting
         * them together keeps identical mallet hits from cancelling at random. */
        uint32_t body_phase = patches[layer->preset].amplitude_loss
                            ? layer->voice_rng : layer->voice_rng * 5u;
        *slot = (Voice){.increment = pitch_table[note], .age = layer->voice_age,
                        .phase = layer->voice_rng, .mod_phase = layer->voice_rng * 3u, .body_phase = body_phase,
                        .amplitude = (uint16_t)(velocity * 255u), .fm_strike = (uint16_t)(velocity * 255u),
                        .note = (uint8_t)note, .source = (uint8_t)source, .velocity = (uint8_t)velocity};
    }
}

static void voice_off(Layer *layer, unsigned source, unsigned note)
{
    for (unsigned i = 0; i < VOICES; ++i)
        if (layer->voices[i].source == source && (layer->voices[i].note == note || note == 128))
            layer->voices[i].velocity = 0;
}

static unsigned prepare_render(Layer *layer, unsigned n)
{
    const Patch *patch = &patches[layer->preset];
    unsigned live_root = 128, seq_root = 128;
    int32_t values[PARAMETERS];
    for (unsigned i = 0; i < VOICES; ++i) {
        const Voice *v = &layer->voices[i];
        if (!v->velocity) continue;
        if (v->source == SEQ_SOURCE) seq_root = v->note;
        else if (v->note < live_root) live_root = v->note;
    }
    unsigned held = live_root < 128 ? live_root : seq_root;
    if (held < 128) layer->root = (uint8_t)held;
    for (unsigned i = 0; i < PARAMETERS; ++i) {
        layer->smooth[i] = slew(layer->smooth[i], (int32_t)layer->params[i] * 256, 2);
        values[i] = (layer->smooth[i] + 128) >> 8;
    }
    layer->motion_smooth = slew(layer->motion_smooth, (int32_t)motion * 256, 2);
    layer->drift_phase += (16000u + (uint32_t)values[DRIFT] * 680u) * n;
    layer->sway_phase += (8700u + (uint32_t)values[DRIFT] * 196u) * n;
    int32_t drift = sine(layer->drift_phase) * values[DRIFT] >> 15;
    int32_t sway = sine(layer->sway_phase) * values[DRIFT] >> 15;
    if (layer->wander_left <= n) {
        layer->voice_rng = random_next(layer->voice_rng);
        layer->wander_target = ((int32_t)(layer->voice_rng & 255u) - 128) * 256;
        layer->wander_left = 15500u + ((layer->voice_rng >> 15) & 16383u) - (uint32_t)values[DRIFT] * 70u;
    }
    layer->wander_left -= n;
    layer->wander = slew(layer->wander, layer->wander_target, 6);
    int32_t eddy = (layer->wander >> 8) * values[DRIFT] >> 7;
    int32_t accent = (layer->motion_smooth >> 8) - 64;

    layer->render.fm_depth = bound(values[FM] * 520 + drift * 105 + eddy * 41 + accent * 160, 0, 82000);
    layer->render.drift = (sway + eddy) / 2;
    layer->render.tone = 1700 + values[TONE] * values[TONE] + eddy * 32 + accent * 70;
    layer->render.attack = 8388608 / (100 + values[ATTACK] * values[ATTACK] * 5);
    layer->render.release = 8388608 / (650 + values[RELEASE] * values[RELEASE] * 9);
    layer->render.fm_ratio = patch->mod_ratio;
    layer->render.body_ratio = patch->body_ratio;
    layer->render.harmonics = patch->harmonics;
    layer->render.excite = values[EXCITE];
    layer->render.breath = bound(patch->breath + eddy / 2 + accent / 3, 0, 149);
    layer->render.strike = patch->strike;
    layer->render.wind_shift = patch->wind_shift;
    layer->render.grain_mode = patch->grain_mode;

    /* Exponential pitch tracking with a bipolar tuning macro. Motion and independent
     * slow modulation offset the three modes differently for beating and swirl. */
    int32_t tune = values[TUNE] - 64;
    int32_t semitones = tune / 4;
    int32_t note = bound(layer->root + semitones, 14, 111);
    int32_t period = (int32_t)period_table[note];
    period -= period * (tune % 4) * 15 / 1024;
    for (unsigned i = 0; i < 3; ++i) {
        int32_t base = period * patch->comb_scale[i] >> 8;
        int32_t wobble = (i == 1 ? -drift + eddy : sway - eddy / 2) + (i == 2 ? accent * 2 : 0);
        layer->render.comb_delay[i] = bound(base + (base * wobble >> 13), 7 * 256, (COMB_SIZE - 2) * 256);
    }
    layer->render.feedback = 9000 + values[RING] * 185;
    layer->render.damp = 3900 + (127 - values[DAMP]) * 179;
    layer->render.coupling = 2 + (values[EXCITE] >> 3);
    layer->render.cloud = bound(values[CLOUD] + (eddy >> 3) + (accent >> 1), 0, 127);
    layer->render.spread = values[SPACE];
    layer->render.wet = values[WET];
    layer->render.tone = bound(layer->render.tone, 720, 23000);
    return held < 128;
}

/* Update once per audio block. The level slew and phase-depth ramp below
 * smooth the transition between successive block targets. */
static uint16_t decay_note(uint16_t level, unsigned loss_q24, unsigned n)
{
    unsigned block_loss = (loss_q24 * n + 256u) >> 9;
    return (uint16_t)(level - ((level * block_loss + 32767u) >> 15));
}

static void render_source(Layer *layer, int16_t *send, unsigned n, unsigned gate)
{
    const Patch *patch = &patches[layer->preset];
    int32_t mix[HALF_FRAMES] = {0};
    for (unsigned j = 0; j < VOICES; ++j) {
        Voice *v = &layer->voices[j];
        if (!v->age) continue;
        int32_t velocity = v->velocity ? v->velocity * 255 : gate ? 0 : v->level;
        uint32_t inc = v->increment;
        uint32_t fm_inc = (uint32_t)bound((inc >> 10) * layer->render.fm_ratio, 0, 1 << 28) << 2;
        uint32_t body_inc = (uint32_t)bound((inc >> 10) * layer->render.body_ratio, 0, 1 << 28) << 2;
        int32_t depth = layer->render.fm_depth;
        int32_t harmonics = v->note < 96 ? layer->render.harmonics : 0;
        int32_t depth_end = depth;
        if (patch->amplitude_loss) {
            velocity = v->amplitude;
            v->amplitude = decay_note(v->amplitude, patch->amplitude_loss, n);
            if (!v->velocity && gate) {
                int32_t fall = (layer->render.release * (int32_t)n) >> 8;
                v->amplitude = (uint16_t)bound((int32_t)v->amplitude - fall, 0, 32767);
            }
            depth += (v->fm_strike * patch->fm_bite) >> 4;
            v->fm_strike = decay_note(v->fm_strike, patch->fm_loss, n);
            depth_end += (v->fm_strike * patch->fm_bite) >> 4;
        }
        if (v->note > 85) {
            depth = depth * (150 - v->note) >> 6;
            depth_end = depth_end * (150 - v->note) >> 6;
        }
        int32_t depth_step = patch->amplitude_loss ? (depth_end - depth) / (int32_t)n : 0;
        int32_t offset = (int32_t)(inc >> 16) * layer->render.drift;
        inc += (uint32_t)(j & 1 ? offset : -offset);
        body_inc -= (uint32_t)(offset / 2);
        for (unsigned i = 0; i < n; ++i) {
            v->level = slew(v->level, velocity, 7);
            int32_t mod = sine(v->mod_phase);
            uint32_t phase = v->phase + (uint32_t)(mod >> 2) * (uint32_t)depth;
            depth += depth_step;
            int32_t carrier = sine(phase);
            int32_t overtones = overtone_table[phase >> 21];
            int32_t body = sine(v->body_phase);
            int32_t wave = (carrier * 5 + body * 3) / 8 + (overtones * harmonics >> 9);
            mix[i] += wave * v->level >> 15;
            v->phase += inc;
            v->mod_phase += fm_inc;
            v->body_phase += body_inc;
        }
        if (!v->level && !v->velocity) v->age = 0;
    }
    const int32_t delta = gate ? layer->render.attack : -layer->render.release;
    uint32_t rng = layer->voice_rng;
    for (unsigned i = 0; i < n; ++i) {
        layer->envelope = bound(layer->envelope + delta, 0, 8388607);
        int32_t gain = layer->envelope >> 8;
        gain = gain * (8192 + (gain * 3 >> 2)) >> 15;
        int32_t pitched = (mix[i] >> 2) * gain >> 15;
        layer->filter[0] = slew(layer->filter[0], pitched * 256, 2);
        layer->filter[1] += ((layer->filter[0] - layer->filter[1]) / 256) * layer->render.tone >> 7;

        rng = random_next(rng);
        int32_t white = (int32_t)(rng >> 16) - 32768;
        layer->fibers = slew(layer->fibers, white * 256, layer->render.wind_shift);
        layer->pressure += (layer->fibers - layer->pressure) >> 7;
        int32_t friction = (layer->fibers - layer->pressure) >> 8;
        int32_t breath = ((friction * gain >> 15) * layer->render.breath) >> 5;
        int32_t hit_noise = (white * 3 + friction) >> 2;
        int32_t hit = ((hit_noise * layer->impact >> 15) * layer->render.strike) >> 7;
        layer->impact = slew(layer->impact, 0, 9);

        int32_t tone = layer->filter[1] / 256;
        /* Half-level noise excitation for both the direct sound and resonator input. */
        int32_t material = (breath + hit) * layer->render.excite >> 8;
        send[i] = (int16_t)soft_limit((tone * (154 - layer->render.excite) >> 7) + material);
        layer->dry_out[i] = (int16_t)soft_limit((tone * (164 - layer->render.excite) >> 7) + (material >> 3));
    }
    layer->voice_rng = rng;
    if (!layer->envelope && !gate)
        for (unsigned i = 0; i < VOICES; ++i)
            layer->voices[i].age = 0;
}

static void cloud_sample(Layer *layer, Grain *g, unsigned head, unsigned filled, int32_t stereo[2])
{
    static const int16_t speeds[3][8] = {
        {256, 192, 128, -128, -192, 342, 256, -256},
        {256, 341, 384, -256, -384, 512, 192, 256},
        {-128, -192, -256, 171, -341, 128, 384, -256},
    };
    if (g->gap) {
        --g->gap;
        return;
    }
    if (g->phase >= 65536u || !g->step) {
        uint32_t rng = layer->texture.rng = random_next(layer->texture.rng);
        g->step = (layer->render.grain_mode == 1 ? 18u : 10u) + (rng & 15u);
        g->phase = 0;
        unsigned distance = 8100 + ((rng >> 13) & 8191u);
        g->read = (uint32_t)(head - distance) << 8;
        g->speed = (uint32_t)(speeds[layer->render.grain_mode][(rng >> 8) & 7u] + layer->render.drift / 7);
        g->pan = (int32_t)((rng >> 25) & 127u) - 64;
        g->gain = 53 + (int32_t)((rng >> 5) & 31u);
    }
    unsigned pos = (g->read >> 8) & (CLOUD_SIZE - 1);
    unsigned distance = (head - pos) & (CLOUD_SIZE - 1);
    if (distance > 1 && distance <= filled) {
        int32_t a = layer->memory->cloud[pos];
        int32_t b = layer->memory->cloud[(pos + 1) & (CLOUD_SIZE - 1)];
        unsigned fraction = g->read & 255u;
        uint32_t phase = g->phase << 16;
        int32_t window = (32767 - sine(phase + (1u << 30))) >> 1;
        int32_t sample = a + ((b - a) * (int32_t)fraction >> 8);
        sample = ((sample * window >> 15) * g->gain) >> 7;
        int32_t pan = g->pan * layer->render.spread >> 7;
        stereo[0] += sample * (64 + pan) >> 7;
        stereo[1] += sample * (64 - pan) >> 7;
    }
    g->read += g->speed;
    g->phase += g->step;
    if (g->phase >= 65536u)
        g->gap = 100u + ((layer->texture.rng >> 17) & 2047u) + (uint32_t)(127 - layer->render.cloud) * 31u;
}

static void render_texture(Layer *layer, uint32_t n)
{
    unsigned head = layer->texture.head, filled = layer->texture.filled;
    if (!layer->texture.rng) {
        layer->texture.rng = 0xb527d193u;
        for (unsigned j = 0; j < GRAINS; ++j) layer->texture.grain[j].gap = j * 1100u;
    }
    /* The wet engine owns all its state. A failed worker job can discard the
     * positions and refill the rings without reading stale or partial writes. */
    int32_t delay[3], step[3];
    for (unsigned j = 0; j < 3; ++j) {
        if (!layer->texture.delay[j]) layer->texture.delay[j] = layer->render.comb_delay[j] * 256;
        delay[j] = layer->texture.delay[j];
        step[j] = (layer->render.comb_delay[j] * 256 - delay[j]) / 4096;
    }
    for (unsigned i = 0; i < n; ++i) {
        int32_t input = layer->exciter[i];
        layer->texture.dc += (input * 256 - layer->texture.dc) >> 9;
        input -= layer->texture.dc / 256;

        int32_t resonated[3], flow[3];
        for (unsigned j = 0; j < 3; ++j) {
            unsigned distance = (unsigned)delay[j] >> 16;
            unsigned pos = (head - distance) & (COMB_SIZE - 1);
            int32_t tap = 0;
            if (distance + 1 <= filled) {
                int32_t a = layer->memory->comb[j][pos];
                int32_t b = layer->memory->comb[j][(pos - 1u) & (COMB_SIZE - 1)];
                tap = a + ((b - a) * ((delay[j] >> 8) & 255) >> 8);
            }
            int32_t damped = layer->texture.damped[j];
            damped += ((tap - damped / 256) * layer->render.damp) >> 7;
            layer->texture.damped[j] = damped;
            damped /= 256;
            /* First-order allpass in each feedback loop. The modes disperse by
             * different amounts; sign-alternating coupling spreads each hit. */
            int32_t dispersed = layer->texture.previous[j] + ((damped - layer->texture.dispersed[j]) * (88 + 19 * (int32_t)j) >> 8);
            layer->texture.previous[j] = damped;
            layer->texture.dispersed[j] = dispersed;
            flow[j] = bound(dispersed, -32000, 32000);
            resonated[j] = (tap + damped) / 2;
            delay[j] += step[j];
        }
        for (unsigned j = 0; j < 3; ++j) {
            int32_t neighbor = flow[(j + 1u) % 3u];
            int32_t shared = (j == 1 ? neighbor : -neighbor) - flow[j];
            int32_t feedback = (flow[j] + (shared * layer->render.coupling >> 8)) * layer->render.feedback >> 15;
            int32_t magnitude = feedback < 0 ? -feedback : feedback;
            /* Extra loss for strong vibrations, inside the loop. */
            feedback -= feedback * magnitude >> 17;
            int32_t excitation = (input * (j == 0 ? 34 : j == 1 ? 26 : -23)) >> 7;
            layer->memory->comb[j][head & (COMB_SIZE - 1)] = (int16_t)soft_limit(feedback + excitation);
        }

        int32_t grains[2] = {0, 0};
        for (unsigned j = 0; j < GRAINS; ++j) cloud_sample(layer, &layer->texture.grain[j], head, filled, grains);
        int32_t body = (resonated[0] * 92 + resonated[1] * 80 - resonated[2] * 68) >> 7;
        int32_t side = (resonated[0] - resonated[1] - resonated[2]) * layer->render.spread >> 9;
        int32_t cloud_send = 0;
        for (unsigned j = 0; j < 2; ++j) {
            layer->texture.cloud_low[j] += (grains[j] * 256 - layer->texture.cloud_low[j]) >> 4;
            int32_t cloud = ((grains[j] + (layer->texture.cloud_low[j] >> 7)) * layer->render.cloud) >> 7;
            cloud_send += cloud;
            int32_t field = body + (j ? -side : side) + cloud;
            layer->texture_out[2 * i + j] = (int16_t)soft_limit(field * layer->render.wet >> 7);
        }
        layer->memory->cloud[head] = (int16_t)soft_limit(body + (input >> 2) + (cloud_send * layer->render.spread >> 10));
        head = (head + 1u) & (CLOUD_SIZE - 1);
        if (filled < CLOUD_SIZE) ++filled;
    }
    for (unsigned j = 0; j < 3; ++j) layer->texture.delay[j] = delay[j];
    layer->texture.head = head;
    layer->texture.filled = filled;
}

/* Each core runs a complete layer. Read the previous excitation before overwriting it,
 * preserving the original resonator pre-delay without ping-pong buffers. */
static void render_layer(Layer *layer, uint32_t n)
{
    unsigned gate = prepare_render(layer, n);
    render_texture(layer, n);
    render_source(layer, layer->exciter, n, gate);
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared stereo low-pass before the output FX and two-pole low cut after them. */
enum { LOW_CUT, CUTOFF, RESO, DRIVE, FILTER_CONTROLS };
static uint8_t filter_knobs[FILTER_CONTROLS] = {0, 127, 0, 0};
static int32_t ic_band[2], ic_low[2], dc_stage[2][2];
static int32_t last_cut = 127 * 256, last_q, last_drive, last_hp, lp_mix, hp_mix;

typedef struct { int32_t a1, a2, a3; } FilterCoefficients;
static FilterCoefficients previous_coefficients;
static int32_t resonance_peak;

/* Eight fractional bits keep slow control changes moving within an audio block. */
static inline int32_t filter_step(int32_t from, int32_t to, unsigned frames)
{
    int32_t delta = (to - from) * 256;
    if (frames == HALF_FRAMES) return delta / (int32_t)HALF_FRAMES;
    return delta / (int32_t)frames;
}

static int32_t drive_previous_in[2], drive_previous_wet[2], drive_previous_half[2];

static inline int32_t drive_shape(int32_t sample, int gain)
{
    /* gain is Q7 (1x..3x). Both the input and the midpoint are within PCM16. */
    int32_t biased = ((sample * gain) >> 7) + 98304;
    unsigned i = (unsigned)biased >> 7;
    return drive_curve[i] + ((drive_curve[i + 1] - drive_curve[i]) * (biased & 127) >> 7);
}

static inline int32_t filter_mul(int32_t value, int32_t q14)
{
    return (value * q14 + 8192) >> 14;
}

/* Twelve fractional state bits prevent high-Q limit cycles on a silent input. */
static inline int32_t filter_state_mul(int32_t value, int32_t q14)
{
    return (int32_t)(((int64_t)value * q14 + 8192) >> 14);
}

/* A resonant sweep can cross the limiter knee many times per note.
 * The quadratic shoulder joins unity gain and the ceiling with matching slopes. */
static inline int32_t filter_limit(int32_t sample)
{
    if (sample >= -20000 && sample <= 20000) return sample;
    if (sample >= 44000) return 32000;
    if (sample <= -44000) return -32000;
    int32_t magnitude = sample < 0 ? -sample : sample;
    int32_t excess = magnitude - 20000;
    int32_t limited = magnitude - (excess * excess + 24000) / 48000;
    return sample < 0 ? -limited : limited;
}

static void filter_lowpass(int32_t *out, unsigned n)
{
    if (!n) return;
    int32_t drive_start = last_drive;
    int target = filter_knobs[CUTOFF] < 127 ? 128 : 0;
    last_cut = slew(last_cut, filter_knobs[CUTOFF] * 256, 1);
    last_q = slew(last_q, filter_knobs[RESO] * 256, 1);
    last_drive = slew(last_drive, filter_knobs[DRIVE] * 256, 1);
    if (!target && !lp_mix) {
        for (unsigned ch = 0; ch < 2; ++ch) {
            drive_previous_in[ch] = out[2*(n-1)+ch];
            drive_previous_half[ch] = drive_previous_wet[ch] = drive_shape(drive_previous_in[ch], 128 + 2 * (last_drive >> 8));
        }
        return;
    }
    /* Trapezoidal state-variable filter. Interpolate g between adjacent MIDI values.
     * Q ranges from 0.75 to 18. The two integrators keep their state in Q12. */
    unsigned pos = (unsigned)last_cut >> 8;
    int32_t g = cutoff_g[pos] + ((cutoff_g[pos + 1] - cutoff_g[pos]) * (last_cut & 255) >> 8);
    int32_t inverse = 127 * 256 - last_q;
    int32_t k = 910 + (int32_t)(((int64_t)inverse * inverse * 20935) >> 30);
    /* Strong resonant signals can drive the integrators into their safety
     * clamps even with DRIVE off. Increase damping only when the measured
     * band-pass level needs headroom. Both channels share one detector. */
    if (k < 16384 && resonance_peak > 14000)
        k += bound((resonance_peak - 14000) * 2, 0, 16384 - k);
    int32_t block_peak = 0;
    int32_t a1 = 268435456 / (16384 + filter_mul(g, g + k));
    int32_t a2 = filter_mul(g, a1), a3 = filter_mul(g, a2);
    /* A control jump at each 128-frame boundary modulates the resonant tail.
     * Interpolate the stable TPT coefficients and drive between block endpoints. */
    FilterCoefficients end = {a1, a2, a3};
    FilterCoefficients start = lp_mix ? previous_coefficients : end;
    previous_coefficients = end;
    int32_t a1_ramp = start.a1 * 256, a2_ramp = start.a2 * 256, a3_ramp = start.a3 * 256;
    int32_t step1 = filter_step(start.a1, a1, n), step2 = filter_step(start.a2, a2, n);
    int32_t step3 = filter_step(start.a3, a3, n), drive_ramp = drive_start * 256;
    int32_t drive_step = filter_step(drive_start, last_drive, n);
    for (unsigned i = 0; i < n; ++i) {
        a1_ramp += step1;
        a2_ramp += step2;
        a3_ramp += step3;
        drive_ramp += drive_step;
        a1 = (a1_ramp + 128) >> 8;
        a2 = (a2_ramp + 128) >> 8;
        a3 = (a3_ramp + 128) >> 8;
        int32_t drive = drive_ramp >> 8;
        int gain = 128 + ((drive + 64) >> 7);
        lp_mix += (lp_mix < target) - (lp_mix > target);
        for (unsigned ch = 0; ch < 2; ++ch) {
            int32_t dry = out[2*i+ch];
            int32_t driven = dry;
            if (drive) {
                /* Four uniformly spaced phases; two cascaded three-tap
                 * decimators bring the nonlinear wet path back to 44.1 kHz. */
                int32_t previous = drive_previous_in[ch];
                int32_t midpoint = (previous + dry) >> 1;
                int32_t quarter = drive_shape((previous + midpoint) >> 1, gain);
                int32_t middle = drive_shape(midpoint, gain);
                int32_t three_quarters = drive_shape((midpoint + dry) >> 1, gain);
                int32_t wet = drive_shape(dry, gain);
                int32_t half1 = (drive_previous_wet[ch] + 2 * quarter + middle) >> 2;
                int32_t half2 = (middle + 2 * three_quarters + wet) >> 2;
                int32_t smooth = (drive_previous_half[ch] + 2 * half1 + half2) >> 2;
                drive_previous_wet[ch] = wet;
                drive_previous_half[ch] = half2;
                driven += ((smooth - dry) * drive) >> 15;
            }
            drive_previous_in[ch] = dry;
            int32_t d = driven * 4096 - ic_low[ch];
            int32_t bp = filter_state_mul(ic_band[ch], a1) + filter_state_mul(d, a2);
            int32_t magnitude = bp < 0 ? -bp : bp;
            if (magnitude > block_peak) block_peak = magnitude;
            int32_t low = ic_low[ch] + filter_state_mul(ic_band[ch], a2) + filter_state_mul(d, a3);
            ic_band[ch] = bound(2 * bp - ic_band[ch], -60000 * 4096, 60000 * 4096);
            ic_low[ch] = bound(2 * low - ic_low[ch], -60000 * 4096, 60000 * 4096);
            int32_t filtered = filter_limit((low + 2048) >> 12);
            out[2*i+ch] = dry + ((filtered - dry) * lp_mix >> 7);
        }
    }
    int32_t decaying_peak = resonance_peak - ((resonance_peak + 31) >> 5);
    block_peak >>= 12;
    resonance_peak = block_peak > decaying_peak ? block_peak : decaying_peak;
    if (!lp_mix) {
        resonance_peak = 0;
        ic_band[0] = ic_band[1] = 0;
        ic_low[0] = ic_low[1] = 0;
    }
}

static void filter_lowcut(int32_t *out, unsigned n)
{
    if (!n) return;
    unsigned knob = filter_knobs[LOW_CUT];
    int target = knob ? 128 : 0;
    int32_t start = last_hp;
    last_hp = slew(last_hp, lowcut_pole[knob], 2);
    if (!target && !hp_mix) return;
    int32_t ramp = start * 256, step = filter_step(start, last_hp, n);
    for (unsigned i = 0; i < n; ++i) {
        ramp += step;
        int32_t pole = (ramp + 128) >> 8;
        hp_mix += (hp_mix < target) - (hp_mix > target);
        for (unsigned ch = 0; ch < 2; ++ch) {
            int32_t dry = out[2*i+ch], v = dry;
            for (unsigned stage = 0; stage < 2; ++stage) {
                int32_t *state = &dc_stage[ch][stage];
                /* Q8 low-pass memory allows precise tracking even below 40 Hz. */
                *state += ((v - (*state >> 8)) * pole) >> 7;
                v -= *state >> 8;
            }
            out[2*i+ch] = filter_limit(dry + ((v - dry) * hp_mix >> 7));
        }
    }
    if (!hp_mix) memset(dc_stage, 0, sizeof dc_stage);
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* Host regression for resonant sweeps and overload with DRIVE disengaged.
 * python3 vesper/tables.py /tmp/vesper_tables.h
 * cc -O2 -I/tmp tests/master_filter_test.c -lm -o /tmp/vesper-filter-test && /tmp/vesper-filter-test */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FS 44100u
#define HALF_FRAMES 128u
#define FM1_POOL
#include "../vesper/dsp.h"
#include "../vesper/master_filter.h"

enum { PERIOD = 16384 };
static const double tau = 6.2831853071795864769;
static int32_t output[PERIOD];

static double bin_power(unsigned bin)
{
    double re = 0, im = 0;
    for (unsigned i = 0; i < PERIOD; ++i) {
        double phase = tau * bin * i / PERIOD;
        re += output[i] * cos(phase);
        im += output[i] * sin(phase);
    }
    return re * re + im * im;
}

static double band_power(unsigned first, unsigned last)
{
    double p = 0;
    for (unsigned bin = first; bin <= last; ++bin) p += bin_power(bin);
    return p;
}

static void render_tone(unsigned bin, int amplitude, int sweep)
{
    int32_t block[HALF_FRAMES * 2];
    /* Allow the nonlinear resonator and the control smoothing to settle.
     * Sample exactly one modulation period for leakage-free sideband bins. */
    for (unsigned b = 0; b < 10 * PERIOD / HALF_FRAMES; ++b) {
        if (sweep)
            filter_knobs[CUTOFF] = (uint8_t)(55 + lround(17 * sin(tau * b * HALF_FRAMES / PERIOD)));
        for (unsigned i = 0; i < HALF_FRAMES; ++i) {
            unsigned t = (b * HALF_FRAMES + i) % PERIOD;
            block[2*i] = block[2*i+1] = (int32_t)lround(amplitude * sin(tau * bin * t / PERIOD));
        }
        filter_lowpass(block, HALF_FRAMES);
        for (unsigned i = 0; i < HALF_FRAMES; ++i)
            output[(b * HALF_FRAMES + i) % PERIOD] = block[2*i];
    }
}

int main(void)
{
    /* A linear ramp through either side of the knee should not acquire a corner.
     * At a step of 128, the ideal shoulder changes the slope by less than one
     * PCM unit per step. Allow two units for integer rounding. */
    for (int x = -45056; x <= 45056; x += 128) {
        int next = filter_limit(x + 128), value = filter_limit(x);
        int curvature = next - 2 * value + filter_limit(x - 128);
        if (curvature < -2 || curvature > 2 || next < value ||
            value != -filter_limit(-x) || value > 32000 || value < -32000 ||
            (x >= -20000 && x <= 20000 && value != x)) return 1;
    }

    filter_knobs[RESO] = 100;
    filter_knobs[DRIVE] = 90;
    render_tone(90, 4000, 1);
    /* Block-rate image of input bin 90 is centred on 128 + 90. */
    double image = 10 * log10(band_power(211, 225) / band_power(75, 105));

    filter_knobs[CUTOFF] = 62;
    filter_knobs[RESO] = 127;
    filter_knobs[DRIVE] = 0;
    unsigned bin = (unsigned)lround(75 * pow(88., 62. / 127) * PERIOD / 44100);
    render_tone(bin, 10000, 0);
    double distortion = 10 * log10((bin_power(3 * bin) + bin_power(5 * bin)) / bin_power(bin));
    printf("cutoff sweep image %.1f dBc, resonant third and fifth harmonics %.1f dBc\n",
           image, distortion);
    if (!(image < -55 && distortion < -42)) return 1;

    render_tone(bin, 0, 0);
    for (unsigned i = 0; i < PERIOD; ++i)
        if (output[i] != 0) return 1;
    filter_knobs[CUTOFF] = 127;
    render_tone(90, 10000, 0);
    for (unsigned i = 0; i < PERIOD; ++i)
        if (output[i] != lround(10000 * sin(tau * 90 * i / PERIOD))) return 1;
    return 0;
}

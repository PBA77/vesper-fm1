/* SPDX-License-Identifier: GPL-3.0-only */
enum { OUTPUT_OFF, OUTPUT_TAPE, OUTPUT_HALL, OUTPUT_SHATTER, OUTPUT_MODES };
enum { DELAY_SIZE = 32768, HALL_SIZE = 8192, HALL_LINES = 8, FX_KNOBS = 4 };
enum { FX_MIX, FX_TIME, FX_REGEN, FX_DETAIL };

static uint8_t output_mode;
static uint8_t output_knobs[OUTPUT_MODES][FX_KNOBS] = {
    {0, 0, 0, 0},
    {48, 64, 81, 52},
    {52, 94, 65, 50},
    {57, 57, 77, 95},
};

static const char *const output_names[OUTPUT_MODES] = {"BYPASS", "TAPE", "DARK HALL", "SHATTER"};
static const char *const output_labels[OUTPUT_MODES][FX_KNOBS] = {
    {"", "", "", ""},
    {"MIX", "SPEED", "REGEN", "WEAR"},
    {"MIX", "TIME", "DAMP", "DRIFT"},
    {"MIX", "GRID", "REGEN", "CHOP"},
};

/* Tape and Shatter use two stereo delay lines. Hall reuses those same
 * samples as eight shorter lines. A restart invalidates old samples by age. */
static int16_t output_memory[2 * DELAY_SIZE] FM1_POOL;
typedef struct {
    uint32_t head, filled, phase, flutter, pulse, beat;
    int32_t fade, gate, lag[HALL_LINES], damp[HALL_LINES], dc[2];
    int32_t knobs[FX_KNOBS];
    uint8_t active;
} OutputState;
static OutputState output_fx;
static uint8_t output_sync;

static unsigned tape_speed(unsigned knob)              /* speed in percent */
{
    return knob < 64 ? 50u + (knob * 50u + 32u) / 64u
                     : 100u + ((knob - 64u) * 100u + 31u) / 63u;
}

static unsigned shatter_grid(unsigned knob)
{
    return (knob >> 4) + 1u;              /* steps of a 64th note */
}

static inline int32_t delay_read(const int16_t *line, unsigned size, uint32_t lag)
{
    unsigned distance = lag >> 8;
    if (distance + 1u > output_fx.filled) return 0;
    unsigned pos = (output_fx.head - distance) & (size - 1);
    int32_t a = line[pos], b = line[(pos - 1u) & (size - 1)];
    return a + ((b - a) * (int32_t)(lag & 255u) >> 8);
}

static inline int32_t output_lowpass(int32_t *state, int32_t sample, int32_t coefficient)
{
    *state += (sample - *state / 256) * coefficient;
    return *state / 256;
}

static void tape_sample(const int32_t *in, int32_t wet[2], const int32_t target[2],
                        int32_t regen, int32_t wear)
{
    output_fx.phase += 24197u;
    output_fx.flutter += 572381u;
    int32_t wow = sine(output_fx.phase) >> 8;
    int32_t flutter = sine(output_fx.flutter) >> 10;
    int32_t repeats[2];
    for (unsigned j = 0; j < 2; ++j) {
        /* Slew the head distance. Slowing the tape lengthens it, temporarily
         * lowering the pitch. The step limits keep the read head moving forward. */
        int32_t before = output_fx.lag[j];
        int32_t next = slew(before, target[j], 10);
        int32_t lag = before + bound(next - before, -384, 185);
        output_fx.lag[j] = lag;
        int32_t wobble = (wow + (j ? -flutter : flutter)) * wear / 6;
        int16_t *line = output_memory + j * DELAY_SIZE;
        int32_t tap = delay_read(line, DELAY_SIZE, (uint32_t)(lag + wobble));
        int32_t colored = output_lowpass(&output_fx.damp[j], tap, 114 - (wear >> 1));
        output_fx.dc[j] += (colored * 256 - output_fx.dc[j]) >> 8;
        repeats[j] = colored - output_fx.dc[j] / 256;
        wet[j] = repeats[j];
    }
    for (unsigned j = 0; j < 2; ++j) {
        int32_t feedback = (repeats[j] * 5 + repeats[j ^ 1u] * 3) >> 3;
        feedback = feedback * regen >> 15;
        int32_t level = feedback < 0 ? -feedback : feedback;
        feedback -= (feedback * level / 32768) * (20 + wear) >> 9;
        output_memory[j * DELAY_SIZE + output_fx.head] = (int16_t)soft_limit((in[j] * 7 >> 3) + feedback);
    }
}

static void hall_sample(const int32_t *in, int32_t wet[2], const int32_t step[HALL_LINES],
                        int32_t feedback, int32_t damping)
{
    static const int8_t sign_l[HALL_LINES] = {1, 1, -1, 1, -1, 1, -1, -1};
    static const int8_t sign_r[HALL_LINES] = {-1, 1, 1, 1, -1, -1, 1, -1};
    int32_t sample[HALL_LINES], sum = 0, left = 0, right = 0;
    for (unsigned j = 0; j < HALL_LINES; ++j) {
        int32_t tap = delay_read(output_memory + j * HALL_SIZE, HALL_SIZE, (uint32_t)output_fx.lag[j] >> 8);
        output_fx.lag[j] += step[j];
        sample[j] = output_lowpass(&output_fx.damp[j], tap, damping);
        sum += sample[j];
        left += tap * sign_l[j];
        right += tap * sign_r[j];
    }
    /* Householder reflection: subtract twice the mean, then apply decay.
     * The orthogonal feedback matrix spreads reflections without gain. */
    int32_t reflection = sum / 4;
    for (unsigned j = 0; j < HALL_LINES; ++j) {
        int32_t reflected = (sample[j] - reflection) * (feedback >> 1) >> 14;
        int32_t input = j & 1u ? in[0] * sign_l[j] : in[1] * sign_r[j];
        output_memory[j * HALL_SIZE + (output_fx.head & (HALL_SIZE - 1))] =
            (int16_t)soft_limit((input >> 2) + reflected);
    }
    wet[0] = left >> 1;
    wet[1] = right >> 1;
}

static void shatter_sample(const int32_t *in, int32_t wet[2], unsigned lag, unsigned pulse_len,
                           int32_t regen, int32_t chop)
{
    static const uint8_t hits[] = {127, 26, 107, 0, 120, 55, 0, 93};
    if (++output_fx.pulse >= pulse_len) {
        output_fx.pulse = 0;
        ++output_fx.beat;
    }
    int32_t mask = 127 - ((127 - hits[output_fx.beat & 7u]) * chop >> 7);
    output_fx.gate = slew(output_fx.gate, mask * 256, 7);
    int32_t level = output_fx.gate >> 8;
    int32_t repeats[2];
    for (unsigned j = 0; j < 2; ++j) {
        int16_t *line = output_memory + j * DELAY_SIZE;
        unsigned early = lag * (j ? 5u : 7u) / 8u;
        int32_t a = delay_read(line, DELAY_SIZE, lag);
        int32_t b = delay_read(line, DELAY_SIZE, early);
        repeats[j] = output_lowpass(&output_fx.damp[j], a, 95);
        wet[j] = ((a * 3 + b) * (j && (output_fx.beat & 1u) ? (level + 44) / 2 : level)) >> 9;
    }
    for (unsigned j = 0; j < 2; ++j) {
        int32_t feedback = (repeats[j ^ 1u] * regen >> 15) * (75 + (level >> 2)) >> 7;
        output_memory[j * DELAY_SIZE + output_fx.head] = (int16_t)soft_limit((in[j] * 7 >> 3) + feedback);
    }
}

static void render_output_fx(int32_t *out, unsigned n, unsigned bpm)
{
    if (output_fx.active != output_mode && !output_fx.fade) {
        /* No large clear in the audio interrupt. Only this mode's subsequent
         * writes count as history; early reads see silence. */
        output_fx = (OutputState){.active = output_mode};
        for (unsigned i = 0; i < FX_KNOBS; ++i) output_fx.knobs[i] = output_knobs[output_mode][i] * 256;
    }
    unsigned mode = output_fx.active;
    if (!mode) return;

    int32_t values[FX_KNOBS];
    for (unsigned i = 0; i < FX_KNOBS; ++i) {
        output_fx.knobs[i] = slew(output_fx.knobs[i], output_knobs[mode][i] * 256, 2);
        values[i] = (output_fx.knobs[i] + 128) >> 8;
    }
    int32_t steps[HALL_LINES];
    int32_t tape_target[2], regen = values[FX_REGEN] * 250;
    int32_t hall_feedback = 0, damping = 0, fade_step = mode == output_mode ? 1 : -1;
    unsigned shatter_delay = 0, pulse_len = 0;
    switch (mode) {
    case OUTPUT_TAPE: {
        /* Higher motor speed gives shorter delay at the two playback heads. */
        unsigned speed = tape_speed((unsigned)values[FX_TIME]);
        tape_target[0] = (int32_t)(10584u * 256u * 100u / speed);
        tape_target[1] = (int32_t)(14553u * 256u * 100u / speed);
        for (unsigned j = 0; j < 2; ++j)
            if (!output_fx.lag[j]) output_fx.lag[j] = tape_target[j];
        break;
    }
    case OUTPUT_HALL: {
        static const uint16_t lengths[HALL_LINES] = {1423, 1723, 2237, 2671, 3079, 3557, 4217, 5023};
        output_fx.phase += 22301u * n;
        output_fx.flutter += 38719u * n;
        for (unsigned j = 0; j < HALL_LINES; ++j) {
            uint32_t phase = j & 1u ? output_fx.phase : output_fx.flutter;
            int32_t wave = sine(phase + j * 0x9e3779b9u);
            int32_t lag = (int32_t)lengths[j] * 65536 + wave * values[FX_DETAIL] / 4;
            if (!output_fx.lag[j]) output_fx.lag[j] = lag;
            steps[j] = (lag - output_fx.lag[j]) / (int32_t)n;
        }
        hall_feedback = 15800 + values[FX_TIME] * 130;
        damping = 233 - values[FX_REGEN] * 3 / 2;
        break;
    }
    case OUTPUT_SHATTER: {
        unsigned quarter = FS * 60u / bpm;
        unsigned grid = shatter_grid((unsigned)output_knobs[mode][FX_TIME]);
        /* Glide between delay settings. Each one settles on a tempo division. */
        shatter_delay = (unsigned)bound((int32_t)(quarter * grid / 16u), 80, DELAY_SIZE - 2);
        pulse_len = quarter / 4u;
        if (output_sync) {
            output_fx.pulse = output_fx.beat = 0;
            output_sync = 0;
        }
        break;
    }
    }
    for (unsigned i = 0; i < n; ++i) {
        int32_t wet[2];
        int32_t *in = out + 2 * i;
        if (mode == OUTPUT_TAPE)
            tape_sample(in, wet, tape_target, regen, values[FX_DETAIL]);
        else if (mode == OUTPUT_HALL)
            hall_sample(in, wet, steps, hall_feedback, damping);
        else {
            if (!output_fx.lag[0]) output_fx.lag[0] = (int32_t)shatter_delay * 256;
            output_fx.lag[0] = slew(output_fx.lag[0], (int32_t)shatter_delay * 256, 11);
            shatter_sample(in, wet, (unsigned)output_fx.lag[0], pulse_len, regen, values[FX_DETAIL]);
        }
        output_fx.fade = bound(output_fx.fade + fade_step, 0, 256);
        int32_t mix = (values[FX_MIX] * output_fx.fade + 128) >> 8;
        for (unsigned j = 0; j < 2; ++j)
            in[j] += (soft_limit(wet[j]) - in[j]) * mix / 127;
        output_fx.head = (output_fx.head + 1u) & (DELAY_SIZE - 1);
        if (output_fx.filled < DELAY_SIZE) ++output_fx.filled;
    }
}

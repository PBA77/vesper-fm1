/* SPDX-License-Identifier: GPL-3.0-only */
#define APP_NAME "VESPER"
#define VESPER_USB_PRODUCT 1
#define STORE_MAGIC 0x52505356u  /* VSPR */
#define FM1_USB_PRE_MASTER 1
#define HALF_FRAMES 128u
#define CV_MAX (240u * 64u)
static void poll_notes(void);
#define LCD_IDLE poll_notes
#include "../firmware/src/platform.c"
#include "dsp.h"
#include "output_fx.h"
#include "master_filter.h"

enum { HOME, EFFECTS, ENVELOPE, SEQUENCER, OUTPUT_FX_PAGE, LAYERS_PAGE, FILTER_PAGE, SCENES_PAGE, PAGE_COUNT };
enum { STEPS = 8, REST = 128 };
typedef struct { uint8_t note, motion; } Step;
static Step pattern[STEPS];
static const Step initial_pattern[STEPS] = {
    {43, 35}, {REST, 96}, {50, 67}, {55, 115},
    {46, 20}, {REST, 118}, {53, 78}, {REST, 57},
};
static uint8_t page, running, recording, step_pos, cursor, gate_percent = 64;
static uint8_t seq_gate, ready, dirty = 1;
static int octave, bpm = 82;
static uint32_t next_step, gate_end;
#ifndef DINGHY_HOST
static uint32_t worker_jobs, audio_peak, audio_overruns, fx_peaks[OUTPUT_MODES];
#endif

#ifdef DINGHY_HOST
#define lock_audio() 0u
#define unlock_audio(flags) ((void)(flags))
#else
#define lock_audio() irq_save()
#define unlock_audio(flags) irq_restore(flags)
#endif

static uint8_t edit_layer, layer_mix, fx_lock;
static int32_t mix_q14;

#ifndef DINGHY_HOST
static void render_b(uint32_t n) { render_layer(&layers[1], n); }
#endif

static void app_audio(int32_t *out, uint32_t n)
{
    if (!ready) return;
#ifndef DINGHY_HOST
    uint32_t t0 = fm1_ticks();
    int second = fm1_cpu1_run(render_b, n);
#endif
    render_layer(&layers[0], n);
#ifndef DINGHY_HOST
    if (second && fm1_cpu1_wait() == 0) ++worker_jobs;
    else
#endif
        render_layer(&layers[1], n);

    int32_t target = ((int32_t)layer_mix * 16384 + 63) / 127;
    int32_t start = mix_q14;
    for (unsigned i = 0; i < n; ++i) {
        int32_t blend = start + (((target - start) * (int32_t)(i + 1)) >> 7);
        int32_t dry_a = layers[0].dry_out[i] * (192 - layers[0].render.wet) >> 7;
        int32_t dry_b = layers[1].dry_out[i] * (192 - layers[1].render.wet) >> 7;
        for (unsigned ch = 0; ch < 2; ++ch) {
            unsigned k = 2 * i + ch;
            int32_t a = soft_limit(dry_a + layers[0].texture_out[k]);
            int32_t b = soft_limit(dry_b + layers[1].texture_out[k]);
            out[k] = a + (((b - a) * blend) >> 14);
        }
    }
    mix_q14 = target;
    filter_lowpass(out, n);
    render_output_fx(out, n, (unsigned)bpm);
    filter_lowcut(out, n);
#ifndef DINGHY_HOST
    uint32_t ticks = fm1_ticks() - t0;
    if (ticks > audio_peak) audio_peak = ticks;
    if (ticks > fx_peaks[output_fx.active]) fx_peaks[output_fx.active] = ticks;
    if (ticks > (24000000u / FS) * n) ++audio_overruns;
#endif
}

static void load_patch(unsigned which, unsigned id)
{
    const Patch *patch = &patches[id];
    uint32_t flags = lock_audio();
    Layer *layer = &layers[which];
    layer->preset = (uint8_t)id;
    for (unsigned i = 0; i < PARAMETERS; ++i)
        layer->params[i] = patch->values[i];
    if (which == 0 && !fx_lock && patch->output >= 0) {
        output_mode = (uint8_t)patch->output;
        for (unsigned i = 0; i < FX_KNOBS; ++i)
            output_knobs[output_mode][i] = patch->output_values[i];
    }
    unlock_audio(flags);
    dirty = 1;
}

static void browse_patch(unsigned which, int turn)
{
    unsigned current = layers[which].preset;
    unsigned next = (unsigned)bound((int)current + turn, 0, PATCH_COUNT - 1);
    if (next != current) load_patch(which, next);
}

static void set_parameter(unsigned which, unsigned index, int value)
{
    uint32_t flags = lock_audio();
    layers[which].params[index] = (uint8_t)bound(value, 0, 127);
    unlock_audio(flags);
    dirty = 1;
}

static void set_output_mode(unsigned mode)
{
    uint32_t flags = lock_audio();
    output_mode = (uint8_t)mode;
    unlock_audio(flags);
    dirty = 1;
}

static void set_output_knob(unsigned index, int value)
{
    if (!output_mode) return;
    uint32_t flags = lock_audio();
    output_knobs[output_mode][index] = (uint8_t)bound(value, 0, 127);
    unlock_audio(flags);
    dirty = 1;
}

static void set_filter_knob(unsigned index, int value)
{
    filter_knobs[index] = (uint8_t)bound(value, 0, 127);
    dirty = 1;
}

static void held_note(unsigned source, unsigned note, unsigned velocity)
{
    for (unsigned i = 0; i < 2; ++i) {
        if (velocity) voice_on(&layers[i], source, note, velocity);
        else voice_off(&layers[i], source, note);
    }
}

static void set_layer_mix(int value)
{
    layer_mix = (uint8_t)bound(value, 0, 127);
    dirty = 1;
}

static void note_event(unsigned source, unsigned note, unsigned velocity)
{
    uint32_t flags = lock_audio();
    held_note(source, note, velocity);
    unlock_audio(flags);
}

static void step_write(unsigned note)
{
    pattern[cursor].note = (uint8_t)note;
    if (recording) cursor = (cursor + 1u) % STEPS;
    dirty = 1;
}

static void transport(int play)
{
    uint32_t flags = lock_audio();
    held_note(SEQ_SOURCE, REST, 0);
    motion = 64;
    if (play) output_sync = 1;
    unlock_audio(flags);
    running = !!play;
    seq_gate = 0;
    step_pos = STEPS - 1;
    next_step = fm1_ms;
    fm1_led_key(BTN_PLAY, running);
    dirty = 1;
}

static void sequence_tick(void)
{
    if (!running) return;
    uint32_t now = fm1_ms;
    if (seq_gate && (int32_t)(now - gate_end) >= 0) {
        note_event(SEQ_SOURCE, REST, 0);
        seq_gate = 0;
    }
    if ((int32_t)(now - next_step) < 0) return;
    uint32_t length = 30000u / (uint32_t)bpm;    /* eight 1/8 notes */
    if (now - next_step >= length) next_step = now;
    step_pos = (step_pos + 1u) % STEPS;
    const Step *step = &pattern[step_pos];
    uint32_t flags = lock_audio();
    held_note(SEQ_SOURCE, REST, 0);
    motion = step->motion;
    if (step->note < REST) held_note(SEQ_SOURCE, step->note, 79 + step->motion / 3);
    unlock_audio(flags);
    seq_gate = step->note < REST;
    gate_end = next_step + length * gate_percent / 100u;
    next_step += length;
    dirty = 1;
}

static void poll_notes(void)
{
    if (!ready) return;
    static uint32_t previous;
    static uint8_t key_pitch[KEY_COUNT];
    uint32_t keys;
    uint32_t pressed = fm1_input_note_snapshot(&keys);
    uint32_t down = pressed | (keys & ~previous);
    uint32_t up = previous & (pressed | ~keys);
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        uint32_t bit = 1u << i;
        if (!((down | up) & bit)) continue;
        if (up & bit) {
            note_event(KEY_SOURCE, key_pitch[i], 0);
            midi_send(0x80, key_pitch[i], 0);
        }
        if (down & bit) {
            unsigned note = (unsigned)(53 + (int)i + 12 * octave);
            key_pitch[i] = (uint8_t)note;
            note_event(KEY_SOURCE, note, 112);
            midi_send(0x90, note, 112);
            if (recording) step_write(note);
            if (!(keys & bit)) {
                note_event(KEY_SOURCE, note, 0);
                midi_send(0x80, note, 0);
            }
        }
        fm1_led_key(KEY_LED(i), (keys & bit) != 0);
    }
    previous = keys;

    uint8_t status, a, b;
    int source;
    while ((source = midi_get(&status, &a, &b)) != 0) {
        switch (status) {                     /* MIDI channel 1, USB or TRS */
        case 0x80: note_event(source, a, 0); break;
        case 0x90:
            note_event(source, a, b);
            if (b && recording) step_write(a);
            break;
        case 0xb0:
            if (a >= 16 && a <= 27) set_parameter(0, a - 16u, b);
            if (a == 28 && b < OUTPUT_MODES) set_output_mode(b);
            if (a >= 29 && a <= 32) set_output_knob(a - 29u, b);
            if (a == 33 && b < PATCH_COUNT) load_patch(1, b);
            if (a == 34) set_layer_mix(b);
            if (a >= 35 && a <= 38) set_filter_knob(a - 35u, b);
            if (a >= 40 && a <= 51) set_parameter(1, a - 40u, b);
            if (a == 120 || a == 123) note_event(source, REST, 0);
            break;
        case 0xc0:
            if (a < PATCH_COUNT) load_patch(0, a);
            break;
        case 0xfa: transport(1); break;
        case 0xfc: transport(0); break;
        }
    }
}

#ifndef DINGHY_HOST
static void pack21(uint8_t *dest, uint32_t value)
{
    for (unsigned i = 0; i < 3; ++i) {
        dest[i] = value & 127u;
        value >>= 7;
    }
}

static int vale_frame(const uint8_t *frame, uint32_t n)
{
    static const uint8_t prefix[] = {0x7d, 'V', 'S'};
    if (n < 4 || memcmp(frame, prefix, sizeof prefix)) return 0;
    if (frame[3] == 3 && n == 5 && frame[4] < PATCH_COUNT) {
        uint8_t response[24] = {0xf0, 0x7d, 'V', 'S', 0x43, PATCH_COUNT - 1, frame[4]};
        const char *name = patches[frame[4]].name;
        for (unsigned i = 0; i < 16 && name[i]; ++i) response[7 + i] = name[i];
        response[23] = 0xf7;
        ota_wire_send(response, sizeof response);
        return 1;
    }
    if (n != 4) return 0;
    if (frame[3] == 5) {
        uint8_t response[10] = {0xf0, 0x7d, 'V', 'S', 0x45};
        memcpy(response + 5, filter_knobs, FILTER_CONTROLS);
        response[9] = 0xf7;
        ota_wire_send(response, sizeof response);
        return 1;
    }
    if (frame[3] == 4) {
        uint8_t response[20] = {0xf0, 0x7d, 'V', 'S', 0x44, layers[1].preset, layer_mix};
        memcpy(response + 7, layers[1].params, PARAMETERS);
        response[19] = 0xf7;
        ota_wire_send(response, sizeof response);
        return 1;
    }
    if (frame[3] == 2) {
        uint8_t response[24] = {0xf0, 0x7d, 'V', 'S', 0x42};
        uint32_t flags = lock_audio();
        response[5] = output_mode;
        response[6] = output_fx.active;
        memcpy(response + 7, output_knobs[output_mode], FX_KNOBS);
        for (unsigned i = 0; i < OUTPUT_MODES; ++i) pack21(response + 11 + 3 * i, fx_peaks[i]);
        unlock_audio(flags);
        response[23] = 0xf7;
        ota_wire_send(response, sizeof response);
        return 1;
    }
    if (frame[3] != 1) return 0;
    uint8_t packet[32] = {0xf0, 0x7d, 'V', 'S', 0x41};
    uint32_t flags = lock_audio();
    packet[5] = fm1_c1_on;
    packet[6] = fm1_c1_gave_up;
    for (unsigned i = 0; i < VOICES; ++i)
        packet[7] += layers[0].voices[i].velocity != 0;
    pack21(packet + 8, worker_jobs);
    pack21(packet + 11, audio_peak);
    pack21(packet + 14, audio_overruns);
    unlock_audio(flags);
    packet[17] = running;
    packet[18] = step_pos;
    packet[19] = layers[0].preset;
    memcpy(packet + 20, layers[0].params, PARAMETERS);
    uint8_t response[sizeof packet + 1];
    memcpy(response, packet, sizeof packet);
    response[sizeof packet] = 0xf7;
    ota_wire_send(response, sizeof response);
    return 1;
}
#endif

#include "scenes.h"

static void controls(void)
{
    uint32_t released;
    uint32_t buttons = fm1_input_edges(&released);
    if (buttons & (1u << BTN_OCT_DOWN)) {
        octave = bound(octave - 1, -2, 2);
        dirty = 1;
    }
    if (buttons & (1u << BTN_OCT_UP)) {
        octave = bound(octave + 1, -2, 2);
        dirty = 1;
    }
    int program = fm1_enc_take(ENC_PRESETS);
    if (program) browse_patch(edit_layer, program);
    int section = fm1_enc_take(ENC_ALGORITHM);
    if (section) page = (uint8_t)bound(page + section, HOME, PAGE_COUNT - 1);
    if (buttons & ((1u << BTN_HOME) | (1u << BTN_LFO))) page = HOME;
    if (buttons & (1u << BTN_FX)) page = EFFECTS;
    if (buttons & (1u << BTN_ENV)) page = ENVELOPE;
    if (buttons & (1u << BTN_SEQ)) page = SEQUENCER;
    if (buttons & (1u << BTN_ARP)) page = LAYERS_PAGE;
    if (buttons & (1u << BTN_GLO)) page = page == OUTPUT_FX_PAGE ? FILTER_PAGE : OUTPUT_FX_PAGE;
    if (buttons & (1u << BTN_SAVE)) {
        if (page == SCENES_PAGE) scene_status = save_scene();
        else { page = SCENES_PAGE; scene_status = 0; }
    }
    if (buttons & (1u << BTN_PLAY)) transport(!running);
    if (buttons & (1u << BTN_REC)) {
        page = SEQUENCER;
        recording ^= 1u;
        fm1_led_key(BTN_REC, recording);
    }
    if (buttons & (1u << BTN_EDIT)) {
        if (page == SEQUENCER) step_write(REST);
        if (page == OUTPUT_FX_PAGE) fx_lock ^= 1u;
    }
    if (buttons || section) dirty = 1;

    int select = fm1_enc_take(ENC_SELECT);
    if (page == SCENES_PAGE) {
        if (select) {
            scene_slot = (unsigned)bound((int)scene_slot + select, 0, USER_SCENES);
            scene_status = 0;
            dirty = 1;
        }
        if (buttons & (1u << BTN_SEL)) scene_status = recall_scene();
    } else select += (buttons >> BTN_SEL) & 1u;
    if (select && page == SEQUENCER) {
        cursor = (uint8_t)((cursor + select) & (STEPS - 1));
        dirty = 1;
    }
    if (select && page == OUTPUT_FX_PAGE) {
        unsigned mode = (unsigned)((output_mode + select) % OUTPUT_MODES + OUTPUT_MODES) % OUTPUT_MODES;
        set_output_mode(mode);
    }
    for (unsigned i = 0; i < 4; ++i) {
        int turn = fm1_enc_take(ENC_KNOB1 + i);
        if (!turn) continue;
        if (page == SCENES_PAGE) continue;
        if (page == LAYERS_PAGE) {
            if (i < 2) browse_patch(i, turn);
            else if (i == 2) set_layer_mix(layer_mix + turn * 2);
            else { edit_layer = turn > 0; dirty = 1; }
        } else if (page == FILTER_PAGE) {
            set_filter_knob(i, filter_knobs[i] + turn * 2);
        } else if (page == OUTPUT_FX_PAGE) {
            set_output_knob(i, output_knobs[output_mode][i] + turn * 2);
        } else if (page != SEQUENCER) {
            unsigned index = page * 4u + i;
            set_parameter(edit_layer, index, layers[edit_layer].params[index] + turn * 2);
        } else {
            Step *step = &pattern[cursor];
            switch (i) {
            case 0: {
                uint32_t flags = lock_audio();
                bpm = bound(bpm + turn, 40, 220);
                unlock_audio(flags);
                break;
            }
            case 1: gate_percent = (uint8_t)bound(gate_percent + turn * 2, 10, 98); break;
            case 2: step->note = (uint8_t)bound((step->note == REST ? 47 : step->note) + turn, 0, 127); break;
            case 3: step->motion = (uint8_t)bound(step->motion + turn * 2, 0, 127); break;
            }
            dirty = 1;
        }
    }
}

#define BACKGROUND RGB(6, 18, 16)
#define PANEL_RIM RGB(43, 74, 59)
#define CARD RGB(15, 34, 28)
#define MUTED RGB(166, 192, 170)
#define PAPER RGB(239, 248, 219)
#define MOSS RGB(195, 234, 133)
#define GOLD RGB(249, 191, 118)

static void panel_background(unsigned y, unsigned height)
{
    cv_begin(240, height, BACKGROUND);
    const uint8_t *art = panel_art + y * 120;
    for (unsigned i = 0; i < height * 120; ++i) {
        uint8_t pixels = art[i];
        cv_px[2 * i] = panel_palette[pixels >> 4];
        cv_px[2 * i + 1] = panel_palette[pixels & 15u];
    }
}

static void panel_round(int x, int y, int width, int height, uint16_t color)
{
    cv_rect(x + 5, y, width - 10, 1, color);
    cv_rect(x + 2, y + 1, width - 4, height - 2, color);
    cv_rect(x, y + 4, width, height - 8, color);
    cv_rect(x + 5, y + height - 1, width - 10, 1, color);
}

static void number(char buf[4], unsigned value)
{
    unsigned offset = 0;
    if (value >= 100) buf[offset++] = '0' + value / 100;
    if (value >= 10) buf[offset++] = '0' + value / 10 % 10;
    buf[offset++] = '0' + value % 10;
    buf[offset] = 0;
}

static void note_name(char buf[5], unsigned value)
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (value == REST) {
        memcpy(buf, "Rest", 5);
        return;
    }
    const char *name = names[value % 12u];
    unsigned index = 0;
    while (*name) buf[index++] = *name++;
    unsigned note_octave = value / 12;
    if (!note_octave) buf[index++] = '-';
    buf[index++] = note_octave ? '0' + note_octave - 1u : '1';
    buf[index] = 0;
}

static void speed_name(char value[8], unsigned knob)
{
    unsigned speed = tape_speed(knob);
    value[0] = '0' + speed / 100u;
    value[1] = '.';
    value[2] = '0' + speed / 10u % 10u;
    value[3] = '0' + speed % 10u;
    value[4] = 'x';
    value[5] = 0;
}

static void panel_draw(void)
{
    static const char *const pages[] = {"Texture", "Resonators", "Envelope", "Sequencer"};
    static const char *const labels[][4] = {
        {"FM", "CLOUD", "RING", "DRIFT"}, {"TUNE", "DAMP", "SPACE", "WET"},
        {"ATTACK", "RELEASE", "TONE", "EXCITE"}, {"BPM", "GATE %", "NOTE", "MOTION"},
    };
    static const char *const divisions[] = {"1/64", "1/32", "3/64", "1/16", "5/64", "3/32", "7/64", "1/8"};
    static const char *const filter_labels[] = {"LOW CUT", "CUTOFF", "RESO", "DRIVE"};
    static const char *const effect_cells[] = {"OFF", "TAPE", "HALL", "SHATTER"};
    static const uint16_t accents[] = {MOSS, GOLD, RGB(149, 220, 218), RGB(233, 170, 214)};
    static uint8_t last_page = 255, last_mode = 255, last_lock;
    static uint32_t last_header = 0xffffffffu;
    static unsigned last_values[4];

    dirty = 0;
    unsigned current = page, mode = output_mode;
    unsigned is_fx = current == OUTPUT_FX_PAGE;
    unsigned changed = current != last_page || (is_fx && (mode != last_mode || fx_lock != last_lock));
    uint16_t accent = is_fx ? accents[mode] : MOSS;
    unsigned preset = layers[edit_layer].preset;
    uint32_t header = ((uint32_t)edit_layer << 15) | ((uint32_t)(octave + 2) << 9) | ((uint32_t)preset << 2) | (recording << 1) | running;
    if (header != last_header) {
        last_header = header;
        panel_background(0, 55);
        cv_text(12, 4, &FONT_L, APP_NAME, PAPER);
        cv_text(10, 37, &FONT_S, edit_layer ? "B" : "A", GOLD);
        cv_text(25, 37, &FONT_S, patches[preset].name, MOSS);
        const char *state = recording ? "REC" : running ? "PLAY" : "STOP";
        panel_round(172, 9, 55, 22, CARD);
        cv_text(199 - text_w(&FONT_S, state) / 2, 12, &FONT_S, state, recording ? GOLD : PAPER);
        char oct[] = "OCT +0";
        oct[4] = octave < 0 ? '-' : '+';
        oct[5] += octave < 0 ? -octave : octave;
        panel_round(160, 34, 67, 21, CARD);
        cv_text(193 - text_w(&FONT_S, oct) / 2, 36, &FONT_S, oct, MUTED);
        cv_blit(0, 0);
    }

    if (current == SCENES_PAGE) {
        panel_background(55, 32);
        cv_text(13, 8, &FONT_S, "SCENES", GOLD);
        cv_blit(0, 55);
        panel_background(87, 54);
        char user[] = "User 1";
        user[5] += (char)(scene_slot ? scene_slot - 1u : 0u);
        cv_text(13, 3, &FONT_S, scene_slot ? "USER MEMORY" : "FACTORY", MUTED);
        cv_text(13, 23, &FONT_S, scene_slot ? user : "Wood & Bow", PAPER);
        cv_blit(0, 87);
        panel_background(141, 54);
        cv_text(13, 3, &FONT_S, "Turn SELECT for slot", MUTED);
        cv_text(13, 25, &FONT_S, scene_slot ? "SEL load  /  SAVE write" : "SEL load", PAPER);
        cv_blit(0, 141);
        panel_background(195, 45);
        if (scene_status) cv_text(13, 12, &FONT_S, scene_status, GOLD);
        cv_blit(0, 195);
        last_page = current;
        return;
    }
    if (current == LAYERS_PAGE) {
        panel_background(55, 25);
        cv_text(13, 8, &FONT_S, "LAYERS", GOLD);
        cv_blit(0, 55);
        for (unsigned i = 0; i < 2; ++i) {
            panel_background(80 + 54 * i, 54);
            cv_text(13, 3, &FONT_S, i ? "2  PRESET B" : "1  PRESET A", MUTED);
            cv_text(13, 24, &FONT_S, patches[layers[i].preset].name, PAPER);
            cv_blit(0, 80 + 54 * i);
        }
        panel_background(188, 52);
        cv_text(13, 3, &FONT_S, "3  A/B MIX", GOLD);
        char value[4]; number(value, layer_mix);
        cv_text(13, 23, &FONT_S, value, PAPER);
        cv_text(131, 3, &FONT_S, "4  EDIT", MUTED);
        cv_text(131, 23, &FONT_S, edit_layer ? "Layer B" : "Layer A", PAPER);
        cv_blit(0, 188);
        last_page = current;
        return;
    }
    if (changed) {
        panel_background(55, 25);
        cv_rect(13, 4, 14, 1, accent);
        cv_text(13, 8, &FONT_S, is_fx ? output_names[mode] : current == FILTER_PAGE ? "FILTER" : pages[current], accent);
        if (is_fx) {
            const char *lock_label = fx_lock ? "EDIT: LOCK ON" : "EDIT: LOCK OFF";
            cv_text(227 - text_w(&FONT_S, lock_label), 8, &FONT_S, lock_label, fx_lock ? GOLD : MUTED);
        }
        cv_blit(0, 55);
    }

    unsigned values[4] = {(unsigned)bpm, gate_percent, pattern[cursor].note, pattern[cursor].motion};
    if (is_fx) {
        for (unsigned i = 0; i < 4; ++i) values[i] = output_knobs[mode][i];
    } else if (current == FILTER_PAGE) {
        for (unsigned i = 0; i < 4; ++i) values[i] = filter_knobs[i];
    } else if (current != SEQUENCER) {
        for (unsigned i = 0; i < 4; ++i) values[i] = layers[edit_layer].params[current * 4u + i];
    }
    for (unsigned row = 0; row < 2; ++row) {
        unsigned index = row * 2u;
        if (!changed && values[index] == last_values[index] && values[index + 1u] == last_values[index + 1u]) continue;
        unsigned y = 80 + 58 * row;
        panel_background(y, 58);
        if (is_fx && !mode) {
            if (!row) {
                cv_text(14, 14, &FONT_S, "Turn SELECT", PAPER);
                cv_text(14, 33, &FONT_S, "to choose an effect", MUTED);
            }
        } else {
            for (unsigned col = 0; col < 2; ++col) {
                unsigned i = index + col;
                int x = 13 + 109 * (int)col;
                char value[8];
                const char *text = value;
                if (current == SEQUENCER && i == 2) note_name(value, values[i]);
                else if (is_fx && mode == OUTPUT_TAPE && i == FX_TIME) speed_name(value, values[i]);
                else if (is_fx && mode == OUTPUT_SHATTER && i == FX_TIME) text = divisions[shatter_grid(values[i]) - 1u];
                else if (current == FILTER_PAGE && ((i == LOW_CUT && !values[i]) || (i == CUTOFF && values[i] == 127))) text = "OFF";
                else number(value, values[i]);
                panel_round(x, 2, 99, 53, PANEL_RIM);
                panel_round(x + 1, 3, 97, 51, CARD);
                cv_text(x + 9, 6, &FONT_S, is_fx ? output_labels[mode][i] : current == FILTER_PAGE ? filter_labels[i] : labels[current][i], MUTED);
                const felucca_font_t *font = text_w(&FONT_L, text) > 85 ? &FONT_S : &FONT_L;
                cv_text(x + 8, font == &FONT_L ? 18 : 28, font, text, PAPER);
                if (current != SEQUENCER) {
                    cv_rect(x + 9, 50, 80, 1, PANEL_RIM);
                    cv_rect(x + 9, 50, (int)(80 * values[i] / 127), 1, accent);
                }
            }
        }
        last_values[index] = values[index];
        last_values[index + 1u] = values[index + 1u];
        cv_blit(0, y);
    }

    panel_background(196, 44);
    if (is_fx) {
        for (unsigned i = 0; i < OUTPUT_MODES; ++i) {
            int x = 13 + 54 * (int)i;
            const char *label = effect_cells[i];
            panel_round(x, 11, 51, 24, i == mode ? PANEL_RIM : CARD);
            cv_text(x + (51 - text_w(&FONT_S, label)) / 2, 15, &FONT_S, label, i == mode ? accent : MUTED);
        }
    } else if (current == FILTER_PAGE) {
        cv_text(13, 15, &FONT_S, "A+B   MASTER FILTER", MUTED);
    } else {
        for (unsigned i = 0; i < STEPS; ++i) {
            int x = 13 + 27 * (int)i;
            int height = 4 + pattern[i].motion / 10;
            uint16_t color = running && step_pos == i ? MOSS : pattern[i].note == REST ? BACKGROUND : MUTED;
            panel_round(x, 11, 24, 23, CARD);
            cv_rect(x + 4, 31 - height, 16, height, color);
            if (current == SEQUENCER && i == cursor) cv_rect(x + 3, 33, 18, 2, GOLD);
        }
    }
    cv_blit(0, 196);
    last_page = (uint8_t)current;
    last_mode = (uint8_t)mode;
    last_lock = fx_lock;
}

static void app_main(void)
{
    memcpy(pattern, initial_pattern, sizeof pattern);
    for (unsigned l = 0; l < 2; ++l) {
        Layer *layer = &layers[l];
        layer->memory = &texture_memory[l];
        layer->root = 48;
        layer->voice_rng = l ? 0x984d3bc7u : 0xa680d57du;
        layer->motion_smooth = 64 * 256;
        load_patch(l, l ? 5 : 0);
        for (unsigned i = 0; i < PARAMETERS; ++i)
            layer->smooth[i] = layer->params[i] * 256;
    }
    ready = 1;
    for (;;) {
        platform_poll();
        controls();
        poll_notes();
        sequence_tick();
        if (dirty) panel_draw();
    }
}

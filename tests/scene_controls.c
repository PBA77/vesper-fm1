/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise the panel handlers and Vesper's scene format with the platform RAM store. */
#include <assert.h>
#define main host_instrument_main
#include "../vesper/app.c"
#undef main

static void press(unsigned button)
{
    host_edges = 1u << button;
    controls();
}

static void turn(unsigned encoder, int steps)
{
    host_enc[encoder] = steps;
    controls();
}

static void check_browse_limits(void)
{
    press(BTN_HOME);
    turn(ENC_PRESETS, -100);
    set_parameter(0, FM, 119);
    turn(ENC_PRESETS, -1);
    assert(layers[0].params[FM] == 119);

    turn(ENC_PRESETS, 100);
    set_parameter(0, FM, 118);
    turn(ENC_PRESETS, 1);
    assert(layers[0].params[FM] == 118);

    press(BTN_ARP);
    turn(ENC_KNOB2, 100);
    set_parameter(1, SPACE, 117);
    turn(ENC_KNOB2, 1);
    assert(layers[1].params[SPACE] == 117);
    turn(ENC_KNOB2, -100);
    set_parameter(1, SPACE, 116);
    turn(ENC_KNOB2, -1);
    assert(layers[1].params[SPACE] == 116);
}

static void check_fx_lock(void)
{
    press(BTN_GLO);
    assert(page == OUTPUT_FX_PAGE && !fx_lock);
    press(BTN_EDIT);
    set_output_mode(OUTPUT_SHATTER);
    set_output_knob(FX_TIME, 103);
    load_patch(0, 15);  /* Low Lantern defaults to bypass. */
    assert(output_mode == OUTPUT_SHATTER && output_knobs[output_mode][FX_TIME] == 103);
    press(BTN_EDIT);
    load_patch(0, 15);
    assert(output_mode == OUTPUT_OFF);
    load_patch(1, 5);
    assert(output_mode == OUTPUT_OFF);
}

static void check_scene_storage(void)
{
    press(BTN_SAVE);
    assert(page == SCENES_PAGE && scene_slot == 0);
    press(BTN_SEL);
    assert(layers[0].preset == 19 && layers[1].preset == 16 && layer_mix == 54);
    turn(ENC_SELECT, 1);
    SceneRecord record;
    assert(read_scene(scene_slot, &record) < 0);

    set_parameter(0, FM, 31);
    set_parameter(1, SPACE, 25);
    set_layer_mix(89);
    set_filter_knob(CUTOFF, 64);
    set_output_mode(OUTPUT_TAPE);
    set_output_knob(FX_MIX, 23);
    bpm = 146;
    gate_percent = 78;
    pattern[2] = (Step){65, 106};
    Scene expected;
    capture_scene(&expected);

    transport(1);
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) < 0);
    transport(0);
    note_event(1, 60, 100);
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) < 0);
    note_event(1, 60, 0);
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) == 0);
    unsigned generation = record.generation;
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) == 0 && record.generation == generation);

    turn(ENC_SELECT, -1);
    press(BTN_SEL);  /* Replace the live state with the factory scene. */
    turn(ENC_SELECT, 1);
    press(BTN_SEL);
    Scene recalled;
    capture_scene(&recalled);
    assert(!memcmp(&expected, &recalled, sizeof expected));

    set_layer_mix(92);
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) == 1 && record.scene.mix == 92);
    /* Both an unknown version and an out-of-range program must fall back. */
    record.version = SCENE_VERSION + 1;
    assert(blob_save(1, &record, sizeof record) == 0);
    press(BTN_SEL);
    assert(layer_mix == 89);
    record.version = SCENE_VERSION;
    record.scene.preset[1] = 255;
    assert(blob_save(1, &record, sizeof record) == 0);
    press(BTN_SEL);
    capture_scene(&recalled);
    assert(!memcmp(&expected, &recalled, sizeof expected));

    turn(ENC_SELECT, 100);
    assert(scene_slot == USER_SCENES);
    press(BTN_SAVE);
    assert(read_scene(scene_slot, &record) == 0);
    fx_lock = 1;
    turn(ENC_SELECT, -100);
    press(BTN_SEL);
    assert(fx_lock && output_mode == OUTPUT_OFF);
}

int main(void)
{
    memcpy(pattern, initial_pattern, sizeof pattern);
    load_patch(0, 0);
    load_patch(1, 5);
    ready = 1;
    check_browse_limits();
    check_fx_lock();
    check_scene_storage();
    puts("Scene and browse controls passed");
    return 0;
}

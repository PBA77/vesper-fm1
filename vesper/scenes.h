/* SPDX-License-Identifier: GPL-3.0-only */
/* Scene 0 is factory ROM. Each user scene alternates between two one-sector
 * blobs. The platform commits the CRC header last, after the payload. */
enum { USER_SCENES = 4, SCENE_VERSION = 1 };
_Static_assert(2 * USER_SCENES <= NBLOB, "scene copies must fit in the store");

typedef struct {
    uint8_t preset[2], params[2][PARAMETERS], mix;
    uint8_t filter[FILTER_CONTROLS], effect, effect_params[FX_KNOBS];
    Step steps[STEPS];
    uint8_t tempo, gate;
} Scene;

typedef struct {
    uint32_t generation;
    uint8_t version, reserved;
    Scene scene;
} SceneRecord;
_Static_assert(sizeof(SceneRecord) == 60, "scene v1 layout changed");

static unsigned scene_slot;
static const char *scene_status;

static void capture_scene(Scene *scene)
{
    for (unsigned l = 0; l < 2; ++l) {
        scene->preset[l] = layers[l].preset;
        memcpy(scene->params[l], layers[l].params, PARAMETERS);
    }
    scene->mix = layer_mix;
    memcpy(scene->filter, filter_knobs, FILTER_CONTROLS);
    scene->effect = output_mode;
    memcpy(scene->effect_params, output_knobs[output_mode], FX_KNOBS);
    memcpy(scene->steps, pattern, sizeof pattern);
    scene->tempo = (uint8_t)bpm;
    scene->gate = gate_percent;
}

static void factory_scene(Scene *scene)
{
    /* Stable MIDI program numbers: Hollow Marimba and Cinder Cello. */
    *scene = (Scene){.preset = {19, 16}, .mix = 54, .filter = {0, 127, 0, 0},
                     .effect = OUTPUT_OFF, .tempo = 82, .gate = 64};
    for (unsigned l = 0; l < 2; ++l)
        memcpy(scene->params[l], patches[scene->preset[l]].values, PARAMETERS);
    memcpy(scene->steps, initial_pattern, sizeof initial_pattern);
}

static int scene_valid(const SceneRecord *record)
{
    const Scene *s = &record->scene;
    if (record->version != SCENE_VERSION || record->reserved ||
        s->preset[0] >= PATCH_COUNT || s->preset[1] >= PATCH_COUNT ||
        s->mix > 127 || s->effect >= OUTPUT_MODES ||
        s->tempo < 40 || s->tempo > 220 || s->gate < 10 || s->gate > 98) return 0;
    for (unsigned l = 0; l < 2; ++l)
        for (unsigned i = 0; i < PARAMETERS; ++i)
            if (s->params[l][i] > 127) return 0;
    for (unsigned i = 0; i < FILTER_CONTROLS; ++i)
        if (s->filter[i] > 127) return 0;
    for (unsigned i = 0; i < FX_KNOBS; ++i)
        if (s->effect_params[i] > 127) return 0;
    for (unsigned i = 0; i < STEPS; ++i)
        if (s->steps[i].note > REST || s->steps[i].motion > 127) return 0;
    return 1;
}

/* Return the newest valid copy, including after the generation wraps. */
static int read_scene(unsigned slot, SceneRecord *record)
{
    int selected = -1;
    for (unsigned copy = 0; copy < 2; ++copy) {
        unsigned index = (slot - 1u) * 2u + copy;
        SceneRecord candidate;
        if (blob_load(index, &candidate, sizeof candidate) || !scene_valid(&candidate)) continue;
        if (selected < 0 || (int32_t)(candidate.generation - record->generation) > 0) {
            *record = candidate;
            selected = (int)copy;
        }
    }
    return selected;
}

static const char *recall_scene(void)
{
    SceneRecord record;
    if (!scene_slot) factory_scene(&record.scene);
    else if (read_scene(scene_slot, &record) < 0) return "Empty or invalid slot";

    const Scene *scene = &record.scene;
    uint32_t flags = lock_audio();
    for (unsigned l = 0; l < 2; ++l) {
        layers[l].preset = scene->preset[l];
        memcpy(layers[l].params, scene->params[l], PARAMETERS);
    }
    layer_mix = scene->mix;
    memcpy(filter_knobs, scene->filter, FILTER_CONTROLS);
    output_mode = scene->effect;
    memcpy(output_knobs[output_mode], scene->effect_params, FX_KNOBS);
    memcpy(pattern, scene->steps, sizeof pattern);
    bpm = scene->tempo;
    gate_percent = scene->gate;
    unlock_audio(flags);
    return "Scene loaded";
}

static const char *save_scene(void)
{
    if (!scene_slot) return "Factory: read only";
    if (running) return "Stop SEQ to save";
    for (unsigned l = 0; l < 2; ++l)
        for (unsigned i = 0; i < VOICES; ++i)
            if (layers[l].voices[i].velocity) return "Release notes to save";

    SceneRecord current = {.version = SCENE_VERSION};
    capture_scene(&current.scene);
    SceneRecord previous;
    int copy = read_scene(scene_slot, &previous);
    if (copy >= 0) {
        if (!memcmp(&previous.scene, &current.scene, sizeof(Scene))) return "Scene saved";
        current.generation = previous.generation + 1u;
    }
    unsigned target = (scene_slot - 1u) * 2u + (copy == 0);
    if (blob_save(target, &current, sizeof current) ||
        blob_load(target, &previous, sizeof previous) ||
        memcmp(&current, &previous, sizeof current)) return "Save failed";
    return "Scene saved";
}

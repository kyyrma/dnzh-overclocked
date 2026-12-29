#ifndef MODEL_H
#define MODEL_H

#include "common.h"

#define GLTF_UNITS_PER_METRE 100.0f
/* Game model space reverses glTF's Y (up) and Z (towards the viewer). */
#define GLTF_AXIS_SIGN(axis) (((axis) == 0) ? 1.0f : -1.0f)

typedef struct Model Model;

typedef enum {
    PROP_UNTYPED, PROP_USE, PROP_SWITCH, PROP_CONTAINER, PROP_HEAL, PROP_TOILET
} PropType;
typedef enum {
    LOOT_DEFAULT, LOOT_RANDOM, LOOT_HEALTH, LOOT_AMMO
} PropLoot;
typedef enum {
    PROP_SOUND_ON, PROP_SOUND_OFF, PROP_SOUND_USE, PROP_DUKETALK,
    PROP_SOUND_RUNNING, PROP_SOUND_HEAL, PROP_SOUND_EMPTY, PROP_DUKETALK_EMPTY, PROP_EVENT_COUNT
} PropEvent;

typedef struct {
    const struct Sample *wave;
    u32 id, number;
    char subtitle[97];
} PropSound;

typedef struct PropChoices {
    PropSound *items;
    s32 count;
} PropChoices;

typedef struct {
    PropType type;
    PropLoot loot;
    s16 health, charges, delay;
    PropChoices sounds[PROP_EVENT_COUNT];
} PropProperties;

typedef enum {
    MARKER_HAND,
    MARKER_MUZZLE,
    MARKER_ARMS,
    MARKER_FOREGRIP,
    MARKER_FRONT_HAND,
    MARKER_EYE,
    MARKER_COVERS_FRONT_HAND,
    MARKER_BOWL,
    MARKER_COUNT,
} Marker;

/* An animated empty triggers a cue. Strength is the largest absolute scale on any axis
   during the pulse. At that peak, spread and spin are the absolute glTF X and Z scales
   divided by strength. */
typedef struct {
    const char *name;
    s32 node;
    f32 ticks, strength, spread, spin;
} ModelCue;

Model *model_load(const char *folder);
Model *model_load_limb(const char *folder);
bool model_present(const char *folder);
PropChoices model_tile_duketalk(const char *folder, const char *path);
void model_load_prop_properties(Model *model, const char *folder);
const PropProperties *model_prop_properties(const Model *model);
void model_get_bounds(const Model *model, f32 low[3], f32 high[3]);
Gfx *model_get_rest_list(const Model *model);
bool model_can_draw(s32 matrices);
Mtx *model_next_matrix(void);
/* A root node has parent -1. Pass -1 to model_place_node for the model origin. */
s32 model_get_parent(const Model *model, s32 node);
/* Follow the node's position and orientation without inheriting its scale.
   Returns false if any axis has zero length. */
bool model_place_node(Model *model, s32 node, s32 clip, f32 ticks, Matrix4f placed);
bool model_draw(Model *model, s32 clip, f32 ticks);
bool model_draw_limb(Model *model, bool damaged);
/* Life runs from 0 to 1 between the first and last scale keys that meet the cue threshold.
   A single qualifying key has life 0. */
typedef void (*ModelPartSetup)(const char *name, f32 life);
/* Calls setup before drawing each part in that interval. */
bool model_draw_parts(Model *model, s32 clip, f32 ticks, ModelPartSetup setup);
s32 model_find_clip(const Model *model, const char *name);
/* For "on", pick among the first 16 clips named "on" or starting with "on_" in file order. */
s32 model_find_clip_variant(const Model *model, const char *name, u32 pick);
const char *model_get_clip_name(const Model *model, s32 clip);
f32 model_get_clip_ticks(const Model *model, s32 clip);
s32 model_count_cues(const Model *model, s32 clip);
const ModelCue *model_get_cue(const Model *model, s32 clip, s32 index);
bool model_has_marker(const Model *model, Marker marker);
bool model_find_marker(const Model *model, Marker marker, f32 at[3]);
bool model_get_marker_motion(Model *model, Marker marker, s32 clip, f32 ticks, f32 moved[3], f32 *pitched);

#endif

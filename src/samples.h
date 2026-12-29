#ifndef SAMPLES_H
#define SAMPLES_H

#include "common.h"
#include "libmus.h"

#define SAMPLE_SECONDS_MAX 12

typedef struct Sample Sample;

/* Samples remain cached for the duration of the session. */
Sample *samples_load(const char *path);
/* stable across restores, outside the game's u16 sound numbers */
u32 samples_id(const Sample *sample);
s32 samples_ticks(const Sample *sample);
/* Use 1 for normal playback speed and gain. Pan ranges from -1 (left) to 1 (right). */
void samples_play(const Sample *sample, f32 pitch, f32 volume, f32 pan);
void samples_play_duketalk(const Sample *sample);
void samples_apply_interactions(void);

/* Prop voices survive in game state as handles, never sample pointers. */
typedef struct {
    musHandle bank;
    u32 wave;
} PropVoice;

PropVoice samples_play_prop(u32 id, s16 sprite);
bool samples_prop_playing(PropVoice voice);
void samples_stop_prop(PropVoice voice);
void samples_run_prop(PropVoice *voice, u32 id, s16 sprite);

/* Bound bank effects that have no matching switch-off event. */
void samples_limit_prop_sound(musHandle handle);

/* Called under the playback lock. */
void samples_advance_prop_sounds(s32 frames);
void samples_stop_prop_sounds(void);
void samples_stop_all(void);
void samples_mix(s16 *stereo, s32 frames);

#endif

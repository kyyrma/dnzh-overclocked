#ifndef DEMO_H
#define DEMO_H

#include <stdbool.h>
#include "levels.h"

#ifdef __cplusplus
extern "C" {
#endif

void demo_init(void);
int demo_exit_status(void);
float demo_filter_input(int player, int action, bool ownDevice, float held);
void demo_filter_mouse(int *dx, int *dy);
bool demo_filter_pad_look(int player, bool looking);
int demo_filter_sound(int playing);
int demo_count_frames_due(double seconds);
double demo_next_frame_seconds(double seconds);
void demo_before_tick(void);
void demo_after_tick(void);
/* a demo began during this tick, so the ticks still queued are dropped */
bool demo_has_started_this_tick(void);

MapRoster demo_prepare_map(void);
void demo_load_map(int map);
void demo_stop(void);
/* Playback restores data from the recorded frame, such as the view used for aiming.
   Pass whole 8-byte chunks. Each play_events call buffers up to 64 chunks. */
void demo_sync_seen(void *seen, int size);
const char *demo_note(void);
bool demo_is_playing(void);
bool demo_protects_progress(void);
bool demo_holds_settings(void);
/* while live, input reaches the caller as the player gives it, with a demo neither recording nor replacing it */
void demo_set_live(bool live);

#ifdef __cplusplus
}
#endif

#endif

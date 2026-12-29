#ifndef AUDIO_SOUNDTRACK_H
#define AUDIO_SOUNDTRACK_H

#include "common.h"

void soundtrack_load(s16 map);
void soundtrack_tick(void);
s16 soundtrack_song(s16 original);
void soundtrack_apply(void);
bool soundtrack_set_volume(s32 percent);

/* The caller must hold the playback lock or have closed the device. */
void soundtrack_silence(void);
void soundtrack_stop(void);
void soundtrack_mix(s16 *stereo, s32 frames);

#endif

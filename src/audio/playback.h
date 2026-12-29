#ifndef PLAYBACK_H
#define PLAYBACK_H

#include <stdbool.h>
#include <ultra64.h>

#include "libmus.h"

/* Call after the game sets up its music library. */
void playback_start(void);
void playback_stop(void);
/* Without a device, use elapsed time from each logical frame, including recorded frames. */
void playback_advance(double seconds);
/* Top up a synchronous output queue after drawing. */
void playback_frame(void);
/* On timeout the song may still use its buffers. Keep them intact if this returns false. */
bool playback_wait_for_song(musHandle *handle, bool demoWait);
/* Serialize game and callback access to the mixer. */
void playback_lock(void);
void playback_unlock(void);
void playback_mix_game(s16 *stereo, s32 frames);
/* Give fast-forward ticks control of the mixer. Audio already queued can still play. */
void playback_set_silent(bool silent);
/* Discard one skipped tick's share of aligned frames and carry the remainder. */
void playback_skip_tick(void);
bool playback_is_quiet(const s16 *stereo, s32 frames);
/* Stop all sounds. Discard mixes until the channels stop and a block is quiet,
   or we reach the audio frame limit. */
void playback_hush(void);

#endif

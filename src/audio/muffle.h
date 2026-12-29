#ifndef MUFFLE_H
#define MUFFLE_H

#include <stdint.h>
#include <ultra64.h>

#define MUFFLE_STAGES      2
#define MUFFLE_SAMPLES_MAX 256

typedef struct {
    f32 state[MUFFLE_STAGES][2];
} Muffle;

/* Call on the game thread once a frame. Passes the underwater state to the audio thread. */
void muffle_frame(void);
/* Call before each mix, including mixes on the game thread. */
void muffle_mix_begin(s32 frames);
/* For the port's own voices, as in samples.c. */
void muffle_run(Muffle *muffle, f32 *samples, s32 count);
/* For the game's voices, before the mixer pans them and sends them to the reverb. */
void muffle_voice(const int16_t *envState, int16_t *samples, int count);

#endif

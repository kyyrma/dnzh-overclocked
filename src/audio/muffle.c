#include <string.h>
#include <SDL.h>

#include "common.h"
#include "synthInternals.h"
#include "code0/audio.h"
#include "aud_thread.h"

#include "gamedefs.h"
#include "mathutil.h"
#include "player_state.h"
#include "audio/muffle.h"

#define ABOVE_CUTOFF_HZ 9000.0f
#define UNDER_CUTOFF_HZ 900.0f
#define UNDER_GAIN      0.8f
#define DIVE_SECONDS    0.2f
#define SURFACE_SECONDS 0.35f
/* Butterworth stage */
#define STAGE_Q         0.70710678f
#define VOICE_MAX       64
/* Filter state below this is zeroed to avoid slow denormal floats. */
#define STATE_MIN       1e-20f
#define PI_F            3.14159265f

typedef struct {
    f32 b0, b1, b2, a1, a2;
} Biquad;

static SDL_atomic_t sUnder;
static f32 sBlend;
static f32 sGain = 1.0f;
static Biquad sLowPass;
static Muffle sVoices[VOICE_MAX];

/* MusInitialize fixes the order of pAllocList, so its index can double as the filter index. */
static Muffle *voice_muffle(const int16_t *envState)
{
    const ALLink *link;
    s32 i = 0;

    for (link = __libmus_alglobals.drvr.pAllocList.next; (link != NULL) && (i < VOICE_MAX); link = link->next, i++)
    {
        const PVoice *voice = (const PVoice *)link;

        if ((const int16_t *)voice->envmixer.state == envState)
            return audio_is_music_wave(voice->decoder.table) ? NULL : &sVoices[i];
    }
    return NULL;
}

void muffle_frame(void)
{
    bool under = (gGameState == GAME_STATE_PLAY) && (gInPauseMenu == 0);
    s32 view;

    for (view = 0; under && (view < VIEW_COUNT); view++)
        under = PLAYER_VIEW_UNDERWATER(&gPlayer[view]) != 0;
    SDL_AtomicSet(&sUnder, under);
}

void muffle_mix_begin(s32 frames)
{
    f32 previous = sBlend;
    f32 seconds = (f32)frames / SOUND_DEVICE_HZ;
    f32 eased, w, c, alpha, a0;

    if (SDL_AtomicGet(&sUnder))
    {
        if (sBlend <= 0.0f)
            memset(sVoices, 0, sizeof(sVoices));
        sBlend = SDL_min(1.0f, sBlend + (seconds / DIVE_SECONDS));
    }
    else
        sBlend = SDL_max(0.0f, sBlend - (seconds / SURFACE_SECONDS));

    if ((sBlend == previous) || (sBlend == 0.0f))
        return;

    eased = sBlend * sBlend * (3.0f - (2.0f * sBlend));
    w = (2.0f * PI_F * ABOVE_CUTOFF_HZ * SDL_powf(UNDER_CUTOFF_HZ / ABOVE_CUTOFF_HZ, eased)) / SOUND_DEVICE_HZ;
    c = SDL_cosf(w);
    alpha = SDL_sinf(w) / (2.0f * STAGE_Q);
    a0 = 1.0f + alpha;
    sLowPass.b0 = ((1.0f - c) * 0.5f) / a0;
    sLowPass.b1 = (1.0f - c) / a0;
    sLowPass.b2 = sLowPass.b0;
    sLowPass.a1 = (-2.0f * c) / a0;
    sLowPass.a2 = (1.0f - alpha) / a0;
    sGain = 1.0f - ((1.0f - UNDER_GAIN) * eased);
}

void muffle_run(Muffle *muffle, f32 *samples, s32 count)
{
    const Biquad *f = &sLowPass;
    s32 i, stage;

    if (sBlend <= 0.0f)
    {
        memset(muffle->state, 0, sizeof(muffle->state));
        return;
    }

    for (i = 0; i < count; i++)
    {
        f32 sample = samples[i];

        for (stage = 0; stage < MUFFLE_STAGES; stage++)
        {
            f32 *state = muffle->state[stage];
            f32 out = (f->b0 * sample) + state[0];

            state[0] = (f->b1 * sample) - (f->a1 * out) + state[1];
            state[1] = (f->b2 * sample) - (f->a2 * out);
            sample = out;
        }
        samples[i] = sample * sGain;
    }
    for (stage = 0; stage < MUFFLE_STAGES; stage++)
    {
        for (i = 0; i < ARRAY_COUNT(muffle->state[stage]); i++)
        {
            if (SDL_fabsf(muffle->state[stage][i]) < STATE_MIN)
                muffle->state[stage][i] = 0.0f;
        }
    }
}

void muffle_voice(const int16_t *envState, int16_t *samples, int count)
{
    f32 block[MUFFLE_SAMPLES_MAX];
    Muffle *muffle;
    s32 i, n;

    if (sBlend <= 0.0f)
        return;
    muffle = voice_muffle(envState);
    if (muffle == NULL)
        return;

    for (; count > 0; count -= n, samples += n)
    {
        n = SDL_min(count, MUFFLE_SAMPLES_MAX);
        for (i = 0; i < n; i++)
            block[i] = samples[i];
        muffle_run(muffle, block, n);
        for (i = 0; i < n; i++)
            samples[i] = (int16_t)CLAMP(block[i], (f32)INT16_MIN, (f32)INT16_MAX);
    }
}

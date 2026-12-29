#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>

#include "libmus.h"
#include "aud_dma.h"
#include "aud_samples.h"

#include "audio/audio_api.h"
#include "audio/audio_null.h"
#include "audio/audio_sdl.h"
#include "audio/muffle.h"
#include "audio/soundtrack.h"
#include "demo.h"
#include "devtool.h"
#include "gamedefs.h"
#include "samples.h"
#include "audio/playback.h"

/* Allow a stalled callback or full output queue this long to make progress. */
#define WAIT_MS_MAX       100
/* Allow a pending 30-frame menu fade to finish even at one discarded block per wait. */
#define STOP_MS_MAX       4000
/* Frames per libmus mix step */
#define MIX_ALIGN         16
/* Scratch for main-thread mixes, in interleaved samples */
#define MAIN_MIX_SAMPLES  0x10000
#define BLOCK_FRAMES      512
#define HUSH_SECONDS_MAX  4
#define SILENT_SAMPLE_MAX 8

static struct AudioAPI *sDevice = &audio_null;
static SDL_mutex *sLock;
static SDL_atomic_t sMixes;
static bool sThreaded;
static s16 sMainMix[MAIN_MIX_SAMPLES];
static bool sSilent;
static double sOwed;
static s32 sSkipOwed;
static s16 sSkipped[SOUND_CHANNELS * (SOUND_GAME_HZ / TICKS_PER_SECOND + MIX_ALIGN)];

static void mix(s16 *stereo, s32 frames)
{
    playback_mix_game(stereo, frames);
    if (frames > 0)
    {
        soundtrack_mix(stereo, frames);
        samples_mix(stereo, frames);
    }
}

static void mix_for_device(int16_t *stereo, int frames)
{
    playback_lock();
    if (sSilent)
        memset(stereo, 0, frames * SOUND_CHANNELS * sizeof(s16));
    else
    {
        mix(stereo, frames);
        SDL_AtomicAdd(&sMixes, 1);
    }
    playback_unlock();
}

static bool mix_while_waiting(void)
{
    s32 frames = (s32)__MusIntSamplesCurrent(sDevice->buffered());

    if (frames <= 0)
        return false;

    mix(sMainMix, frames);
    sDevice->play((const uint8_t *)sMainMix, frames * SOUND_CHANNELS * sizeof(s16));
    return true;
}

static void wait_for_mix(musHandle handle, s32 seen)
{
    u32 since = SDL_GetTicks();

    do
    {
        if (sThreaded ? (SDL_AtomicGet(&sMixes) != seen) : mix_while_waiting())
            return;
        SDL_Delay(1);
    } while ((SDL_GetTicks() - since) < WAIT_MS_MAX);

    /* A callback may have finished while we waited for the lock. Otherwise let libmus process
       the stop in a discarded block, without adding anything to a full queue. */
    playback_lock();
    if ((SDL_AtomicGet(&sMixes) == seen) && (MusHandleAsk)(handle))
        mix(sMainMix, BLOCK_FRAMES);
    playback_unlock();
}

void playback_start(void)
{
    sLock = SDL_CreateMutex();
    /* Mixing on the main thread causes occasional pops, so the device mixes on its own thread. */
    sThreaded = !devtool_is_headless() && (sLock != NULL);
    sDevice = devtool_is_headless() ? &audio_null : &audio_sdl;
    if (!sDevice->init(sThreaded ? mix_for_device : NULL))
    {
        sDevice = &audio_null;
        sThreaded = false;
    }
}

void playback_stop(void)
{
    audio_sdl_close();
    soundtrack_stop();
    if (sLock)
        SDL_DestroyMutex(sLock);
    sLock = NULL;
    sDevice = &audio_null;
    sThreaded = false;
}

static void mix_blocks(s32 frames, bool queue)
{
    while (frames > 0)
    {
        s32 count = (frames < BLOCK_FRAMES) ? frames : BLOCK_FRAMES;

        mix(sMainMix, count);
        if (queue)
            sDevice->play((const uint8_t *)sMainMix, count * SOUND_CHANNELS * sizeof(s16));
        frames -= count;
    }
}

void playback_advance(double seconds)
{
    s32 frames;

    if ((sDevice != &audio_null) || sSilent || !(seconds > 0.0))
        return;

    /* Count frame time before the ticks that can enter or leave fast-forward. Cap
       catch-up after a stall and carry the fractional and unaligned frames. */
    sOwed += (seconds < 1.0 ? seconds : 1.0) * SOUND_DEVICE_HZ;
    frames = (s32)sOwed & ~(MIX_ALIGN - 1);
    sOwed -= frames;
    mix_blocks(frames, false);
}

void playback_frame(void)
{
    s32 needed;

    if (sThreaded || sSilent || (sDevice == &audio_null))
        return;

    /* A 30 Hz draw can span two 512-frame device requests. Fill the measured
       deficit once, even if the device drains or rejects a block during the mix. */
    needed = sDevice->get_desired_buffered() - sDevice->buffered();
    mix_blocks(needed & ~(MIX_ALIGN - 1), true);
}

void playback_lock(void)
{
    if (sLock != NULL)
        SDL_LockMutex(sLock);
}

void playback_unlock(void)
{
    if (sLock != NULL)
        SDL_UnlockMutex(sLock);
}

void playback_mix_game(s16 *stereo, s32 frames)
{
    Acmd commandList[1];
    s32 commands;

    muffle_mix_begin(frames);
    __MusIntDmaProcess();
    alAudioFrame(commandList, &commands, stereo, frames);
}

void playback_set_silent(bool silent)
{
    playback_lock();
    sSilent = silent;
    playback_unlock();
}

void playback_skip_tick(void)
{
    s32 frames;

    sSkipOwed += SOUND_GAME_HZ / TICKS_PER_SECOND;
    frames = sSkipOwed & ~(MIX_ALIGN - 1);
    sSkipOwed -= frames;
    playback_lock();
    mix(sSkipped, frames);
    playback_unlock();
}

bool playback_is_quiet(const s16 *stereo, s32 frames)
{
    s32 i;

    for (i = 0; i < frames * SOUND_CHANNELS; i++)
        if (abs(stereo[i]) > SILENT_SAMPLE_MAX)
            return false;
    return true;
}

void playback_hush(void)
{
    s32 frames;

    playback_lock();
    MusStop(MUSFLAG_EFFECTS | MUSFLAG_SONGS, 0);
    for (frames = 0; frames < HUSH_SECONDS_MAX * SOUND_GAME_HZ; frames += BLOCK_FRAMES)
    {
        playback_mix_game(sMainMix, BLOCK_FRAMES);
        if ((MusAsk(MUSFLAG_EFFECTS | MUSFLAG_SONGS) == 0) && playback_is_quiet(sMainMix, BLOCK_FRAMES))
            break;
    }
    playback_unlock();
}

bool playback_wait_for_song(musHandle *handle, bool demoWait)
{
    u32 start;

    if (!demoWait && (*handle == 0))
        return true;

    start = SDL_GetTicks();
    for (;;)
    {
        s32 seen = SDL_AtomicGet(&sMixes);
        s32 playing = (MusHandleAsk)(*handle);

        /* Demos number sound queries in order. Consume the original wait through its first zero,
           then check only the real channels before releasing the song and instrument buffers. */
        if (demoWait)
            demoWait = demo_filter_sound(playing) != 0;
        if (!playing && !demoWait)
        {
            *handle = 0;
            return true;
        }
        if ((SDL_GetTicks() - start) >= STOP_MS_MAX)
        {
            if (playing)
                return false;
            continue;
        }
        if (sSilent)
        {
            if (playing)
            {
                playback_lock();
                mix(sMainMix, BLOCK_FRAMES);
                playback_unlock();
            }
        }
        else if (!playing && !sThreaded)
            mix_while_waiting();
        else
            wait_for_mix(*handle, seen);
    }
}

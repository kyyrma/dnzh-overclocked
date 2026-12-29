#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/audio.h"

#include "audio/playback.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "samples.h"

/* A save restores the bank channels and their remaining time together.
   The WAV data and voices in samples.c belong to the current session. */
static struct {
    musHandle handle;
    s32 framesLeft;
} sPropSounds[ARRAY_COUNT(gSoundPlaces)];

/* Effects and Duke Talk use the game's sound slots. Keep the handle from this
   press so a reused slot cannot stop an unrelated sound. */
void samples_limit_prop_sound(musHandle handle)
{
    s32 i;

    if (!handle)
        return;
    for (i = 0; i < ARRAY_COUNT(gSoundPlaces); i++)
    {
        if (gSoundPlaces[i].handle != handle)
            continue;
        playback_lock();
        sPropSounds[i].handle = handle;
        sPropSounds[i].framesLeft = SAMPLE_SECONDS_MAX * SOUND_DEVICE_HZ;
        playback_unlock();
        return;
    }
}

void samples_stop_prop_sounds(void)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sPropSounds); i++)
        if (sPropSounds[i].handle)
            MusHandleStop(sPropSounds[i].handle, 0);
    memset(sPropSounds, 0, sizeof(sPropSounds));
}

void samples_advance_prop_sounds(s32 frames)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sPropSounds); i++)
    {
        if (!sPropSounds[i].handle)
            continue;
        sPropSounds[i].framesLeft -= frames;
        if (sPropSounds[i].framesLeft <= 0)
        {
            MusHandleStop(sPropSounds[i].handle, 0);
            sPropSounds[i].handle = 0;
        }
    }
}

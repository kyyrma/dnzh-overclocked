#include <ultra64.h>
#include "libmus.h"

#include "audio/playback.h"
#include "audio/soundtrack.h"
#include "samples.h"

#define LOCKED(type, name, params, args)                                                                               \
    type unlocked_##name params;                                                                                       \
    type name params                                                                                                   \
    {                                                                                                                  \
        type result;                                                                                                   \
        playback_lock();                                                                                               \
        result = unlocked_##name args;                                                                                 \
        playback_unlock();                                                                                             \
        return result;                                                                                                 \
    }

#define LOCKED_VOID(name, params, args)                                                                                \
    void unlocked_##name params;                                                                                       \
    void name params                                                                                                   \
    {                                                                                                                  \
        playback_lock();                                                                                               \
        unlocked_##name args;                                                                                          \
        playback_unlock();                                                                                             \
    }

void unlocked_MusStop(unsigned long flags, int speed);
void MusStop(unsigned long flags, int speed)
{
    playback_lock();
    unlocked_MusStop(flags, speed);
    if ((flags & MUSFLAG_EFFECTS) && (speed == 0))
        samples_stop_all();
    if (flags & MUSFLAG_SONGS)
        soundtrack_silence();
    playback_unlock();
}

LOCKED(int, MusInitialize, (musConfig *config), (config))
LOCKED_VOID(MusSetMasterVolume, (unsigned long flags, int volume), (flags, volume))
LOCKED(musHandle, MusStartSong, (void *addr), (addr))
LOCKED(musHandle, MusStartSongFromMarker, (void *addr, int marker), (addr, marker))
LOCKED(musHandle, MusStartEffect, (int number), (number))
LOCKED(musHandle, MusStartEffect2, (int number, int volume, int pan, int restartflag, int priority),
       (number, volume, pan, restartflag, priority))
LOCKED(int, MusAsk, (unsigned long flags), (flags))
LOCKED(int, MusHandleStop, (musHandle handle, int speed), (handle, speed))
LOCKED(int, MusHandleAsk, (musHandle handle), (handle))
LOCKED(int, MusHandleSetVolume, (musHandle handle, int volume), (handle, volume))
LOCKED(int, MusHandleSetPan, (musHandle handle, int pan), (handle, pan))
LOCKED(int, MusHandleSetFreqOffset, (musHandle handle, float offset), (handle, offset))
LOCKED(int, MusHandleSetTempo, (musHandle handle, int tempo), (handle, tempo))
LOCKED(int, MusHandleSetReverb, (musHandle handle, int reverb), (handle, reverb))
LOCKED_VOID(MusPtrBankInitialize, (void *pbank, void *wbank), (pbank, wbank))
LOCKED(void *, MusPtrBankSetSingle, (void *ipbank), (ipbank))
LOCKED_VOID(MusPtrBankSetCurrent, (void *ipbank), (ipbank))
LOCKED(void *, MusPtrBankGetCurrent, (void), ())
LOCKED(void *, MusHandleGetPtrBank, (musHandle handle), (handle))
LOCKED(int, MusHandlePause, (musHandle handle), (handle))
LOCKED(int, MusHandleUnPause, (musHandle handle), (handle))
LOCKED(int, MusSetFxType, (int fxtype), (fxtype))
LOCKED(int, MusSetSongFxChange, (musBool onoff), (onoff))
LOCKED_VOID(MusFxBankInitialize, (void *fxbank), (fxbank))
LOCKED(int, MusFxBankNumberOfEffects, (void *ifxbank), (ifxbank))
LOCKED_VOID(MusFxBankSetCurrent, (void *ifxbank), (ifxbank))
LOCKED_VOID(MusFxBankSetSingle, (void *ifxbank), (ifxbank))
LOCKED(void *, MusFxBankGetCurrent, (void), ())
LOCKED_VOID(MusFxBankSetPtrBank, (void *ifxbank, void *ipbank), (ifxbank, ipbank))
LOCKED(void *, MusFxBankGetPtrBank, (void *ifxbank), (ifxbank))
LOCKED_VOID(MusSetScheduler, (musSched *sched_list), (sched_list))
LOCKED(int, MusHandleWaveCount, (musHandle handle), (handle))
LOCKED(unsigned short *, MusHandleWaveAddress, (musHandle handle), (handle))
LOCKED_VOID(MusSetMarkerCallback, (void *callback), (callback))

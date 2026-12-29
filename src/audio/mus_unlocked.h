#ifndef MUS_UNLOCKED_H
#define MUS_UNLOCKED_H

#define MusInitialize            unlocked_MusInitialize
#define MusSetMasterVolume       unlocked_MusSetMasterVolume
#define MusStartSong             unlocked_MusStartSong
#define MusStartSongFromMarker   unlocked_MusStartSongFromMarker
#define MusStartEffect           unlocked_MusStartEffect
#define MusStartEffect2          unlocked_MusStartEffect2
#define MusStop                  unlocked_MusStop
#define MusAsk                   unlocked_MusAsk
#define MusHandleStop            unlocked_MusHandleStop
#define MusHandleAsk             unlocked_MusHandleAsk
#define MusHandleSetVolume       unlocked_MusHandleSetVolume
#define MusHandleSetPan          unlocked_MusHandleSetPan
#define MusHandleSetFreqOffset   unlocked_MusHandleSetFreqOffset
#define MusHandleSetTempo        unlocked_MusHandleSetTempo
#define MusHandleSetReverb       unlocked_MusHandleSetReverb
#define MusPtrBankInitialize     unlocked_MusPtrBankInitialize
#define MusPtrBankSetSingle      unlocked_MusPtrBankSetSingle
#define MusPtrBankSetCurrent     unlocked_MusPtrBankSetCurrent
#define MusPtrBankGetCurrent     unlocked_MusPtrBankGetCurrent
#define MusHandleGetPtrBank      unlocked_MusHandleGetPtrBank
#define MusHandlePause           unlocked_MusHandlePause
#define MusHandleUnPause         unlocked_MusHandleUnPause
#define MusSetFxType             unlocked_MusSetFxType
#define MusSetSongFxChange       unlocked_MusSetSongFxChange
#define MusFxBankInitialize      unlocked_MusFxBankInitialize
#define MusFxBankNumberOfEffects unlocked_MusFxBankNumberOfEffects
#define MusFxBankSetCurrent      unlocked_MusFxBankSetCurrent
#define MusFxBankSetSingle       unlocked_MusFxBankSetSingle
#define MusFxBankGetCurrent      unlocked_MusFxBankGetCurrent
#define MusFxBankSetPtrBank      unlocked_MusFxBankSetPtrBank
#define MusFxBankGetPtrBank      unlocked_MusFxBankGetPtrBank
#define MusSetScheduler          unlocked_MusSetScheduler
#define MusHandleWaveCount       unlocked_MusHandleWaveCount
#define MusHandleWaveAddress     unlocked_MusHandleWaveAddress
#define MusSetMarkerCallback     unlocked_MusSetMarkerCallback

/* For render_note_repeat. Keep after the names above so libmus.h is read under them. */
#include "audio/render.h"

#endif

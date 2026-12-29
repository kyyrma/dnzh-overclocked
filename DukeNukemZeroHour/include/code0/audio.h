#ifndef _AUDIO_H_
#define _AUDIO_H_

#include "common.h"
#include "libmus.h"
#ifdef OVERCLOCKED
#include "demo.h"
/* Demos number game queries in call order within each phase. Use (MusHandleAsk)(handle)
   for a live channel check that must not consume a recorded answer. */
#define MusHandleAsk(handle) demo_filter_sound(MusHandleAsk(handle))
#endif

#define MUSIC_PRESENT_DAY2 0
#define MUSIC_PRESENT_DAY1 1
#define MUSIC_TITLE_SCREEN 2
#define MUSIC_WESTERN1 3
#define MUSIC_WESTERN2 4
#define MUSIC_WESTERN_MINE_CART 5
#define MUSIC_VICTORIAN1 6
#define MUSIC_VICTORIAN2 7
#define MUSIC_FINAL_ALIEN_MOTHER 8
#define MUSIC_BOSS 9
#define MUSIC_PRESENT_DAY_BOSS_HOG 10
#define MUSIC_TRAINING_BASE 11
#define MUSIC_COUNT 12

#define MUSIC_AMBIENT1 0
#define MUSIC_AMBIENT2 1
#define MUSIC_AMBIENT3 2
#define MUSIC_AMBIENT4 3
#define MUSIC_AMBIENT5 4
#define MUSIC_AMBIENT6 5
#define MUSIC_AMBIENT7 6
#define MUSIC_AMBIENT8 7
#define MUSIC_AMBIENT9 8
#define AMBIENT_COUNT 9

typedef struct
{
    u8 *wbank_start;
    u8 *pbank_start;
    u8 *pbank_end;
    u8 *music_start;
    u8 *music_end;
} MusicInfo;

typedef struct
{
    MusicInfo music[MUSIC_COUNT];
    MusicInfo ambient[AMBIENT_COUNT];
} Music;

void dmaRomToRam(u8 *rom, u8 *ram, s32 size);
void initAudio(void);
void setVolume(u32 musicvol, u32 mastervol);
void playMusic(s32 musicnum);
void playAmbient(s32 ambientnum);
musHandle playSfx(u16 sfxnum);
#ifdef OVERCLOCKED
#define playPlayerSfx(playernum, sfxnum) coop_play_player_sound(playernum, sfxnum)
#define playSelectSfx(playernum, sfxnum) coop_play_select_sound(playernum, sfxnum)
#else
#define playPlayerSfx(playernum, sfxnum) playSfx(sfxnum)
#define playSelectSfx(playernum, sfxnum) playSfx(sfxnum)
#endif
musHandle playSfx2(u16 sfxnum, s16 volume, s16 pan, u8 restartflag, s16 priority);
void audio_80006CC0(void);
u8 audio_80007510(s32 x, s32 y);
musHandle audio_800077F4(u16 sfxnum, s16 spritenum);
musHandle audio_80007820(u16 sfxnum, s16 spritenum);
musHandle audio_8000784C(musHandle handle, s16);
musHandle audio_80007A44(u16 sfxnum, s16 spritenum, s32);
musHandle audio_80007A80(musHandle handle, s16, s32);
void audio_80007AB8(void);
void audio_800080E0(s16 playernum, u16);
void audio_80008574(s16 playernum, u16 sfxnum);
musHandle audio_80008604(void);
void audio_800086B0(u16, s16 spritenum);
void playMapAudio(s16 mapnum);

extern musHandle gMusicHandle;
extern musHandle gAmbientHandle;
extern s16 gMusicNum;
extern s32 gMusicVolume;
extern s16 D_800BD61A;
extern Music gMusic;
#ifdef OVERCLOCKED
typedef struct {
    musHandle handle;
    u16 unk4; /*sfxnum?*/
    u16 unk6;
} audioUnkStruct1;

extern audioUnkStruct1 D_800FEA98[32];
void audio_sprite_position(s16 spritenum, s32 *distance, s32 *balance);
musHandle audio_update_sprite_sound(musHandle handle, s16 spritenum, u16 loop);
bool audio_is_music_wave(const void *wave);
void audio_restore_after_fade(void);
void audio_stop_music(void);
bool audio_music_enabled(void);
void audio_apply_volume(void);
void audio_reset_player_quotes(void);
#endif

#endif

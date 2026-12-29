#ifndef SOUNDPLAYER_H
#define SOUNDPLAYER_H

#include "common.h"
#include "libmus.h"
#include "code1/code1.h"
#include "gamenames.h"
#include "input.h"

extern Menu gMenuSoundPlayer;

void soundplayer_open(const Menu *menu);
bool soundplayer_is_menu(const Menu *menu);
void soundplayer_draw(const char *title, f32 flip, u8 glow);
bool soundplayer_handle_input(MenuPresses pressed);

/* The sound player and exporter use effect numbers from 1 up to, but excluding, the bank count. */
s32 soundplayer_effect_count(void);
/* Songs start at 0, with the level ambiences after the music. */
s32 soundplayer_song_count(void);
/* Ambience names share one buffer. Copy the name before asking for another. */
const char *soundplayer_song_name(s32 song);
musHandle soundplayer_start_song(s32 song);
/* Stop playback and drain the mixer before or after a WAV export. See playback_hush for the limit. */
void soundplayer_hush(void);

#endif

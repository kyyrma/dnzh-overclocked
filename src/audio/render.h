#ifndef RENDER_H
#define RENDER_H

#include <stdio.h>
#include "libmus.h"

/* Hold the playback lock throughout export. The file must allow seeking back to fill in the WAV header. */
s32 render_to_wav(FILE *file, musHandle handle, f32 fadeSeconds, f32 capSeconds);
void render_note_repeat(const void *channel);

#endif

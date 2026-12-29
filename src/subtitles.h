#ifndef SUBTITLES_H
#define SUBTITLES_H

#include <stdbool.h>

typedef struct {
    float top, bottom, halfWidth;
} SubtitleBounds;

int subtitles_list(int *sounds, int total);
void subtitles_preview(int sound, float seconds, float flip);
bool subtitles_busy(void);
void subtitles_show_local(const char *words, int ticks);
void subtitles_load(void);
void subtitles_load_map(void);
void subtitles_tick(void);
bool subtitles_bounds(SubtitleBounds *bounds);
void subtitles_draw(void);

#endif

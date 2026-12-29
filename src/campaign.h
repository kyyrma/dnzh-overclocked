#ifndef CAMPAIGN_H
#define CAMPAIGN_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void campaign_load(void);
void campaign_restore(void);
void campaign_merge_unlocks(void);
void campaign_record_cleared_level(void);
bool campaign_is_complete(void);
bool campaign_unlock(void);
/* Shared by the mission deadline and both HUD countdowns. */
int campaign_time_limit_ticks(void);
extern bool gCarryGear;
void campaign_begin_at(int map);
/* index of the preceding level with usable gear, or -1 for a fixed or empty start */
int campaign_gear_source(int map);

bool campaign_has_progress(void);
bool campaign_course_best_text(char *text, size_t size);

#ifdef __cplusplus
}
#endif

#endif

#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdbool.h>

#ifndef __cplusplus
#include "common.h"
#include "code1/code1.h"
#include "gamenames.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

void options_open(void);
void options_tick(void);
int options_page_count(void);

typedef enum { OPTION_SECTION, OPTION_SWITCH, OPTION_SLIDER, OPTION_LIST } OptionKind;

/* F2 borrows the choice labels until the next settings change. */
typedef struct {
    OptionKind kind;
    const char *label;
    const char *const *choices;
    int count, value;
    bool disabled;
} OptionRow;

const char *options_get_page(int page, int *count);
bool options_get_row(int page, int entry, OptionRow *row);
void options_set_value(int page, int entry, int value);
/* Shared with the game menu and valid until the next slider is formatted. */
const char *options_slider_amount(int page, int entry);

void options_split_views(void);
void options_reset_match(void);
int options_get_match_players(void);
int options_get_match_bots(void);
void options_start_solo_campaign(void);
void options_start_coop_campaign(void);
int options_get_campaign_players(void);
int options_get_autoaim(int player);
bool options_has_autocenter(int player);
int options_get_crosshair(int player);
bool options_has_static_crosshair(int player);
void options_apply_views(void);
bool options_starts_third_person(int player);
void options_toggle_view_frame(void);
void options_vanilla_frame(void);

#ifndef __cplusplus
extern Menu gMenuGraphics, gMenuAudio, gMenuGameplay, gMenuInterface, gMenuControls, gMenuPlayerOptions,
    gMenuMultiplayer;

bool options_is_page(const Menu *menu);
void options_apply_change(const u16 *value);
void options_remember_game_defaults(void);
bool options_get_default(const u16 *value, u16 *fallback);
bool options_reset_slider(const u16 *value);
const char *options_format_amount(const u16 *value, u16 shown);
s16 options_aim_target(SpriteType *spr, s16 cone, s16 shot);
#endif

#ifdef __cplusplus
}
#endif

#endif

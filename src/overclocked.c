#include "common.h"

#include "audio/soundtrack.h"
#include "automap.h"
#include "bots.h"
#include "casings.h"
#include "damage.h"
#include "explored.h"
#include "flicker.h"
#include "healing.h"
#include "input.h"
#include "objectives.h"
#include "savegame.h"
#include "subtitles.h"
#include "textures.h"
#include "weapon_dropdown.h"
#include "wheel.h"
#include "overclocked.h"

/* On map load, gPlayerCount is known here but the players haven't spawned yet. */
void overclocked_load_players(void)
{
    coop_load_map();
    visible_load_map();
    bots_load_map();
}

/* Both map loads and save restores reset state that saves omit. */
void overclocked_reset_unsaved(void)
{
    pickups_reset();
    objectives_reset_view();
    automap_load_map();
    wheel_load_map();
    mouselook_load_map();
    weapon_select_load_map();
    weapon_dropdown_close();
    firstperson_load_map();
    weaponmodel_load_map();
    subtitles_load_map();
    pixelarc_load_map();
    lights_load_map();
    flicker_forget();
    casings_load_map();
}

void overclocked_load_map(void)
{
    input_suppress_held();
    textures_load_map();
    cutscene_skip_load_map();
    crouch_load_map();
    jump_load_map();
    kick_load_map();
    use_load_map();
    banter_load_map();
    duketalk_load_map();
    glass_load_map();
    healing_load_map();
    toilet_load_map();
    throw_load_map();
    altfire_load_map();
    computer_load_map();
    objectives_load_map();
    corpse_load_map();
    wounds_load_map();
    bloodstains_load_map();
    savegame_load_map();
    explored_forget();
    devtool_load_map();
    damage_apply();
    coop_load_map();
    overclocked_reset_unsaved();
}

void overclocked_game_tick(void)
{
    soundtrack_tick();
    weapon_set_fire_rates();
    bots_tick();
    coop_tick();
    hud_tick();
}

void overclocked_on_gibbed(s16 sprite)
{
    corpse_drop_weapon(sprite);
    bloodstains_on_body_gibbed(sprite);
}

void overclocked_world_tick(void)
{
    corpse_tick();
    bloodstains_tick();
    duketalk_tick();
    soldier_tick();
    gibs_tick();
    rigidbody_tick();
    pickups_tick();
    use_tick_sounds();
    pixelarc_tick();
    toilet_tick();
    mist_tick();
    casings_tick();
}

void overclocked_player_tick(s16 player, bool controlled)
{
    if (player == 0)
        savegame_checkpoint_tick(controlled);
    movement_tick(player, controlled);
    kick_tick(player, controlled);
    altfire_tick(player, controlled);
    use_tick(player, controlled);
    banter_tick(player);
    healing_tick(player);
    toilet_player_tick(player);
    firstperson_tick(player);
    weaponmodel_tick(player);
}

void overclocked_on_fired(s16 sprite, s16 shot)
{
    firstperson_recoil(sprite);
    vibration_on_fired(sprite, shot);
    if ((shot != WEAPON_PEACEKEEPER_MAGNUM) && (shot != WEAPON_HAVOC_HEATSEEKERS))
        weaponmodel_play(sprite, shot, "fire");
    altfire_fired(sprite, shot);
}

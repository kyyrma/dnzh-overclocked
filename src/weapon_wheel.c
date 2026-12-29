#include "common.h"
#include "code0/main.h"
#include "code0/41940.h"
#include "code0/7A430.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"
#include "code0/data/DA790.h"

#include "altfire_pair.h"
#include "gamenames.h"
#include "input.h"
#include "limbs.h"
#include "weapon.h"
#include "weapon_select.h"
#include "weaponmodel.h"
#include "wheel.h"
#include "weapon_wheel.h"

#define FOREARM_SCALE   1.7f
#define FOREARM_HEADING 90.0f
#define FOREARM_PITCH   90.0f

static s32 list_weapons(s16 player, WheelEntry *entries)
{
    u8 order[WEAPON_COUNT];
    s32 listed = weapon_select_list_order(order);
    s32 count = 0;
    s32 i;

    for (i = 0; i < listed; i++)
    {
        if ((order[i] != WEAPON_FISTS) && !(gWeaponState[player][order[i]][WEAPON_STATE_FLAGS] & WEAPON_FLAG_OWNED))
            continue;

        weapon_wheel_fill_entry(player, order[i], &entries[count]);
        count++;
    }
    return count;
}

const WheelKind gWeaponWheel = { ACT_WEAPON_WHEEL, list_weapons, weapon_select_from_wheel };

void weapon_wheel_fill_entry(s16 player, s16 weapon, WheelEntry *entry)
{
    const s16 *state = gWeaponState[player][weapon];

    *entry = (WheelEntry){
        .id = weapon,
        .model = gWeaponIconModels[weapon],
        .name = weapon_select_get_name(weapon),
        .count = state[WEAPON_STATE_AMMO],
        .pair = altfire_pair_is_carried(player, weapon),
        .dimmed = !canUseWeapon(player, weapon),
        .scale = 1.0f,
        .drawReplaced = weaponmodel_draw_icon,
    };
    if (weapon == WEAPON_FISTS)
    {
        entry->model = gDukeNukemActor.model_list[LIMB_RIGHT_FOREARM];
        entry->count = WHEEL_NO_COUNT;
        entry->lengthwise = true;
        entry->scale = FOREARM_SCALE;
        entry->heading = FOREARM_HEADING;
        entry->pitch = FOREARM_PITCH;
    }
}

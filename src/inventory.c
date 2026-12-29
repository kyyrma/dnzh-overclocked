#include <stdio.h>

#include "common.h"
#include "code0/main.h"
#include "code0/95500.h"
#include "code0/A06F0.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"
#include "code1/EB300.h"
#include "static/mapinfo.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "wheel.h"
#include "inventory.h"

#define MESSAGE_LENGTH_MAX 32
#define FULL_PERCENT       100

static const char *const sNames[ITEM_COUNT] = {
    [ITEM_SCUBA] = "SCUBA GEAR",  [ITEM_VITAMIN_X] = "VITAMIN X",       [ITEM_BOOTS] = "PROTECTIVE\nBOOTS",
    [ITEM_MEDKIT] = "MEDKIT",     [ITEM_NIGHT_VISION] = "NIGHT VISION", [ITEM_GAS_MASK] = "GAS MASK",
    [ITEM_COMPUTER] = "COMPUTER",
};

static const char *const sPastNames[ITEM_COUNT] = {
    [ITEM_SCUBA] = "DIVING HELMET",
    [ITEM_MEDKIT] = "DOCTOR'S BAG",
};

static const struct {
    s32 action, item;
} sItemKeys[] = {
    { ACT_NIGHT_VISION, ITEM_NIGHT_VISION },
    { ACT_MEDKIT, ITEM_MEDKIT },
    { ACT_GAS_MASK, ITEM_GAS_MASK },
    { ACT_VITAMIN_X, ITEM_VITAMIN_X },
};

static bool is_past_chapter(void)
{
    s32 chapter = gMapChapter[gMapNum].chapter;

    return (chapter == WESTERN) || (chapter == VICTORIAN);
}

void inventory_frame(void)
{
    char message[MESSAGE_LENGTH_MAX];
    s16 player;
    s32 i;

    for (player = 0; player < gPlayerCount; player++)
    {
        bool allowed = player_is_in_live_play(player) && !wheel_is_open(player) && (gInPauseMenu == 0) &&
                       player_has_health(player);

        for (i = 0; i < ARRAY_COUNT(sItemKeys); i++)
        {
            s32 item = sItemKeys[i].item;

            if (!input_player_pressed(player, sItemKeys[i].action) || !allowed)
                continue;
            if (INVENTORY_CHARGE(&gInventory[player])[item] <= 0)
            {
                snprintf(message, sizeof(message), "NO %s", inventory_get_item_name(item));
                showMessage(player, message);
                continue;
            }
            inventory_use_item(player, item);
        }
    }
}

ModelInfo *inventory_get_item_model(s16 item)
{
    if (!is_past_chapter())
        return gItemModels[item];
    return (gMapChapter[gMapNum].chapter == WESTERN) ? gItemModelsWestern[item] : gItemModelsVictorian[item];
}

const char *inventory_get_item_name(s16 item)
{
    return (is_past_chapter() && (sPastNames[item] != NULL)) ? sPastNames[item] : sNames[item];
}

s32 inventory_get_item_percent(s16 player, s16 item)
{
    if (gItemMaxCharge[item] <= 0)
        return -1;
    return (INVENTORY_CHARGE(&gInventory[player])[item] * FULL_PERCENT) / gItemMaxCharge[item];
}

bool inventory_is_item_listed(s16 item)
{
    return (item != ITEM_COMPUTER) && (!configArmorOnHud || (item != ITEM_ARMOR));
}

bool inventory_is_automatic(s16 item)
{
    return (item == ITEM_ARMOR) || (item == ITEM_SCUBA) || (item == ITEM_BOOTS);
}

bool inventory_is_item_selectable(s16 player, s16 item)
{
    return (INVENTORY_CHARGE(&gInventory[player])[item] != 0) && inventory_is_item_listed(item);
}

void inventory_choose_item(s16 player, s16 item)
{
    INVENTORY_SELECTED(&gInventory[player]) = item;
}

void inventory_use_item(s16 player, s16 item)
{
    inventory_choose_item(player, item);
    useInventoryItem(player);
}

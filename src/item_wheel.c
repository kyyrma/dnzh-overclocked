#include <math.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "inventory.h"
#include "wheel.h"
#include "item_wheel.h"

#define ITEM_FIT    47.0f
#define THIN_ASPECT 0.6f

static s32 list_items(s16 player, WheelEntry *entries)
{
    s32 item;
    s32 count = 0;

    /* armor is worn, so the wheel starts after it */
    for (item = ITEM_SCUBA; item < ITEM_COUNT; item++)
    {
        ModelInfo *model;
        s32 percent;
        f32 width, height, longest;

        if ((INVENTORY_CHARGE(&gInventory[player])[item] <= 0) || !inventory_is_item_listed(item))
            continue;

        model = inventory_get_item_model(item);
        percent = inventory_get_item_percent(player, item);
        width = model->xmax - model->xmin;
        height = model->zmax - model->zmin;
        longest = MAX(width, height);
        entries[count++] = (WheelEntry){
            .id = item,
            .model = model,
            .name = inventory_get_item_name(item),
            .count = (percent >= 0) ? percent : WHEEL_NO_COUNT,
            .upright = true,
            .scale = ITEM_FIT / sqrtf(longest * MAX(MIN(width, height), longest * THIN_ASPECT)),
        };
    }
    return count;
}

const WheelKind gItemWheel = { ACT_ITEM_WHEEL, list_items, inventory_choose_item, inventory_use_item };

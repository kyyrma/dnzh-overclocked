#include <assert.h>

#include "common.h"
#include "code0/82480.h"
#include "code0/code0.h"

#include "gamenames.h"
#include "model.h"
#include "replacements.h"
#include "vec3.h"
#include "expansionpak.h"

#define COMMANDS_MAX 10

static Lights1 sLight = gdSPDefLights1(48, 48, 48, 255, 255, 255, 40, 40, -105);
static Gfx sDisplayList[COMMANDS_MAX];

/* The Expansion Pak is a title object, outside the game's ModelInfo table.
   Keep a preview with the startup object's capacities even when the intro is skipped. */
static Vtx sOriginalVertices[2300];
static Gfx sOriginalCommands[1400];
static s32 sOriginalCount;

void expansionpak_get_bounds(f32 low[3], f32 high[3])
{
    s32 i;

    if (!sOriginalCount)
        sOriginalCount = buildExpansionPakPreview(sOriginalVertices, ARRAY_COUNT(sOriginalVertices), sOriginalCommands,
                                                  ARRAY_COUNT(sOriginalCommands));
    for (i = 0; i < sOriginalCount; i++)
    {
        const s16 *at = sOriginalVertices[i].v.ob;
        f32 point[] = { at[0], at[1], at[2] };

        vec3_grow_bounds(low, high, point, i == 0);
    }
}

void expansionpak_draw_original(void)
{
    static Lights1 light = gdSPDefLights1(110, 110, 110, 255, 255, 255, -80, -80, 60);

    gSPSetLights1(gpDisplayList++, light);
    gSPSetGeometryMode(gpDisplayList++, G_LIGHTING | G_CULL_BACK);
    gDPSetCycleType(gpDisplayList++, G_CYC_1CYCLE);
    gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIA, G_CC_MODULATEIA);
    gSPDisplayList(gpDisplayList++, sOriginalCommands);
}

void expansionpak_set_model(MenuObject *object)
{
    const Model *model = replacements_get_special(SPECIAL_EXPANSION_PAK);
    Gfx *gfx = sDisplayList;

    if (model == NULL)
        return;

    gSPSetGeometryMode(gfx++, G_ZBUFFER);
    gSPClearGeometryMode(gfx++, G_CULL_BACK);
    gDPSetRenderMode(gfx++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPTexture(gfx++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureLUT(gfx++, G_TT_NONE);
    gSPDisplayList(gfx++, model_get_rest_list(model));
    /* the menu draws its objects translucent with back faces culled */
    gSPClearGeometryMode(gfx++, G_ZBUFFER);
    gSPSetGeometryMode(gfx++, G_CULL_BACK);
    gDPSetRenderMode(gfx++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gSPEndDisplayList(gfx++);
    assert((gfx - sDisplayList) <= ARRAY_COUNT(sDisplayList));

    MENU_OBJECT_DISPLAY_LIST(object) = sDisplayList;
    MENU_OBJECT_LIGHTS(object) = &sLight;
}

#include <assert.h>
#include <stdio.h>

#include "common.h"
#include "names.h"
#include "code0/data/modelinfo.h"
#include "code0/engine.h"
#include "static/mapinfo.h"

#include "gamedefs.h"
#include "placed.h"

static u64 sSprites[MAXTILES];
static u64 sTextures[MAXTILES];
static bool sScanned;

static void mark(u64 *levels, s32 picnum, s32 map)
{
    if ((picnum >= 0) && (picnum < MAXTILES))
        levels[picnum] |= 1ull << map;
}

/* A sprite's picture number can identify a control marker or a 3D model.
   Check the sprite pass in 9410.c and the conversions in 609D0.c's _spawn. */
static s32 sprite_texture(const SpriteType *sprite)
{
    s32 picnum = sprite->picnum;

    if ((picnum < TILE_ACTOR_FIRST) || (picnum == TILE_EFFECT_MARKER) ||
        (sprite->cstat & (CSTAT_INVISIBLE | CSTAT_MODEL)))
        return -1;
    if ((picnum >= MODELLIST) && (picnum < MODELLIST + ARRAY_COUNT(gModelList)) &&
        (sprite->statnum != STAT_THROWN))
        return -1;
    if ((picnum >= TILE_WIRE_FIRST) && (picnum <= TILE_WIRE_LAST))
        return TILE_WIRE_DECAL_FIRST + (picnum - TILE_WIRE_FIRST) / 2;
    return picnum;
}

static void scan_map(s32 map)
{
    const MapInfo *info = &gMapInfo[map];
    const SectorType *sector = (const SectorType *)(info->rom_start + info->sector_offset);
    const WallType *wall = (const WallType *)(info->rom_start + info->wall_offset);
    const SpriteType *sprite = (const SpriteType *)(info->rom_start + info->sprite_offset);
    s32 i;

    for (i = 0; i < info->sprites; i++)
    {
        mark(sSprites, sprite[i].picnum, map);
        mark(sTextures, sprite_texture(&sprite[i]), map);
    }
    for (i = 0; i < info->sectors; i++)
    {
        mark(sTextures, sector[i].floorpicnum, map);
        mark(sTextures, sector[i].ceilingpicnum, map);
    }
    for (i = 0; i < info->walls; i++)
    {
        mark(sTextures, wall[i].picnum, map);
        if (wall[i].cstat & (WALLSTAT_MASKED | WALLSTAT_ONE_WAY))
            mark(sTextures, wall[i].overpicnum, map);
    }
}

static void scan(void)
{
    s32 map;

    assert(TOTAL_MAP_COUNT <= 64);
    for (map = 0; map < TOTAL_MAP_COUNT; map++)
        if (gMapInfo[map].rom_start != NULL)
            scan_map(map);
    sScanned = true;
}

void placed_describe_levels(int picnum, bool texture, char *text, size_t size)
{
    u64 levels = 0;
    size_t used;
    s32 map;
    const char *separator = "";

    if (!sScanned)
        scan();
    if ((picnum >= 0) && (picnum < MAXTILES))
        levels = texture ? sTextures[picnum] : sSprites[picnum];
    if (levels == 0)
    {
        snprintf(text, size, "NO MAP PLACEMENTS");
        return;
    }
    used = snprintf(text, size, "%s", (levels & (levels - 1)) ? "MAPS " : "MAP ");
    for (map = 0; (map < TOTAL_MAP_COUNT) && (used < size); map++)
    {
        s32 first = map;

        if (!(levels & (1ull << map)))
            continue;
        while ((map + 1 < TOTAL_MAP_COUNT) && (levels & (1ull << (map + 1))))
            map++;
        if (map == first)
            used += snprintf(text + used, size - used, "%s%d", separator, first);
        else
            used += snprintf(text + used, size - used, "%s%d-%d", separator, first, map);
        separator = ", ";
    }
}

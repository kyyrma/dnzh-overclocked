#ifndef PACKS_H
#define PACKS_H

#include <stdbool.h>
#include "static/mapinfo.h"

#define PACK_NAME_LENGTH  64
#define PACK_KEY_LENGTH   (PACK_NAME_LENGTH + 48)
#define PACK_PICTURE_PATH (PACK_NAME_LENGTH + 96)

void packs_discover(void);
void packs_scan_models(void);
void packs_start_pictures(void);
void packs_wait_pictures(void);
void packs_load(void);
void packs_apply_usage(void);

enum {
    PACK_TILES,
    PACK_TITLE,
    PACK_MENU,
    PACK_CHAPTERS,
    PACK_PRESENT_DAY,
    PACK_POST_APOCALYPSE,
    PACK_WESTERN,
    PACK_VICTORIAN,
    PACK_FINAL,
    PACK_DUKEMATCH,
    PACK_LEVELS,
    PACK_SKYBOXES,
    PACK_SKYBOX_FIRST,
    PACK_PICTURES = PACK_SKYBOX_FIRST + TOTAL_MAP_COUNT
};

static inline bool packs_is_chapter(int group)
{
    return (group >= PACK_PRESENT_DAY) && (group <= PACK_DUKEMATCH);
}

static inline bool packs_is_skybox(int group)
{
    return (group >= PACK_SKYBOX_FIRST) && (group < PACK_PICTURES);
}

static inline int packs_picture_parent(int group)
{
    return packs_is_chapter(group) ? PACK_CHAPTERS : packs_is_skybox(group) ? PACK_SKYBOXES : -1;
}

typedef struct PackPicture {
    char path[PACK_PICTURE_PATH];
    int tileIndex; /* Index into gTileInfo, or -1 for screens and skyboxes. */
    int block, entry; /* For non-tiles, block -1 means no original preview. */
    int map;
    bool enabled, is3d;
} PackPicture;

typedef struct {
    int id; /* zero-based launch position, unchanged by reordering */
    /* Contiguous replacement indices, including models with their own game settings. */
    int first, count;
    int pictureCount, chapterCount, skyboxCount;
    bool hasModels; /* Includes casing models outside the replacement list. */
    bool mixed; /* More than one entry. Each skybox or chapter counts separately. */
    PackPicture pictures[PACK_PICTURES];
} PackContent;

/* The installed list is editable. A failed save leaves the menu choice in memory. */
int packs_count(void);
const char *packs_name(int index);
const PackContent *packs_content(int index);
bool packs_enabled(int index);
bool packs_toggle(int index);
bool packs_toggle_single(int index, int model);
bool packs_toggle_picture(int index, int group);
bool packs_has_picture(const PackContent *content, int group);
const char *packs_picture_label(int group);
bool packs_move(int index, int delta);
bool packs_save_failed(void);

/* Apply live changes between frames, before looking up tiles or screen pictures. */
bool packs_refresh_images(void);
int packs_tile_count(void);
const char *packs_tile_name(int index);
const char *packs_tile_root(int index);
const char *packs_screen_root(int index, int group);

bool packs_entry_enabled(const char *key);
bool packs_set_entry(const char *key, bool enabled);

#endif

#ifndef SKYBOX_H
#define SKYBOX_H

#include "common.h"

/* A section spans one texture, with adjacent panels sharing vertex columns.
   The map supplies a sequence of tiles. A pack repeats one picture instead. */
typedef struct {
    s16 firstTile; /* -1 for a pack picture */
    s32 sections, panels, rows;
    const Vtx *vertices;
} SkyPanorama;

struct PackPicture;
void skybox_scan_pack(const char *root, struct PackPicture *pictures);
void skybox_reset(void);
const SkyPanorama *skybox_prepare(s16 firstTile);
void skybox_begin_picture(void);
void skybox_end_picture(void);

#endif

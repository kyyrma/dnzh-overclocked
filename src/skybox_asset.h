#ifndef SKYBOX_ASSET_H
#define SKYBOX_ASSET_H

#include "image.h"

#define SKYBOX_WIDTH      400
#define SKYBOX_HEIGHT     240
#define SKYBOX_MAX_WRAPS  8
#define SKYBOX_MAX_TOWERS 16

/* Field order matches the tower line. Use the 400x240 grid even for double-size images.
   A radius of 1024 reaches the panorama ring. Yaw is in degrees. */
typedef struct {
    int column, radius, height, width, yaw;
    int left, corner, right, top, bottom;
} SkyboxTower;

typedef struct {
    int wraps;
    float offset;
    float travel, originX, originY, originZ;
    float startZ, fullZ, fadeZ, endZ, stretch, rise;
    int variation, count;
    SkyboxTower towers[SKYBOX_MAX_TOWERS];
} SkyboxLayout;

bool skybox_load(int map, Picture *picture, SkyboxLayout *layout);

#endif

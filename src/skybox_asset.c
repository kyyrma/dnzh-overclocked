#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "static/mapinfo.h"

#include "file.h"
#include "packs.h"
#include "skybox.h"
#include "skybox_asset.h"

/* A picture alone is a flat panorama. All geometry and its texture coordinates
   belong to the same pack as that picture, even when packs overlap. */
static bool read_picture(const char *root, int map, Picture *picture, char *path)
{
    snprintf(path, PACK_PICTURE_PATH, "%sskyboxes/%d.png", root, map);
    if (!image_load_colour(path, picture))
        return false;
    if ((picture->width == SKYBOX_WIDTH && picture->height == SKYBOX_HEIGHT) ||
        (picture->width == 2 * SKYBOX_WIDTH && picture->height == 2 * SKYBOX_HEIGHT))
        return true;
    fprintf(stderr, "%s: expected a 400x240 or 800x480 skybox\n", path);
    free((void *)picture->pixels);
    *picture = (Picture){ 0 };
    return false;
}

static bool read_line(char *line, SkyboxLayout *layout)
{
    float v[10];
    int n = 0;

    line[strcspn(line, "#")] = 0;
    line += strspn(line, " \t");
    if (!*line)
        return true;
    char *args = line + strcspn(line, " \t");
    if (!*args)
        return false;
    *args++ = 0;
    for (;;)
    {
        char *end;
        args += strspn(args, " \t");
        if (!*args)
            break;
        if (n == ARRAY_COUNT(v))
            return false;
        v[n] = strtof(args, &end);
        if (end == args || (*end && *end != ' ' && *end != '\t') || !isfinite(v[n]) || fabsf(v[n]) > 10000000)
            return false;
        args = end;
        n++;
    }

    if (!strcmp(line, "wraps") && n == 1 && v[0] >= 1 && v[0] <= SKYBOX_MAX_WRAPS && v[0] == (int)v[0])
        layout->wraps = (int)v[0];
    else if (!strcmp(line, "offset") && n == 1 && fabsf(v[0]) <= SKYBOX_WIDTH)
        layout->offset = v[0];
    else if (!strcmp(line, "parallax") && n == 4 && v[0] >= 0 && v[0] <= 1)
    {
        layout->travel = v[0];
        layout->originX = v[1];
        layout->originY = v[2];
        layout->originZ = v[3];
    }
    else if (!strcmp(line, "lift") && n == 6 && v[0] < v[1] && v[1] <= v[2] && v[2] < v[3] && v[4] >= 0 && v[4] <= 4 &&
             v[5] >= 0 && v[5] <= 16000)
    {
        layout->startZ = v[0];
        layout->fullZ = v[1];
        layout->fadeZ = v[2];
        layout->endZ = v[3];
        layout->stretch = v[4];
        layout->rise = v[5];
    }
    else if (!strcmp(line, "variation") && n == 1 && v[0] >= 0 && v[0] <= 16 && v[0] == (int)v[0])
        layout->variation = (int)v[0];
    else if (!strcmp(line, "tower") && n == 10 && layout->count < SKYBOX_MAX_TOWERS)
    {
        for (int i = 0; i < n; i++)
            if (v[i] != (int)v[i])
                return false;
        SkyboxTower t = { (int)v[0], (int)v[1], (int)v[2], (int)v[3], (int)v[4],
                          (int)v[5], (int)v[6], (int)v[7], (int)v[8], (int)v[9] };
        if (t.column < 0 || t.column >= SKYBOX_WIDTH || t.radius < 1 || t.radius > 1024 || t.height < 1 ||
            t.height > SKYBOX_HEIGHT || t.width < 1 || t.width > SKYBOX_WIDTH || t.yaw < 0 || t.yaw > 90 ||
            t.left < 0 || t.left >= t.corner || t.corner >= t.right || t.right > SKYBOX_WIDTH || t.top < 0 ||
            t.top >= t.bottom || t.bottom >= SKYBOX_HEIGHT)
            return false;
        layout->towers[layout->count++] = t;
    }
    else
        return false;
    return true;
}

static void read_layout(const char *root, int map, SkyboxLayout *layout)
{
    char path[PACK_PICTURE_PATH];
    size_t size;
    bool missing;

    *layout = (SkyboxLayout){ .wraps = 3 };
    snprintf(path, sizeof(path), "%sskyboxes/%d.txt", root, map);
    if (!file_is_asset(path))
        return;
    char *text = file_read_limited(path, &size, &missing, 16384);
    if (missing)
        return;

    SkyboxLayout parsed = *layout;
    bool valid = text && !memchr(text, 0, size);
    int number = 1;
    if (valid)
    {
        char *line = text;
        if (size >= 3 && !memcmp(line, "\xef\xbb\xbf", 3))
            line += 3;
        while (*line)
        {
            char *end = line + strcspn(line, "\r\n");
            if (*end == '\r' && end[1] == '\n')
                *end++ = 0;
            if (*end)
                *end++ = 0;
            if (!read_line(line, &parsed))
            {
                valid = false;
                break;
            }
            line = end;
            number++;
        }
    }
    free(text);
    if (valid)
        *layout = parsed;
    else
        fprintf(stderr, "%s:%d: invalid skybox layout, using flat panorama\n", path, number);
}

void skybox_scan_pack(const char *root, PackPicture *pictures)
{
    for (int map = 0; map < TOTAL_MAP_COUNT; map++)
    {
        PackPicture *preview = &pictures[PACK_SKYBOX_FIRST + map];
        Picture picture;
        SkyboxLayout layout;

        if (!read_picture(root, map, &picture, preview->path))
        {
            preview->path[0] = 0;
            continue;
        }
        free((void *)picture.pixels);
        read_layout(root, map, &layout);
        preview->tileIndex = preview->block = -1;
        preview->map = map;
        preview->is3d = layout.count > 0;
    }
}

bool skybox_load(int map, Picture *picture, SkyboxLayout *layout)
{
    char path[PACK_PICTURE_PATH];
    for (int pack = 0; pack < packs_count(); pack++)
    {
        const char *root = packs_screen_root(pack, PACK_SKYBOX_FIRST + map);
        if (root && read_picture(root, map, picture, path))
        {
            read_layout(root, map, layout);
            return true;
        }
    }
    return false;
}

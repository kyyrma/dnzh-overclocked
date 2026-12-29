#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/16FF0.h"
#include "code0/FDE0.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "model_cmd.h"
#include "player_state.h"
#include "vec3.h"
#include "gibcap.h"

#define TRIANGLES_MAX 1024
#define LOOP_MAX      256
#define MODELS_MAX    128

#define S8_UNIT           127.0f
#define AXIS_PARALLEL_COS 0.9f
#define CAP_TEXTURE_SHARE 4.0f /* map the cap radius to a quarter of the meat texture */
#define CAP_CORNERS       3

/* per cap edge: a 3-byte vertex load header, 3 corners of 4 bytes, 2 triangle commands of 4 bytes */
#define CAP_EDGE_BYTES   (3 + (CAP_CORNERS * 4) + (2 * 4))
#define CAP_HEADER_BYTES 4 /* palette and texture commands */
#define CAP_END_BYTES    1

typedef struct {
    ModelInfo model;
    ModelVertexInfo points;
} Caps;

typedef struct {
    s32 from, to;
    bool open, used;
} Edge;

typedef struct {
    u32 points;
    s32 edge;
} EdgeKey;

typedef struct {
    ModelVertex *points;
    ModelLight *lights;
    u8 *cmd;
    s32 pointCount, cmdBytes;
    s32 width, height;
} Builder;

static ModelInfo *sCappedModels[MODELS_MAX];
static Caps sModelCaps[MODELS_MAX];

static s32 triangles_of(const ModelInfo *model, s32 pointCount, s32 (*corners)[3])
{
    const u8 *cmd;
    s32 slots[MODEL_SLOTS] = { 0 };
    s32 count = 0;
    s32 length;

    for (cmd = model->ramaddr + model->cmd_off; *cmd != CMD_END; cmd += length)
    {
        length = model_cmd_length(cmd);
        if (length == 0)
            return -1;

        switch (cmd[0])
        {
        case CMD_VERTICES_8:
        case CMD_VERTICES_16:
            model_cmd_load_points(cmd, slots);
            break;
        case CMD_TRIANGLE:
            if ((count < TRIANGLES_MAX) && model_cmd_triangle(cmd, slots, pointCount, corners[count]))
                count++;
            break;
        }
    }
    return count;
}

static bool meat_texture(const ModelInfo *meat, s32 *palette, s32 *texture)
{
    const u8 *cmd;
    s32 length;

    *palette = -1;
    *texture = -1;
    for (cmd = meat->ramaddr + meat->cmd_off; (*palette < 0) || (*texture < 0); cmd += length)
    {
        length = model_cmd_length(cmd);
        if ((length == 0) || (cmd[0] == CMD_END))
            return false;

        switch (cmd[0])
        {
        case CMD_PALETTE:
        case CMD_PALETTE_ALT:
            *palette = cmd[1];
            break;
        case CMD_TEXTURE:
        case CMD_TEXTURE_ALT:
            *texture = cmd[1];
            break;
        }
    }
    return true;
}

static void weld_points(const ModelVertex *points, s32 count, s32 *same)
{
    s32 i, j;

    for (i = 0; i < count; i++)
    {
        same[i] = i;
        for (j = 0; j < i; j++)
        {
            if ((points[j].x == points[i].x) && (points[j].y == points[i].y) && (points[j].z == points[i].z))
            {
                same[i] = same[j];
                break;
            }
        }
    }
}

static int compare_edge_keys(const void *a, const void *b)
{
    u32 x = ((const EdgeKey *)a)->points;
    u32 y = ((const EdgeKey *)b)->points;

    return (x > y) - (x < y);
}

/* an edge is open when no other triangle has the same two points, in either direction */
static s32 mark_open_edges(Edge *edges, s32 count, EdgeKey *keys)
{
    s32 open = 0;
    s32 i;
    bool sameBefore, sameAfter;

    for (i = 0; i < count; i++)
    {
        keys[i].points = ((u32)MIN(edges[i].from, edges[i].to) << 16) | (u32)MAX(edges[i].from, edges[i].to);
        keys[i].edge = i;
    }
    qsort(keys, count, sizeof(*keys), compare_edge_keys);
    for (i = 0; i < count; i++)
    {
        sameBefore = (i > 0) && (keys[i - 1].points == keys[i].points);
        sameAfter = ((i + 1) < count) && (keys[i + 1].points == keys[i].points);
        edges[keys[i].edge].open = !sameBefore && !sameAfter;
        open += edges[keys[i].edge].open;
    }
    return open;
}

static void add_corner(Builder *builder, s32 point, f32 s, f32 t)
{
    u8 *cmd = &builder->cmd[builder->cmdBytes];

    cmd[0] = (u8)(point >> 8);
    cmd[1] = (u8)(point & 0xFF);
    cmd[2] = (u8)(s8)CLAMP(s, -S8_UNIT, S8_UNIT);
    cmd[3] = (u8)(s8)CLAMP(t, -S8_UNIT, S8_UNIT);
    builder->cmdBytes += 4;
}

static void add_point(Builder *builder, const f32 at[3], const f32 normal[3])
{
    ModelVertex *point = &builder->points[builder->pointCount];
    ModelLight *light = &builder->lights[builder->pointCount];
    s32 axis;

    point->x = (s16)lroundf(at[0]);
    point->y = (s16)lroundf(at[1]);
    point->z = (s16)lroundf(at[2]);
    memset(light, 0, sizeof(*light));
    for (axis = 0; axis < 3; axis++)
        light->n[axis] = (s8)lroundf(normal[axis] * S8_UNIT);
    builder->pointCount++;
}

static void cap_loop(Builder *builder, const ModelVertex *points, const s32 *loop, s32 length, const f32 middle[3])
{
    f32 centre[3] = { 0.0f, 0.0f, 0.0f };
    f32 normal[3] = { 0.0f, 0.0f, 0.0f };
    f32 across[3], up[3], at[3];
    f32 reach = 0.0f;
    f32 offset, s[LOOP_MAX], t[LOOP_MAX];
    s32 first = builder->pointCount;
    s32 i, axis;
    u8 *cmd;

    for (i = 0; i < length; i++)
    {
        const ModelVertex *now = &points[loop[i]];
        const ModelVertex *next = &points[loop[(i + 1) % length]];

        centre[0] += now->x;
        centre[1] += now->y;
        centre[2] += now->z;
        /* Newell's method for the loop normal */
        normal[0] += (f32)(now->y - next->y) * (now->z + next->z);
        normal[1] += (f32)(now->z - next->z) * (now->x + next->x);
        normal[2] += (f32)(now->x - next->x) * (now->y + next->y);
    }
    for (axis = 0; axis < 3; axis++)
        centre[axis] /= length;

    if (vec3_normalise(normal) <= 0.0f)
        return;
    offset = 0.0f;
    for (axis = 0; axis < 3; axis++)
        offset += normal[axis] * (centre[axis] - middle[axis]);
    if (offset < 0.0f)
        vec3_scale(normal, -1.0f);

    if (fabsf(normal[0]) < AXIS_PARALLEL_COS)
    {
        across[0] = 0.0f;
        across[1] = normal[2];
        across[2] = -normal[1];
    }
    else
    {
        across[0] = -normal[2];
        across[1] = 0.0f;
        across[2] = normal[0];
    }
    vec3_normalise(across);
    vec3_cross(normal, across, up);

    for (i = 0; i < length; i++)
    {
        f32 away[3] = { points[loop[i]].x - centre[0], points[loop[i]].y - centre[1], points[loop[i]].z - centre[2] };

        s[i] = vec3_dot(away, across);
        t[i] = vec3_dot(away, up);
        reach = MAX(reach, sqrtf((s[i] * s[i]) + (t[i] * t[i])));
    }
    if (reach < 1.0f)
        return;

    add_point(builder, centre, normal);
    for (i = 0; i < length; i++)
    {
        at[0] = points[loop[i]].x;
        at[1] = points[loop[i]].y;
        at[2] = points[loop[i]].z;
        add_point(builder, at, normal);
        s[i] *= (builder->width / CAP_TEXTURE_SHARE) / reach;
        t[i] *= (builder->height / CAP_TEXTURE_SHARE) / reach;
    }

    for (i = 0; i < length; i++)
    {
        s32 next = (i + 1) % length;

        cmd = &builder->cmd[builder->cmdBytes];
        cmd[0] = CMD_VERTICES_16;
        cmd[1] = 0;
        cmd[2] = CAP_CORNERS;
        builder->cmdBytes += 3;
        add_corner(builder, first, 0.0f, 0.0f);
        add_corner(builder, first + 1 + i, s[i], t[i]);
        add_corner(builder, first + 1 + next, s[next], t[next]);
        cmd = &builder->cmd[builder->cmdBytes];
        cmd[0] = CMD_TRIANGLE;
        cmd[1] = 0;
        cmd[2] = 1;
        cmd[3] = 2;
        cmd[4] = CMD_TRIANGLE;
        cmd[5] = 0;
        cmd[6] = 2;
        cmd[7] = 1;
        builder->cmdBytes += 8;
    }
}

static void cap_openings(Builder *builder, const ModelVertex *points, Edge *edges, s32 count, const f32 middle[3])
{
    s32 loop[LOOP_MAX];
    s32 e, k, length, at, next;

    for (e = 0; e < count; e++)
    {
        if (!edges[e].open || edges[e].used)
            continue;

        edges[e].used = true;
        loop[0] = edges[e].from;
        length = 1;
        at = edges[e].to;
        while ((at != loop[0]) && (length < LOOP_MAX))
        {
            next = -1;
            for (k = 0; (k < count) && (next < 0); k++)
                if (edges[k].open && !edges[k].used && (edges[k].from == at))
                    next = k;
            if (next < 0)
                break;
            loop[length++] = at;
            edges[next].used = true;
            at = edges[next].to;
        }
        if ((at == loop[0]) && (length >= 3))
            cap_loop(builder, points, loop, length, middle);
    }
}

static void build_caps(Caps *caps, ModelInfo *gib)
{
    ModelInfo *meat = prop_model(MEAT_CHUNK_FIRST);
    const ModelVertex *points;
    s32(*corners)[3] = NULL;
    s32 *same = NULL;
    Edge *edges = NULL;
    EdgeKey *keys = NULL;
    Builder builder;
    f32 middle[3];
    s32 count = 0;
    s32 pointCount, triangles, palette, texture, open, i;
    s32 cmdOffset;
    u8 *data;

    memset(&builder, 0, sizeof(builder));
    if ((meat == NULL) || (gib->vertex_info == NULL) || (meat->vertex_info == NULL))
        return;
    loadModel(gib);
    loadModel(meat);
    if (!meat_texture(meat, &palette, &texture))
        return;

    builder.width = ((ModelTextureInfo *)(meat->ramaddr + meat->texture_info_off))[texture].dimx;
    builder.height = ((ModelTextureInfo *)(meat->ramaddr + meat->texture_info_off))[texture].dimy;
    points = (const ModelVertex *)gib->vertex_info->ramaddr;
    pointCount = gib->vertex_size / (s32)sizeof(ModelVertex);
    corners = malloc(TRIANGLES_MAX * sizeof(*corners));
    same = malloc(pointCount * sizeof(*same));
    edges = malloc(TRIANGLES_MAX * 3 * sizeof(*edges));
    keys = malloc(TRIANGLES_MAX * 3 * sizeof(*keys));
    triangles = (corners != NULL) ? triangles_of(gib, pointCount, corners) : -1;
    if ((same == NULL) || (edges == NULL) || (keys == NULL) || (triangles <= 0))
        goto done;

    weld_points(points, pointCount, same);
    for (i = 0; i < triangles; i++)
    {
        s32 a = same[corners[i][0]];
        s32 b = same[corners[i][1]];
        s32 c = same[corners[i][2]];

        if ((a == b) || (b == c) || (c == a))
            continue;
        edges[count++] = (Edge){ a, b, false, false };
        edges[count++] = (Edge){ b, c, false, false };
        edges[count++] = (Edge){ c, a, false, false };
    }
    open = mark_open_edges(edges, count, keys);
    if (open == 0)
        goto done;

    builder.points = malloc((open * 2) * sizeof(*builder.points));
    builder.lights = malloc((open * 2) * sizeof(*builder.lights));
    builder.cmd = malloc(CAP_HEADER_BYTES + (open * CAP_EDGE_BYTES) + CAP_END_BYTES);
    if ((builder.points == NULL) || (builder.lights == NULL) || (builder.cmd == NULL))
        goto done;

    builder.cmd[0] = CMD_PALETTE;
    builder.cmd[1] = (u8)palette;
    builder.cmd[2] = CMD_TEXTURE;
    builder.cmd[3] = (u8)texture;
    builder.cmdBytes = CAP_HEADER_BYTES;

    middle[0] = (gib->xmin + gib->xmax) / 2.0f;
    middle[1] = (gib->ymin + gib->ymax) / 2.0f;
    middle[2] = (gib->zmin + gib->zmax) / 2.0f;
    cap_openings(&builder, points, edges, count, middle);
    builder.cmd[builder.cmdBytes++] = CMD_END;
    if ((builder.pointCount == 0) || ((builder.pointCount * sizeof(ModelVertex)) > INT16_MAX) ||
        ((MODEL_DSIZE(meat) + builder.cmdBytes + (builder.pointCount * sizeof(ModelLight))) > UINT16_MAX))
        goto done;

    /* the meat prop's data comes first so that its texture offsets stay valid */
    cmdOffset = MODEL_DSIZE(meat);
    data = malloc(cmdOffset + builder.cmdBytes + (builder.pointCount * sizeof(ModelLight)));
    if (data == NULL)
        goto done;
    memcpy(data, meat->ramaddr, cmdOffset);
    memcpy(&data[cmdOffset], builder.cmd, builder.cmdBytes);
    memcpy(&data[cmdOffset + builder.cmdBytes], builder.lights, builder.pointCount * sizeof(ModelLight));

    caps->points.ramaddr = (u8 *)builder.points;
    caps->points.size = (s16)(builder.pointCount * sizeof(ModelVertex));
    caps->model = *gib;
    caps->model.ramaddr = data;
    caps->model.texture_info_off = meat->texture_info_off;
    caps->model.cmd_off = (u16)cmdOffset;
    caps->model.lights_off = (u16)(cmdOffset + builder.cmdBytes);
    caps->model.vertex_size = caps->points.size;
    caps->model.vertex_info = &caps->points;
    builder.points = NULL;

done:
    free(builder.points);
    free(builder.lights);
    free(builder.cmd);
    free(corners);
    free(same);
    free(edges);
    free(keys);
}

/* every fourth pig and zombie part is a head, which is open in several places and stays uncapped */
static bool is_capped(s16 picnum)
{
    if ((picnum >= ENFORCER_PARTS_FIRST) && (picnum < PIG_PARTS_FIRST))
        return true;
    if ((picnum >= PIG_PARTS_FIRST) && (picnum <= ZOMBIE_PARTS_LAST))
        return ((picnum - PIG_PARTS_FIRST) % PARTS_PER_BODY) != 0;
    return (picnum >= CYBORG_ENFORCER_PARTS_FIRST) && (picnum <= CYBORG_ENFORCER_PARTS_LAST);
}

void gibcap_draw(s16 picnum)
{
    if (is_capped(picnum))
        gibcap_draw_model(prop_model(picnum));
}

void gibcap_draw_model(ModelInfo *model)
{
    s32 i;

    if (!configGibbing || (model == NULL))
        return;
    for (i = 0; i < MODELS_MAX; i++)
        if ((sCappedModels[i] == NULL) || (sCappedModels[i] == model))
            break;
    if (i == MODELS_MAX)
        return;
    if (sCappedModels[i] == NULL)
    {
        sCappedModels[i] = model;
        build_caps(&sModelCaps[i], model);
    }
    if (sModelCaps[i].model.ramaddr != NULL)
        drawModel(&sModelCaps[i].model);
}

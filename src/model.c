#include <math.h>
#include <SDL_atomic.h>
#include <SDL_stdinc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CGLTF_IMPLEMENTATION
#include "../libs/cgltf/cgltf.h"

#include "common.h"
#include "code0/main.h"
#include "code0/9410.h"
#include "code0/code0.h"
#include "code0/FDE0.h"
#include "code0/graphics.h"

#include "banks.h"
#include "file.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "image.h"
#include "imagefile.h"
#include "mathutil.h"
#include "samples.h"
#include "model.h"

#define VERTEX_SCALE_MAX    16.0f
#define VERTEX_COORD_MAX    32000.0f
#define TEXCOORD_MAX        32767.0f
#define TEXCOORD_PER_TEXEL  32.0f
/* Treat a coordinate just below an integer as exact when choosing the UV shift.
   Otherwise a tiny negative value shifts the whole triangle by one repeat. */
#define TEXCOORD_SLACK      0.0001f
/* Some original models hang over the edge of a picture by up to two texels. */
#define TEXCOORD_OVERHANG   0.05f
#define TEXTURE_SIDE_MAX    512
/* Native Fast3D has 128 slots. gSPVertex encodes the end in seven bits,
   so at slot zero 126 is the largest batch of whole triangle pairs. */
#define VERTEX_BATCH_MAX    126
#define LOAD_TILE_COMMANDS  16 /* two seven-command tiles and the eye mask on/off pair */
#define COMMANDS_PER_PART   3
#define SOLID_SIDE          4
#define SOLID_SIZE          (SOLID_SIDE * SOLID_SIDE * IMAGE_RGBA32_BYTES)
#define ROW_ALIGN           4
#define PATH_LENGTH         1024
#define MODEL_BYTES_MAX     (64 * 1024 * 1024)
#define SPARSE_HINT         " (sparse accessors are unsupported)"
#define CLIP_VARIANTS_MAX   16
#define TEXTURE_SCALE_FULL  0xFFFF
#define TEXTURE_SCALE_GAME  0x8000
#define CUE_SCALE_MIN       0.01f
#define FLIPBOOK_FIRST      "_frame00.png"
#define FLIPBOOK_FRAMES_MAX 64
#define FLIPBOOK_TICKS      4
#define IMAGE_BUCKETS       1024
#define IMAGES_PER_BUCKET   8
#define IMAGE_HASH_SAMPLES  64
#define FNV_OFFSET_BASIS    2166136261u
#define FNV_PRIME           16777619u

enum { PATH_TRANSLATION, PATH_ROTATION, PATH_SCALE, PATH_KIND_COUNT };

typedef struct {
    f32 *times, *values;
    s32 count, components;
    bool stepped;
} Track;

typedef struct {
    u8 **frames;
    Gfx **loads; /* Texture commands in the mesh display lists. */
    s32 count, shown, loadCount;
} Flipbook;

typedef struct {
    Picture base;
    const u8 *damaged;
    Flipbook book;
} ModelTexture;

/* Identical model images can share both pixels and a renderer cache entry.
   A full bucket leaves ownership with the model, as for any unshared image. */
typedef struct {
    const u8 *pixels;
    s32 width, height, users;
} SharedImage;

static SharedImage sImages[IMAGE_BUCKETS][IMAGES_PER_BUCKET];
static SDL_SpinLock sImageLock;

typedef struct {
    const char *name;
    f32 ticks;
    Track *tracks;
    ModelCue *cues;
    s32 cueCount;
} Clip;

typedef struct {
    Gfx *list, *damaged;
    f32 scale;
} Mesh;

struct Model {
    cgltf_data *data;
    PropProperties *prop;
    Mesh *meshes;
    ModelTexture *textures;
    u8 (*solidTextures)[SOLID_SIZE];
    Gfx *restList, *damagedList;
    Mtx *restMatrices;
    Matrix4f *worlds;
    bool *posed;
    Clip *clips;
    const cgltf_node *markers[MARKER_COUNT];
    Matrix4f handInverse, armsRest, markerRest[MARKER_COUNT];
    f32 low[3], high[3];
    bool hasBounds, limb, allEmbedded, hasFlipbooks;
    s32 partCount, clipCount;
};

static const char *const sFiles[] = { "model.glb", "model.gltf" };
static const char *const sMarkers[MARKER_COUNT] = {
    [MARKER_BOWL] = "bowl",
    [MARKER_HAND] = "hand",
    [MARKER_MUZZLE] = "muzzle",
    [MARKER_ARMS] = "arms",
    [MARKER_FOREGRIP] = "foregrip",
    [MARKER_FRONT_HAND] = "front_hand",
    [MARKER_EYE] = "eye",
    [MARKER_COVERS_FRONT_HAND] = "covers_front_hand",
};
static const s32 sComponents[PATH_KIND_COUNT] = { [PATH_TRANSLATION] = 3, [PATH_ROTATION] = 4, [PATH_SCALE] = 3 };
static const Matrix4f sIdentity = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };

static void invert_affine(Matrix4f m, Matrix4f out)
{
    f32 determinant = (m[0][0] * ((m[1][1] * m[2][2]) - (m[1][2] * m[2][1]))) -
                      (m[1][0] * ((m[0][1] * m[2][2]) - (m[0][2] * m[2][1]))) +
                      (m[2][0] * ((m[0][1] * m[1][2]) - (m[0][2] * m[1][1])));
    Matrix4f result;
    s32 column, row;

    memcpy(result, sIdentity, sizeof(Matrix4f));
    if (determinant != 0.0f)
    {
        result[0][0] = ((m[1][1] * m[2][2]) - (m[1][2] * m[2][1])) / determinant;
        result[0][1] = ((m[0][2] * m[2][1]) - (m[0][1] * m[2][2])) / determinant;
        result[0][2] = ((m[0][1] * m[1][2]) - (m[0][2] * m[1][1])) / determinant;
        result[1][0] = ((m[1][2] * m[2][0]) - (m[1][0] * m[2][2])) / determinant;
        result[1][1] = ((m[0][0] * m[2][2]) - (m[0][2] * m[2][0])) / determinant;
        result[1][2] = ((m[0][2] * m[1][0]) - (m[0][0] * m[1][2])) / determinant;
        result[2][0] = ((m[1][0] * m[2][1]) - (m[1][1] * m[2][0])) / determinant;
        result[2][1] = ((m[0][1] * m[2][0]) - (m[0][0] * m[2][1])) / determinant;
        result[2][2] = ((m[0][0] * m[1][1]) - (m[0][1] * m[1][0])) / determinant;
        for (row = 0; row < 3; row++)
            for (column = 0; column < 3; column++)
                result[3][row] -= result[column][row] * m[3][column];
    }
    memcpy(out, result, sizeof(Matrix4f));
}

static bool has_suffix(const char *name, const char *suffix)
{
    size_t length = (name != NULL) ? strlen(name) : 0;
    size_t needed = strlen(suffix);

    return (length >= needed) && (strcmp(&name[length - needed], suffix) == 0) &&
           ((length == needed) || (name[length - needed - 1] == '_'));
}

static void sample_track(const Track *track, f32 ticks, f32 *value)
{
    const f32 *next;
    f32 t = 0.0f;
    f32 dot = 0.0f;
    f32 lengthSquared = 0.0f;
    f32 sign, length;
    s32 from = 0;
    s32 i;

    if (track->count == 0)
        return;
    while ((from + 1 < track->count) && (track->times[from + 1] <= ticks))
        from++;
    memcpy(value, &track->values[from * track->components], track->components * sizeof(f32));
    if ((from + 1 >= track->count) || track->stepped)
        return;

    next = &track->values[(from + 1) * track->components];
    if (track->times[from + 1] > track->times[from])
        t = CLAMP((ticks - track->times[from]) / (track->times[from + 1] - track->times[from]), 0.0f, 1.0f);
    for (i = 0; i < track->components; i++)
        dot += value[i] * next[i];
    /* q and -q represent the same rotation. Interpolate towards the nearer quaternion. */
    sign = ((track->components == 4) && (dot < 0.0f)) ? -1.0f : 1.0f;
    for (i = 0; i < track->components; i++)
    {
        value[i] += ((sign * next[i]) - value[i]) * t;
        lengthSquared += value[i] * value[i];
    }
    if ((track->components == 4) && (lengthSquared > 0.0f))
    {
        length = sqrtf(lengthSquared);
        for (i = 0; i < 4; i++)
            value[i] /= length;
    }
}

static Mesh *node_mesh(Model *model, cgltf_size node)
{
    const cgltf_mesh *mesh = model->data->nodes[node].mesh;

    return (mesh != NULL) ? &model->meshes[cgltf_mesh_index(model->data, mesh)] : NULL;
}

static void local_matrix(const Model *model, const cgltf_node *node, s32 clip, f32 ticks, Matrix4f out)
{
    cgltf_node posed = *node;

    if ((clip >= 0) && !node->has_matrix)
    {
        cgltf_size index = cgltf_node_index(model->data, node);
        const Track *tracks = &model->clips[clip].tracks[index * PATH_KIND_COUNT];

        sample_track(&tracks[PATH_TRANSLATION], ticks, posed.translation);
        sample_track(&tracks[PATH_ROTATION], ticks, posed.rotation);
        sample_track(&tracks[PATH_SCALE], ticks, posed.scale);
    }
    cgltf_node_transform_local(&posed, (cgltf_float *)out);
}

static void posed_world(Model *model, cgltf_size node, s32 clip, f32 ticks)
{
    const cgltf_node *parent = model->data->nodes[node].parent;
    cgltf_size above;

    if (model->posed[node])
        return;
    model->posed[node] = true;
    local_matrix(model, &model->data->nodes[node], clip, ticks, model->worlds[node]);
    if (parent == NULL)
        return;
    /* The first-person arms carry the weapon. Inheriting their motion here would apply it twice. */
    if (parent == model->markers[MARKER_ARMS])
    {
        grMtxCatF(model->worlds[node], model->armsRest, model->worlds[node]);
        return;
    }
    above = cgltf_node_index(model->data, parent);
    posed_world(model, above, clip, ticks);
    grMtxCatF(model->worlds[node], model->worlds[above], model->worlds[node]);
}

static void hand_space_matrix(const Model *model, Matrix4f world, Matrix4f out)
{
    s32 column, axis;

    grMtxCatF(world, (f32(*)[4])model->handInverse, out);
    for (column = 0; column < 4; column++)
        for (axis = 0; axis < 3; axis++)
            out[column][axis] *= GLTF_AXIS_SIGN(axis);
}

static void draw_matrix(const Model *model, const Mesh *mesh, Matrix4f world, Mtx *matrix)
{
    Matrix4f placed;
    s32 column, row;

    hand_space_matrix(model, world, placed);
    for (column = 0; column < 4; column++)
        for (row = 0; row < 3; row++)
            placed[column][row] *= (column < 3) ? (1.0f / mesh->scale) : GLTF_UNITS_PER_METRE;
    grMtxF2L(placed, matrix);
}

static void emit_parts(Model *model, s32 clip, f32 ticks, Gfx **gfx, Mtx *matrices, bool damaged)
{
    cgltf_size i;
    s32 part = 0;

    memset(model->posed, 0, model->data->nodes_count * sizeof(bool));
    for (i = 0; i < model->data->nodes_count; i++)
    {
        const Mesh *mesh = node_mesh(model, i);

        if ((mesh == NULL) || (mesh->list == NULL))
            continue;
        posed_world(model, i, clip, ticks);
        draw_matrix(model, mesh, model->worlds[i], &matrices[part]);
        gSPMatrix((*gfx)++, &matrices[part++], G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
        gSPDisplayList((*gfx)++, (damaged && mesh->damaged) ? mesh->damaged : mesh->list);
        gSPPopMatrix((*gfx)++, G_MTX_MODELVIEW);
    }
}

static s32 wrap_mask(s32 side)
{
    s32 mask = 0;

    if (side & (side - 1))
        return G_TX_NOMASK;
    while ((1 << mask) < side)
        mask++;
    return mask;
}

static s32 row_stride(s32 width)
{
    return (width + ROW_ALIGN - 1) & ~(ROW_ALIGN - 1);
}

static u8 *pad_rows(u8 *pixels, s32 width, s32 height)
{
    s32 stride = row_stride(width);
    s32 x, y;
    bool wraps = wrap_mask(width) != G_TX_NOMASK;
    u8 *rows;

    if (stride == width)
        return pixels;
    rows = (u8 *)malloc((size_t)stride * height * IMAGE_RGBA32_BYTES);
    for (y = 0; (rows != NULL) && (y < height); y++)
        for (x = 0; x < stride; x++)
            memcpy(&rows[((y * stride) + x) * IMAGE_RGBA32_BYTES],
                   &pixels[((y * width) + (wraps ? (x % width) : MIN(x, width - 1))) * IMAGE_RGBA32_BYTES],
                   IMAGE_RGBA32_BYTES);
    free(pixels);
    return rows;
}

static void halve(Picture *texture)
{
    u8 *pixels = (u8 *)texture->pixels;
    s32 width = MAX(texture->width / 2, 1);
    s32 height = MAX(texture->height / 2, 1);
    s32 x, y, i, left, right;

    for (y = 0; y < height; y++)
    {
        const u8 *top = &pixels[(y * 2) * texture->width * IMAGE_RGBA32_BYTES];
        const u8 *bottom = &pixels[MIN((y * 2) + 1, texture->height - 1) * texture->width * IMAGE_RGBA32_BYTES];

        for (x = 0; x < width; x++)
            for (i = 0; i < IMAGE_RGBA32_BYTES; i++)
            {
                left = ((x * 2) * IMAGE_RGBA32_BYTES) + i;
                right = (MIN((x * 2) + 1, texture->width - 1) * IMAGE_RGBA32_BYTES) + i;
                pixels[(((y * width) + x) * IMAGE_RGBA32_BYTES) + i] =
                    (top[left] + top[right] + bottom[left] + bottom[right] + 2) / 4;
            }
    }
    texture->width = width;
    texture->height = height;
}

static bool local_uri(const char *uri, char *name, size_t size)
{
    size_t length;

    if ((uri == NULL) || (strlen(uri) >= size))
        return false;
    strcpy(name, uri);
    length = cgltf_decode_uri(name);
    return (length == strlen(name)) && file_is_local_path(name);
}

static bool prepare_texture(u8 *pixels, Picture *texture)
{
    bool reduced = false;

    if ((pixels == NULL) || (texture->width <= 0) || (texture->height <= 0))
    {
        free(pixels);
        return false;
    }

    texture->pixels = pixels;
    while ((texture->width > TEXTURE_SIDE_MAX) || (texture->height > TEXTURE_SIDE_MAX))
    {
        halve(texture);
        reduced = true;
    }
    /* Halving works in place. Shrink the buffer here unless pad_rows will replace it. */
    if (reduced && (row_stride(texture->width) == texture->width))
    {
        u8 *smaller = (u8 *)realloc(pixels, (size_t)texture->width * texture->height * IMAGE_RGBA32_BYTES);

        if (smaller != NULL)
            texture->pixels = smaller;
    }
    texture->pixels = pad_rows((u8 *)texture->pixels, texture->width, texture->height);
    return texture->pixels != NULL;
}

static bool load_texture(const char *folder, const cgltf_image *image, Picture *texture)
{
    char path[PATH_LENGTH], name[PATH_LENGTH];
    u8 *pixels = NULL;

    if (local_uri(image->uri, name, sizeof(name)))
    {
        if (snprintf(path, sizeof(path), "%s/%s", folder, name) < PATH_LENGTH)
            pixels = imagefile_load(path, &texture->width, &texture->height);
    }
    else if (image->buffer_view != NULL)
        pixels = imagefile_decode(cgltf_buffer_view_data(image->buffer_view), image->buffer_view->size, &texture->width,
                                  &texture->height);
    return prepare_texture(pixels, texture);
}

static SharedImage *image_bucket(const u8 *pixels, size_t bytes)
{
    u32 hash = FNV_OFFSET_BASIS;
    size_t i, stride = (bytes / IMAGE_HASH_SAMPLES) | 1;

    for (i = 0; i < bytes; i += stride)
        hash = (hash ^ pixels[i]) * FNV_PRIME;
    return sImages[(hash ^ (hash >> 16)) % IMAGE_BUCKETS];
}

static const u8 *share_image(const Picture *texture)
{
    size_t bytes = (size_t)row_stride(texture->width) * texture->height * IMAGE_RGBA32_BYTES;
    SharedImage *bucket = image_bucket(texture->pixels, bytes);
    SharedImage *empty = NULL;
    s32 i;

    SDL_AtomicLock(&sImageLock);
    for (i = 0; i < IMAGES_PER_BUCKET; i++)
    {
        SharedImage *other = &bucket[i];

        if (!other->users)
            empty = other;
        else if ((other->width == texture->width) && (other->height == texture->height) &&
                 (memcmp(other->pixels, texture->pixels, bytes) == 0))
        {
            const u8 *shared = other->pixels;

            other->users++;
            SDL_AtomicUnlock(&sImageLock);
            free((void *)texture->pixels);
            return shared;
        }
    }
    if (empty)
        *empty = (SharedImage){ texture->pixels, texture->width, texture->height, 1 };
    SDL_AtomicUnlock(&sImageLock);
    return texture->pixels;
}

static void release_image(const u8 *pixels, s32 width, s32 height)
{
    SharedImage *bucket;
    s32 i;

    if (!pixels)
        return;
    bucket = image_bucket(pixels, (size_t)row_stride(width) * height * IMAGE_RGBA32_BYTES);
    SDL_AtomicLock(&sImageLock);
    for (i = 0; i < IMAGES_PER_BUCKET; i++)
        if (bucket[i].pixels == pixels)
        {
            if (--bucket[i].users)
            {
                SDL_AtomicUnlock(&sImageLock);
                return;
            }
            bucket[i].pixels = NULL;
            break;
        }
    SDL_AtomicUnlock(&sImageLock);
    free((void *)pixels);
}

static const u8 *load_damaged(const Model *model, const char *folder, cgltf_size index)
{
    const cgltf_image *image = &model->data->images[index];
    const Picture *base = &model->textures[index].base;
    char name[PATH_LENGTH], path[PATH_LENGTH];
    Picture texture;
    size_t length;

    /* With no external names to collide with, number embedded images in glTF order. */
    if (model->allEmbedded)
        snprintf(name, sizeof(name), "texture_%02zu.png", index);
    else if (!local_uri(image->uri, name, sizeof(name)))
        return NULL;
    length = strlen(name);
    if ((length <= 4) || (strcmp(name + length - 4, ".png") != 0))
        return NULL;
    name[length - 4] = '\0';
    if (snprintf(path, sizeof(path), "%s/%s_damaged.png", folder, name) >= PATH_LENGTH)
        return NULL;
    if (!prepare_texture(imagefile_load(path, &texture.width, &texture.height), &texture))
        return NULL;
    if ((texture.width == base->width) && (texture.height == base->height))
        return share_image(&texture);
    fprintf(stderr, "%s: ignoring damaged image of a different size\n", path);
    free((void *)texture.pixels);
    return NULL;
}

static void load_flipbook(const char *folder, const cgltf_image *image, const Picture *first, Flipbook *book)
{
    char path[PATH_LENGTH], name[PATH_LENGTH];
    u8 *frames[FLIPBOOK_FRAMES_MAX];
    size_t length;
    s32 count = 1, i;

    if (!local_uri(image->uri, name, sizeof(name)) || ((length = strlen(name)) < sizeof(FLIPBOOK_FIRST)) ||
        (strcmp(&name[length - (sizeof(FLIPBOOK_FIRST) - 1)], FLIPBOOK_FIRST) != 0))
        return;
    for (; count < FLIPBOOK_FRAMES_MAX; count++)
    {
        Picture frame;

        snprintf(&name[length - (sizeof(FLIPBOOK_FIRST) - 1)], sizeof(FLIPBOOK_FIRST), "_frame%02d.png", count);
        if (snprintf(path, sizeof(path), "%s/%s", folder, name) >= PATH_LENGTH)
            break;
        if (!prepare_texture(imagefile_load(path, &frame.width, &frame.height), &frame))
            break;
        if ((frame.width != first->width) || (frame.height != first->height))
        {
            free((void *)frame.pixels);
            break;
        }
        frames[count] = (u8 *)frame.pixels;
    }
    if (count < 2)
        return;
    book->frames = (u8 **)malloc(count * sizeof(u8 *));
    if (book->frames == NULL)
    {
        for (i = 1; i < count; i++)
            free(frames[i]);
        return;
    }
    frames[0] = (u8 *)first->pixels;
    memcpy(book->frames, frames, count * sizeof(u8 *));
    book->count = count;
}

static void note_flipbook_load(Flipbook *book, Gfx *load)
{
    Gfx **loads = (Gfx **)realloc(book->loads, (book->loadCount + 1) * sizeof(Gfx *));

    if (loads == NULL)
        return;
    book->loads = loads;
    book->loads[book->loadCount++] = load;
}

static void turn_flipbooks(Model *model)
{
    cgltf_size i;

    for (i = 0; i < model->data->images_count; i++)
    {
        ModelTexture *texture = &model->textures[i];
        Flipbook *book = &texture->book;
        s32 shown = (book->count > 1) ? ((gGameTicks / FLIPBOOK_TICKS) % book->count) : 0;
        s32 load;

        if (shown == book->shown)
            continue;
        for (load = 0; load < book->loadCount; load++)
            gDPSetTextureImage(book->loads[load], G_IM_FMT_RGBA, G_IM_SIZ_32b, row_stride(texture->base.width),
                               book->frames[shown]);
        book->shown = shown;
    }
}

static u8 srgb_byte(f32 linear)
{
    f32 encoded = (linear <= 0.0031308f) ? (linear * 12.92f) : ((1.055f * powf(linear, 1.0f / 2.4f)) - 0.055f);

    return (u8)CLAMP((encoded * 255.0f) + 0.5f, 0.0f, 255.0f);
}

static const cgltf_image *material_image(const cgltf_material *material)
{
    return ((material != NULL) && material->has_pbr_metallic_roughness &&
            (material->pbr_metallic_roughness.base_color_texture.texture != NULL))
               ? material->pbr_metallic_roughness.base_color_texture.texture->image
               : NULL;
}

static bool load_material_image(Model *model, const char *folder, const cgltf_image *image)
{
    cgltf_size index = cgltf_image_index(model->data, image);
    ModelTexture *texture = &model->textures[index];

    if (texture->base.pixels != NULL)
        return true;
    if (!load_texture(folder, image, &texture->base))
    {
        fprintf(stderr, "%s: cannot read the image %s\n", folder,
                (image->uri != NULL) ? image->uri : "inside the model");
        return false;
    }
    texture->base.pixels = share_image(&texture->base);
    load_flipbook(folder, image, &texture->base, &texture->book);
    if (texture->book.count > 1)
        model->hasFlipbooks = true;
    if (model->limb && !texture->book.count)
        texture->damaged = load_damaged(model, folder, index);
    return true;
}

static void solid_texture(Model *model, const cgltf_material *material, Picture *texture)
{
    static const f32 white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    bool shaded = (material != NULL) && material->has_pbr_metallic_roughness;
    const f32 *colour = shaded ? material->pbr_metallic_roughness.base_color_factor : white;
    u8 *solid;
    s32 i;

    solid = model->solidTextures[(material != NULL) ? cgltf_material_index(model->data, material)
                                                    : model->data->materials_count];
    solid[0] = srgb_byte(colour[0]);
    solid[1] = srgb_byte(colour[1]);
    solid[2] = srgb_byte(colour[2]);
    solid[3] = 255;
    for (i = 1; i < SOLID_SIDE * SOLID_SIDE; i++)
        memcpy(solid + i * IMAGE_RGBA32_BYTES, solid, IMAGE_RGBA32_BYTES);
    texture->pixels = solid;
    texture->width = texture->height = SOLID_SIDE;
}

static s32 vertex_count(const cgltf_primitive *primitive)
{
    const cgltf_accessor *positions = cgltf_find_accessor(primitive, cgltf_attribute_type_position, 0);

    if ((primitive->type != cgltf_primitive_type_triangles) || (positions == NULL) ||
        (positions->type != cgltf_type_vec3))
        return 0;
    return (s32)(((primitive->indices != NULL) ? primitive->indices->count : positions->count) / 3) * 3;
}

static f32 mesh_vertex_scale(const cgltf_mesh *mesh)
{
    f32 furthest = 0.0f;
    f32 scale = VERTEX_SCALE_MAX;
    f32 position[3];
    cgltf_size i, j;
    s32 axis;

    for (i = 0; i < mesh->primitives_count; i++)
    {
        const cgltf_accessor *positions = cgltf_find_accessor(&mesh->primitives[i], cgltf_attribute_type_position, 0);

        for (j = 0; (positions != NULL) && (j < positions->count); j++)
            if (cgltf_accessor_read_float(positions, j, position, 3))
                for (axis = 0; axis < 3; axis++)
                    furthest = MAX(furthest, fabsf(position[axis]));
    }
    while (furthest * GLTF_UNITS_PER_METRE * scale > VERTEX_COORD_MAX)
        scale *= 0.5f;
    return scale;
}

/* Emission selects full brightness. The visible image still comes from base colour. */
static bool material_glows(const cgltf_material *material)
{
    return (material != NULL) &&
           ((material->emissive_texture.texture != NULL) || (material->emissive_factor[0] > 0.0f) ||
            (material->emissive_factor[1] > 0.0f) || (material->emissive_factor[2] > 0.0f));
}

static const char *fill_vertices(const cgltf_primitive *primitive, const Picture *texture, f32 scale, bool glows,
                                 Vtx *vertices, s32 count)
{
    const cgltf_accessor *positions = cgltf_find_accessor(primitive, cgltf_attribute_type_position, 0);
    const cgltf_accessor *normals = cgltf_find_accessor(primitive, cgltf_attribute_type_normal, 0);
    const cgltf_accessor *texcoords = cgltf_find_accessor(primitive, cgltf_attribute_type_texcoord, 0);
    f32 position[3], normal[3], texcoord[3][2], low, high, shift;
    s32 first, i, axis;

    if (normals && (normals->type != cgltf_type_vec3))
        return "NORMAL (expected VEC3)";
    if (texcoords && (texcoords->type != cgltf_type_vec2))
        return "TEXCOORD_0 (expected VEC2)";
    for (first = 0; first < count; first += 3)
    {
        for (i = 0; i < 3; i++)
        {
            cgltf_uint index = first + i;
            Vtx *vertex = &vertices[first + i];

            /* cgltf_accessor_read_index also returns vertex zero on failure. */
            if (primitive->indices && !cgltf_accessor_read_uint(primitive->indices, first + i, &index, 1))
                return primitive->indices->is_sparse ? "indices" SPARSE_HINT : "indices";
            if (!cgltf_accessor_read_float(positions, index, position, 3))
                return positions->is_sparse ? "POSITION" SPARSE_HINT : "POSITION";
            normal[0] = normal[2] = 0.0f;
            normal[1] = 1.0f;
            texcoord[i][0] = texcoord[i][1] = 0.5f;
            if (normals && !cgltf_accessor_read_float(normals, index, normal, 3))
                return normals->is_sparse ? "NORMAL" SPARSE_HINT : "NORMAL";
            if (texcoords && !cgltf_accessor_read_float(texcoords, index, texcoord[i], 2))
                return texcoords->is_sparse ? "TEXCOORD_0" SPARSE_HINT : "TEXCOORD_0";
            for (axis = 0; axis < 3; axis++)
            {
                vertex->n.ob[axis] = (s16)lroundf(position[axis] * GLTF_UNITS_PER_METRE * scale);
                vertex->n.n[axis] = (s8)CLAMP(lroundf(normal[axis] * 127.0f), -127, 127);
                if (glows)
                    vertex->v.cn[axis] = 255;
            }
            vertex->n.flag = 0;
            vertex->n.a = 255;
        }
        for (axis = 0; axis < 2; axis++)
        {
            s32 side = axis ? texture->height : texture->width;

            low = MIN(MIN(texcoord[0][axis], texcoord[1][axis]), texcoord[2][axis]);
            high = MAX(MAX(texcoord[0][axis], texcoord[1][axis]), texcoord[2][axis]);
            /* A clamped side cannot repeat, so shift only a triangle that lies mostly outside. */
            if ((low < 0.0f) && (wrap_mask(side) == G_TX_NOMASK))
                low = MIN((low + high) / 2 + TEXCOORD_OVERHANG, 0.0f);
            shift = -floorf(low + TEXCOORD_SLACK);
            for (i = 0; i < 3; i++)
                vertices[first + i].n.tc[axis] =
                    (s16)CLAMP(lroundf((texcoord[i][axis] + shift) * side * TEXCOORD_PER_TEXEL),
                               -TEXCOORD_MAX, TEXCOORD_MAX);
        }
    }
    return NULL;
}

static Gfx *load_tile(Gfx *gfx, const Picture *texture, s32 tile)
{
    s32 masks = wrap_mask(texture->width), maskt = wrap_mask(texture->height);
    s32 stride = row_stride(texture->width);

    gDPLoadMultiTile(gfx++, texture->pixels, tile * 256, tile, G_IM_FMT_RGBA, G_IM_SIZ_32b, stride, texture->height,
                     0, 0, stride - 1, texture->height - 1, 0, (masks == G_TX_NOMASK) ? G_TX_CLAMP : G_TX_WRAP,
                     (maskt == G_TX_NOMASK) ? G_TX_CLAMP : G_TX_WRAP, masks, maskt, G_TX_NOLOD, G_TX_NOLOD);
    return gfx;
}

static bool build_mesh(Model *model, const char *folder, const cgltf_mesh *mesh, Mesh *compiled)
{
    s32 commands = 1;
    s32 total = 0;
    s32 first, i;
    Vtx *vertices;
    Gfx *gfx, *damaged;
    bool hasDamage = false;
    cgltf_size at;

    for (at = 0; at < mesh->primitives_count; at++)
    {
        s32 count = vertex_count(&mesh->primitives[at]);
        const cgltf_image *image = material_image(mesh->primitives[at].material);

        if (count && image)
        {
            if (!load_material_image(model, folder, image))
                return false;
            if (model->textures[cgltf_image_index(model->data, image)].damaged)
                hasDamage = true;
        }
        total += count;
        commands += LOAD_TILE_COMMANDS + (count / VERTEX_BATCH_MAX) + 1 + (count / 3 + 1) / 2 + 2;
        if (mesh->primitives[at].material && mesh->primitives[at].material->double_sided)
            commands += 2;
    }
    if (total == 0)
        return true;

    compiled->scale = mesh_vertex_scale(mesh);
    compiled->list = gfx = (Gfx *)malloc((commands * sizeof(Gfx)) + (total * sizeof(Vtx)));
    if (gfx == NULL)
        return false;
    vertices = (Vtx *)&gfx[commands];
    if (hasDamage)
        compiled->damaged = malloc(commands * sizeof(Gfx));
    damaged = compiled->damaged;
    for (at = 0; at < mesh->primitives_count; at++)
    {
        const cgltf_primitive *primitive = &mesh->primitives[at];
        const cgltf_image *image = material_image(primitive->material);
        ModelTexture *loaded = image ? &model->textures[cgltf_image_index(model->data, image)] : NULL;
        Gfx *start;
        Picture texture;
        const char *unreadable;
        bool glows = material_glows(primitive->material);
        bool doubleSided = primitive->material && primitive->material->double_sided;
        s32 count = vertex_count(primitive);

        if (count == 0)
            continue;
        if (loaded)
            texture = loaded->base;
        else
            solid_texture(model, primitive->material, &texture);

        unreadable = fill_vertices(primitive, &texture, compiled->scale, glows, vertices, count);
        if (unreadable)
        {
            fprintf(stderr, "%s: cannot read %s\n", folder, unreadable);
            return false;
        }
        if (loaded && (loaded->book.count > 1))
        {
            note_flipbook_load(&loaded->book, gfx);
            if (damaged)
                note_flipbook_load(&loaded->book, damaged);
        }
        gfx = load_tile(gfx, &texture, 0);
        if (damaged)
        {
            if (loaded && loaded->damaged)
            {
                /* Blood can use the exact eye colour. Keep the intact image as the glow mask. */
                damaged = load_tile(damaged, &texture, 1);
                gSPExtraGeometryMode(damaged++, 0, G_EYE_MASK_EXT);
                texture.pixels = loaded->damaged;
            }
            damaged = load_tile(damaged, &texture, 0);
        }
        start = gfx;
        if (glows)
            gSPClearGeometryMode(gfx++, G_LIGHTING);
        if (doubleSided)
            gSPExtraGeometryMode(gfx++, 0, G_DOUBLE_SIDED_EXT);
        for (first = 0; first < count; first += VERTEX_BATCH_MAX)
        {
            s32 batch = MIN(VERTEX_BATCH_MAX, count - first);
            Vtx *base = &vertices[first];
            s32 indices[VERTEX_BATCH_MAX], unique = 0;

            /* A single glTF index can have different UV shifts on neighbouring triangles. */
            for (i = 0; i < batch; i++)
            {
                s32 j;

                for (j = 0; j < unique; j++)
                    if (memcmp(&base[i], &base[j], sizeof(Vtx)) == 0)
                        break;
                if (j == unique)
                    base[unique++] = base[i];
                indices[i] = j;
            }
            gSPVertex(gfx++, base, unique, 0);
            for (i = 0; i + 5 < batch; i += 6)
                gSP2Triangles(gfx++, indices[i], indices[i + 1], indices[i + 2], 0,
                              indices[i + 3], indices[i + 4], indices[i + 5], 0);
            if (i < batch)
                gSP1Triangle(gfx++, indices[i], indices[i + 1], indices[i + 2], 0);
        }
        if (doubleSided)
            gSPExtraGeometryMode(gfx++, G_DOUBLE_SIDED_EXT, 0);
        if (glows)
            gSPSetGeometryMode(gfx++, G_LIGHTING);
        /* Both lists share the same geometry. */
        if (damaged)
        {
            memcpy(damaged, start, (gfx - start) * sizeof(Gfx));
            damaged += gfx - start;
            if (loaded && loaded->damaged)
                gSPExtraGeometryMode(damaged++, G_EYE_MASK_EXT, 0);
        }
        vertices += count;
    }
    gSPEndDisplayList(gfx++);
    if (damaged)
        gSPEndDisplayList(damaged);
    return true;
}

static void grow_bounds(Model *model, cgltf_size node)
{
    const cgltf_mesh *mesh = model->data->nodes[node].mesh;
    Matrix4f placed;
    f32 position[3], at[3];
    cgltf_size i, j;
    s32 axis;

    posed_world(model, node, -1, 0.0f);
    hand_space_matrix(model, model->worlds[node], placed);
    for (i = 0; i < mesh->primitives_count; i++)
    {
        const cgltf_accessor *positions = cgltf_find_accessor(&mesh->primitives[i], cgltf_attribute_type_position, 0);

        for (j = 0; (positions != NULL) && (j < positions->count); j++)
        {
            if (!cgltf_accessor_read_float(positions, j, position, 3))
                continue;
            grMtxXFMF(placed, position[0], position[1], position[2], &at[0], &at[1], &at[2]);
            for (axis = 0; axis < 3; axis++)
            {
                at[axis] *= GLTF_UNITS_PER_METRE;
                model->low[axis] = model->hasBounds ? MIN(model->low[axis], at[axis]) : at[axis];
                model->high[axis] = model->hasBounds ? MAX(model->high[axis], at[axis]) : at[axis];
            }
            model->hasBounds = true;
        }
    }
}

static void find_markers(Model *model)
{
    cgltf_size i;
    s32 marker;

    for (i = 0; i < model->data->nodes_count; i++)
    {
        const cgltf_node *node = &model->data->nodes[i];
        s32 found = -1;

        for (marker = 0; (node->mesh == NULL) && (marker < MARKER_COUNT); marker++)
            if (has_suffix(node->name, sMarkers[marker]) &&
                ((found < 0) || (strlen(sMarkers[marker]) > strlen(sMarkers[found]))))
                found = marker;
        if ((found >= 0) && (model->markers[found] == NULL))
            model->markers[found] = node;
    }
    if (model->markers[MARKER_ARMS] != NULL)
    {
        i = cgltf_node_index(model->data, model->markers[MARKER_ARMS]);
        posed_world(model, i, -1, 0.0f);
        memcpy(model->armsRest, model->worlds[i], sizeof(Matrix4f));
    }
    memcpy(model->handInverse, sIdentity, sizeof(Matrix4f));
    if (model->markers[MARKER_HAND] != NULL)
    {
        i = cgltf_node_index(model->data, model->markers[MARKER_HAND]);
        posed_world(model, i, -1, 0.0f);
        invert_affine(model->worlds[i], model->handInverse);
    }
    for (marker = 0; marker < MARKER_COUNT; marker++)
    {
        if (model->markers[marker] == NULL)
            continue;
        i = cgltf_node_index(model->data, model->markers[marker]);
        posed_world(model, i, -1, 0.0f);
        hand_space_matrix(model, model->worlds[i], model->markerRest[marker]);
    }
}

static const char *load_track(const cgltf_animation_sampler *sampler, s32 components, f32 start, Track *track)
{
    bool cubic = (sampler->interpolation == cgltf_interpolation_type_cubic_spline);
    s32 count = (s32)sampler->input->count;
    s32 i;

    if (sampler->output->count < (cgltf_size)count * (cubic ? 3 : 1))
        return "too few output values";
    if (cgltf_num_components(sampler->output->type) != (cgltf_size)components)
        return components == 4 ? "rotation needs four components" : "translation and scale need three components";
    free(track->times);
    track->times = (f32 *)malloc((size_t)count * (1 + components) * sizeof(f32));
    if (track->times == NULL)
        return "out of memory";
    track->values = &track->times[count];
    for (i = 0; i < count; i++)
    {
        s32 key = cubic ? (i * 3) + 1 : i;

        if (!cgltf_accessor_read_float(sampler->input, i, &track->times[i], 1))
            return sampler->input->is_sparse ? "sparse time accessors are unsupported" : "unreadable key times";
        if (!cgltf_accessor_read_float(sampler->output, key, &track->values[i * components], components))
            return sampler->output->is_sparse ? "sparse output accessors are unsupported" : "unreadable key values";
        track->times[i] = (track->times[i] - start) * TICKS_PER_SECOND;
    }
    track->count = count;
    track->components = components;
    track->stepped = (sampler->interpolation == cgltf_interpolation_type_step);
    return NULL;
}

static f32 size_at(const Track *track, s32 key)
{
    const f32 *size = &track->values[key * track->components];

    return MAX(MAX(fabsf(size[0]), fabsf(size[1])), fabsf(size[2]));
}

/* A cue fires on the first scale key at or above the threshold after a key below it. */
static bool load_cues(const Model *model, Clip *clip)
{
    cgltf_size node;
    s32 key, pass;

    for (pass = 0; pass < 2; pass++)
    {
        s32 count = 0;

        for (node = 0; node < model->data->nodes_count; node++)
        {
            const Track *sizes = &clip->tracks[(node * PATH_KIND_COUNT) + PATH_SCALE];

            if ((model->data->nodes[node].mesh != NULL) || (model->data->nodes[node].name == NULL))
                continue;
            for (key = 1; key < sizes->count; key++)
            {
                ModelCue *cue;

                if ((size_at(sizes, key - 1) >= CUE_SCALE_MIN) || (size_at(sizes, key) < CUE_SCALE_MIN))
                    continue;
                if (pass == 0)
                {
                    count++;
                    continue;
                }
                cue = &clip->cues[clip->cueCount++];
                cue->name = model->data->nodes[node].name;
                cue->node = (s32)node;
                cue->ticks = sizes->times[key];
                for (; (key < sizes->count) && (size_at(sizes, key) >= CUE_SCALE_MIN); key++)
                    if (size_at(sizes, key) > cue->strength)
                    {
                        cue->strength = size_at(sizes, key);
                        cue->spread = fabsf(sizes->values[key * sizes->components]) / cue->strength;
                        cue->spin = fabsf(sizes->values[(key * sizes->components) + 2]) / cue->strength;
                    }
            }
        }
        if ((pass == 0) && (count > 0))
        {
            clip->cues = (ModelCue *)calloc(count, sizeof(ModelCue));
            if (clip->cues == NULL)
                return false;
        }
    }
    return true;
}

static const char *load_clip(const Model *model, const cgltf_animation *animation, Clip *clip)
{
    f32 start = 0.0f;
    f32 end = 0.0f;
    f32 first, last;
    bool timed = false;
    cgltf_size i;

    for (i = 0; i < animation->samplers_count; i++)
    {
        const cgltf_accessor *times = animation->samplers[i].input;

        if ((times->count == 0) || !cgltf_accessor_read_float(times, 0, &first, 1) ||
            !cgltf_accessor_read_float(times, times->count - 1, &last, 1))
            continue;
        start = timed ? MIN(start, first) : first;
        end = timed ? MAX(end, last) : last;
        timed = true;
    }

    clip->name = animation->name;
    clip->ticks = (end - start) * TICKS_PER_SECOND;
    clip->tracks = (Track *)calloc(model->data->nodes_count * PATH_KIND_COUNT, sizeof(Track));
    if (clip->tracks == NULL)
        return "out of memory";
    for (i = 0; i < animation->channels_count; i++)
    {
        const cgltf_animation_channel *channel = &animation->channels[i];
        const char *error;
        cgltf_size node;
        s32 path = (channel->target_path == cgltf_animation_path_type_translation) ? PATH_TRANSLATION
                   : (channel->target_path == cgltf_animation_path_type_rotation)  ? PATH_ROTATION
                   : (channel->target_path == cgltf_animation_path_type_scale)     ? PATH_SCALE
                                                                                   : PATH_KIND_COUNT;

        if ((channel->target_node == NULL) || (path == PATH_KIND_COUNT) || (channel->sampler->input->count == 0))
            continue;
        node = cgltf_node_index(model->data, channel->target_node);
        error = load_track(channel->sampler, sComponents[path], start, &clip->tracks[(node * PATH_KIND_COUNT) + path]);
        if (error)
            return error;
    }
    return load_cues(model, clip) ? NULL : "out of memory loading cues";
}

static bool load_clips(Model *model, const char *folder)
{
    cgltf_size i;

    model->clips = (Clip *)calloc(model->data->animations_count + 1, sizeof(Clip));
    if (model->clips == NULL)
        return false;
    for (i = 0; i < model->data->animations_count; i++)
    {
        const cgltf_animation *animation = &model->data->animations[i];
        const char *error;

        if (animation->name == NULL)
            continue;
        error = load_clip(model, animation, &model->clips[model->clipCount++]);
        if (error)
        {
            fprintf(stderr, "%s: cannot read the animation %s (%s)\n", folder, animation->name, error);
            return false;
        }
    }
    return true;
}

static bool build_model(Model *model, const char *folder)
{
    cgltf_data *data = model->data;
    Gfx *gfx;
    cgltf_size i;
    bool hasDamage = false;

    model->meshes = (Mesh *)calloc(data->meshes_count, sizeof(Mesh));
    model->textures = calloc(data->images_count + 1, sizeof(ModelTexture));
    model->solidTextures = calloc(data->materials_count + 1, SOLID_SIZE);
    model->worlds = (Matrix4f *)calloc(data->nodes_count, sizeof(Matrix4f));
    model->posed = (bool *)calloc(data->nodes_count, sizeof(bool));
    if ((model->meshes == NULL) || (model->textures == NULL) || (model->solidTextures == NULL) ||
        (model->worlds == NULL) || (model->posed == NULL) || !load_clips(model, folder))
        return false;

    model->allEmbedded = model->limb;
    for (i = 0; model->allEmbedded && (i < data->images_count); i++)
        if (data->images[i].uri)
            model->allEmbedded = false;
    find_markers(model);
    for (i = 0; i < data->nodes_count; i++)
    {
        Mesh *mesh = node_mesh(model, i);

        if (mesh == NULL)
            continue;
        if ((mesh->list == NULL) && !build_mesh(model, folder, data->nodes[i].mesh, mesh))
            return false;
        if (mesh->list == NULL)
            continue;
        if (mesh->damaged)
            hasDamage = true;
        grow_bounds(model, i);
        model->partCount++;
    }
    if (model->partCount == 0)
    {
        fprintf(stderr, "%s: the model has no triangles\n", folder);
        return false;
    }

    model->restMatrices = (Mtx *)malloc(model->partCount * sizeof(Mtx));
    model->restList = gfx = (Gfx *)malloc(((model->partCount * COMMANDS_PER_PART) + 1) * sizeof(Gfx));
    if ((model->restMatrices == NULL) || (model->restList == NULL))
        return false;
    emit_parts(model, -1, 0.0f, &gfx, model->restMatrices, false);
    gSPEndDisplayList(gfx++);
    if (hasDamage)
    {
        model->damagedList = gfx = malloc(((model->partCount * COMMANDS_PER_PART) + 1) * sizeof(Gfx));
        if (gfx)
        {
            emit_parts(model, -1, 0.0f, &gfx, model->restMatrices, true);
            gSPEndDisplayList(gfx++);
        }
    }
    return true;
}

static void free_model(Model *model)
{
    cgltf_size i, track, frame;

    for (i = 0; (model->meshes != NULL) && (i < model->data->meshes_count); i++)
    {
        free(model->meshes[i].list);
        free(model->meshes[i].damaged);
    }
    for (i = 0; (model->textures != NULL) && (i < model->data->images_count); i++)
    {
        ModelTexture *texture = &model->textures[i];

        release_image(texture->base.pixels, texture->base.width, texture->base.height);
        release_image(texture->damaged, texture->base.width, texture->base.height);
        for (frame = 1; frame < (cgltf_size)texture->book.count; frame++)
            free(texture->book.frames[frame]);
        free(texture->book.frames);
        free(texture->book.loads);
    }
    for (i = 0; i < (cgltf_size)model->clipCount; i++)
    {
        for (track = 0; (model->clips[i].tracks != NULL) && (track < model->data->nodes_count * PATH_KIND_COUNT);
             track++)
            free(model->clips[i].tracks[track].times);
        free(model->clips[i].tracks);
        free(model->clips[i].cues);
    }
    free(model->meshes);
    if (model->prop != NULL)
        for (i = 0; i < PROP_EVENT_COUNT; i++)
            free(model->prop->sounds[i].items);
    free(model->prop);
    free(model->textures);
    free(model->solidTextures);
    free(model->clips);
    free(model->restMatrices);
    free(model->restList);
    free(model->damagedList);
    free(model->worlds);
    free(model->posed);
    cgltf_free(model->data);
    free(model);
}

/* Blender may name a duplicate action "fire.001". An exact lookup for "fire" will miss it. */
static bool has_numeric_suffix(const char *name)
{
    const char *dot = (name != NULL) ? strrchr(name, '.') : NULL;

    return (dot != NULL) && (dot[1] != '\0') && (strspn(dot + 1, "0123456789") == strlen(dot + 1));
}

static bool is_cued(const Model *model, s32 node)
{
    s32 clip, cue;

    for (clip = 0; clip < model->clipCount; clip++)
        for (cue = 0; cue < model->clips[clip].cueCount; cue++)
            if (model->clips[clip].cues[cue].node == node)
                return true;
    return false;
}

static void check_names(const Model *model, const char *path)
{
    cgltf_size i;

    for (i = 0; i < model->data->animations_count; i++)
    {
        const char *name = model->data->animations[i].name;

        if (name == NULL)
            fprintf(stderr, "%s: skipped an unnamed animation\n", path);
        else if (has_numeric_suffix(name))
            fprintf(stderr, "%s: Check animation name \"%s\" for an unintended suffix.\n", path, name);
    }
    for (i = 0; i < model->data->nodes_count; i++)
        if ((model->data->nodes[i].mesh == NULL) && has_numeric_suffix(model->data->nodes[i].name) &&
            !is_cued(model, (s32)i))
            fprintf(stderr, "%s: Check Empty name \"%s\" for an unintended suffix.\n", path,
                    model->data->nodes[i].name);
}

static bool part_life(const Clip *clip, cgltf_size node, f32 ticks, f32 *life)
{
    const Track *sizes = &clip->tracks[(node * PATH_KIND_COUNT) + PATH_SCALE];
    s32 first = -1;
    s32 last = -1;
    s32 key;

    for (key = 0; key < sizes->count; key++)
        if (size_at(sizes, key) >= CUE_SCALE_MIN)
        {
            first = (first < 0) ? key : first;
            last = key;
        }
    if ((first < 0) || (ticks < sizes->times[first]) || (ticks > sizes->times[last]))
        return false;
    *life = (last > first) ? ((ticks - sizes->times[first]) / (sizes->times[last] - sizes->times[first])) : 0.0f;
    return true;
}

/* Replacement textures use full scale and no palette. Restore the game's half scale,
   but leave palette lookup off until tint mode ends. */
static void restore_game_textures(void)
{
    gDPSetTextureLUT(gpDisplayList++, (gModelTintMode != 0) ? G_TT_NONE : G_TT_RGBA16);
    gSPTexture(gpDisplayList++, TEXTURE_SCALE_GAME, TEXTURE_SCALE_GAME, 0, G_TX_RENDERTILE, G_ON);
}

/* cgltf's default release callback frees the data. A buffer may have padding after its declared length. */
static cgltf_result read_model_file(const cgltf_memory_options *memory, const cgltf_file_options *options,
                                    const char *path, cgltf_size *size, void **data)
{
    cgltf_size declared = *size;
    bool missing;

    if (!file_is_asset(path))
    {
        if (declared != 0)
            fprintf(stderr, "%s: missing model buffer. Check the filename and capitalization.\n", path);
        return cgltf_result_file_not_found;
    }
    *data = file_read_limited(path, size, &missing, MODEL_BYTES_MAX);
    if (missing)
        return cgltf_result_file_not_found;
    if ((*data == NULL) || (*size < declared))
    {
        free(*data);
        *data = NULL;
        return cgltf_result_io_error;
    }
    return cgltf_result_success;
}

static bool check_model(const cgltf_data *data)
{
    char name[PATH_LENGTH];
    cgltf_size i, remaining = MODEL_BYTES_MAX;

    if ((data->nodes_count > 4096) || (data->animations_count > 512) ||
        (data->nodes_count * data->animations_count > 262144))
        return false;
    for (i = 0; i < data->buffers_count; i++)
    {
        const cgltf_buffer *buffer = &data->buffers[i];

        if ((buffer->size == 0) || (buffer->size > remaining))
            return false;
        remaining -= buffer->size;
        if (buffer->uri == NULL)
        {
            if ((i != 0) || (data->bin == NULL))
                return false;
        }
        else if ((strncmp(buffer->uri, "data:", 5) != 0) && !local_uri(buffer->uri, name, sizeof(name)))
            return false;
    }
    return true;
}

/* Meshes, pixels and tracks are compiled. Keep the node tree, names and
   extras (cgltf owns separate copies), but drop the source files. Embedded
   GLB buffers borrow file_data. External and base64 buffers own their bytes. */
static void release_model_sources(cgltf_data *data)
{
    for (cgltf_size i = 0; i < data->buffers_count; i++)
    {
        cgltf_buffer *buffer = &data->buffers[i];

        if (buffer->data_free_method != cgltf_data_free_method_none)
            data->memory.free_func(data->memory.user_data, buffer->data);
        buffer->data = NULL;
        buffer->data_free_method = cgltf_data_free_method_none;
    }
    data->memory.free_func(data->memory.user_data, data->file_data);
    data->file_data = NULL;
    data->json = NULL;
    data->bin = NULL;
    data->json_size = data->bin_size = 0;
}

static Model *load_model(const char *folder, bool limb)
{
    cgltf_options options;
    char path[PATH_LENGTH];
    Model *model = (Model *)calloc(1, sizeof(Model));
    cgltf_result result = cgltf_result_file_not_found;
    s32 i;

    if (model == NULL)
        return NULL;
    model->limb = limb;

    memset(&options, 0, sizeof(options));
    options.file.read = read_model_file;
    for (i = 0; (result == cgltf_result_file_not_found) && (i < ARRAY_COUNT(sFiles)); i++)
    {
        if (snprintf(path, sizeof(path), "%s/%s", folder, sFiles[i]) >= PATH_LENGTH)
            break;
        result = cgltf_parse_file(&options, path, &model->data);
    }
    if ((result == cgltf_result_success) && !check_model(model->data))
    {
        fprintf(stderr, "%s: missing or nonlocal buffer, or model too large\n", path);
        free_model(model);
        return NULL;
    }
    if (result == cgltf_result_success)
    {
        result = cgltf_load_buffers(&options, model->data, path);
        if (result != cgltf_result_success)
        {
            fprintf(stderr, "%s: cannot load model buffers\n", path);
            free_model(model);
            return NULL;
        }
    }
    if (result == cgltf_result_success)
        result = cgltf_validate(model->data);
    if ((result == cgltf_result_success) && build_model(model, folder))
    {
        check_names(model, path);
        release_model_sources(model->data);
        return model;
    }
    if ((result != cgltf_result_success) && (result != cgltf_result_file_not_found))
        fprintf(stderr, "%s: cannot be read as glTF\n", path);

    free_model(model);
    return NULL;
}

Model *model_load(const char *folder)
{
    return load_model(folder, false);
}

Model *model_load_limb(const char *folder)
{
    return load_model(folder, true);
}

bool model_present(const char *folder)
{
    char path[PATH_LENGTH];
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sFiles); i++)
        if ((snprintf(path, sizeof(path), "%s/%s", folder, sFiles[i]) < PATH_LENGTH) && file_is_asset(path))
            return true;
    return false;
}

/* A subtitle can precede its recording. */
static PropSound *prop_slot(PropChoices *choices, u32 number)
{
    s32 i = 0;
    PropSound *items;

    while ((i < choices->count) && (choices->items[i].number < number))
        i++;
    if ((i < choices->count) && (choices->items[i].number == number))
        return &choices->items[i];
    items = realloc(choices->items, (choices->count + 1) * sizeof(*items));
    if (items == NULL)
        return NULL;
    choices->items = items;
    memmove(items + i + 1, items + i, (choices->count - i) * sizeof(*items));
    choices->count++;
    items[i] = (PropSound){ .number = number };
    return &items[i];
}

static bool prop_quantity(s16 *field, const char *value, s32 minimum)
{
    s32 amount;

    if (!*value || (strlen(value) > 5) || (strspn(value, "0123456789") != strlen(value)))
        return false;
    amount = atoi(value);
    if ((amount < minimum) || (amount > INT16_MAX))
        return false;
    *field = (s16)amount;
    return true;
}

static bool prop_field(PropProperties *prop, const char *folder, char *key, char *value, bool string, bool tile)
{
    static const char *const names[PROP_EVENT_COUNT] = {
        "dnzh_sound_on",
        "dnzh_sound_off",
        "dnzh_sound_use",
        "dnzh_duketalk",
        "dnzh_sound_running",
        "dnzh_sound_heal",
        "dnzh_sound_empty",
        "dnzh_duketalk_empty",
    };
    static const char *const types[] = {
        NULL, "use", "switch", "container", "heal", "toilet",
    };
    char path[PATH_LENGTH];
    size_t length;
    PropSound *sound;
    char *suffix = strrchr(key, '_');
    u32 slot = 1;
    s32 event;
    bool subtitle;

    if (string)
    {
        size_t decoded = cgltf_decode_string(value);

        if (decoded != strlen(value))
            return false;
    }
    if (!tile)
    {
        if ((strcmp(key, "dnzh_type") == 0) && string && !prop->type)
        {
            for (s32 i = 1; i < ARRAY_COUNT(types); i++)
                if (strcmp(value, types[i]) == 0)
                {
                    prop->type = (PropType)i;
                    return true;
                }
            return false;
        }
        if (string && (strcmp(key, "dnzh_loot") == 0) && (prop->loot == LOOT_DEFAULT))
        {
            if (strcmp(value, "random") == 0)
                prop->loot = LOOT_RANDOM;
            else if (strcmp(value, "health") == 0)
                prop->loot = LOOT_HEALTH;
            else if (strcmp(value, "ammo") == 0)
                prop->loot = LOOT_AMMO;
            else
                return false;
            return true;
        }
        if (!string && (strcmp(key, "dnzh_health") == 0))
            return prop_quantity(&prop->health, value, 1);
        if (!string && (strcmp(key, "dnzh_charges") == 0))
            return prop_quantity(&prop->charges, value, 0);
        if (!string && (strcmp(key, "dnzh_delay") == 0))
            return prop_quantity(&prop->delay, value, 0);
    }
    if ((suffix != NULL) && (suffix[1] >= '1') && (suffix[1] <= '9'))
    {
        char *end;
        unsigned long long number = strtoull(suffix + 1, &end, 10);

        if (*end || (number > UINT32_MAX))
            return false;
        slot = (u32)number;
        *suffix = 0;
    }
    subtitle = (strcmp(key, "dnzh_subtitle") == 0) || (strcmp(key, "dnzh_subtitle_empty") == 0);
    if (subtitle)
        event = strcmp(key, "dnzh_subtitle") == 0 ? PROP_DUKETALK : PROP_DUKETALK_EMPTY;
    else
        for (event = 0; event < PROP_EVENT_COUNT; event++)
            if (strcmp(key, names[event]) == 0)
                break;
    if ((event == PROP_EVENT_COUNT) || (tile && (event != PROP_DUKETALK)))
        return false;
    sound = prop_slot(&prop->sounds[event], slot);
    if (sound == NULL)
        return false;
    if (subtitle)
    {
        if (!string || sound->subtitle[0] || !*value || (strlen(value) >= sizeof(sound->subtitle)))
            return false;
        for (const char *p = value; *p; p++)
            if ((*p < ' ') || (*p > '~'))
                return false;
        strcpy(sound->subtitle, value);
        return true;
    }
    if (sound->id != 0)
        return false;
    if (string)
    {
        length = strlen(value);
        if ((length <= 4) || (SDL_strcasecmp(value + length - 4, ".wav") != 0) || !file_is_local_path(value) ||
            (strchr(value, '/') != NULL) || (snprintf(path, sizeof(path), "%s/%s", folder, value) >= PATH_LENGTH))
            return false;
        sound->wave = samples_load(path);
        if (sound->wave == NULL)
            return false;
        sound->id = samples_id(sound->wave);
    }
    else
    {
        s32 number;

        if ((strlen(value) > 5) || (strspn(value, "0123456789") != strlen(value)))
            return false;
        number = atoi(value);
        if (!banks_has_effect(number))
            return false;
        sound->id = number;
    }
    return true;
}

/* Blender node extras and texture companions both use a flat JSON object. */
static void read_properties(PropProperties *prop, const char *folder, const char *json, size_t bytes,
                            const char *companion)
{
    const char *source = companion ? companion : folder;
    jsmn_parser parser;
    jsmntok_t *tokens;
    s32 i, count;

    jsmn_init(&parser);
    count = jsmn_parse(&parser, json, bytes, NULL, 0);
    if (count < 1)
    {
        fprintf(stderr, "%s: ignored invalid properties\n", source);
        return;
    }
    tokens = calloc(count, sizeof(*tokens));
    if (tokens == NULL)
        return;
    jsmn_init(&parser);
    count = jsmn_parse(&parser, json, bytes, tokens, count);
    if ((count < 1) || (tokens[0].type != JSMN_OBJECT) || (tokens[count - 1].end > tokens[0].end))
    {
        free(tokens);
        fprintf(stderr, "%s: ignored invalid properties\n", source);
        return;
    }
    for (i = 1; i + 1 < count;)
    {
        const jsmntok_t *name = &tokens[i++], *field = &tokens[i++];
        s32 length = name->end - name->start, size = field->end - field->start;
        char key[64], value[512];

        while ((i < count) && (tokens[i].start < field->end))
            i++;
        if ((name->type != JSMN_STRING) || (length < 5) || (memcmp(json + name->start, "dnzh_", 5) != 0))
            continue;
        if (((field->type == JSMN_STRING) || (field->type == JSMN_PRIMITIVE)) && (length < sizeof(key)) &&
            (size < sizeof(value)))
        {
            memcpy(key, json + name->start, length);
            key[length] = 0;
            memcpy(value, json + field->start, size);
            value[size] = 0;
            if (prop_field(prop, folder, key, value, field->type == JSMN_STRING, companion != NULL))
                continue;
        }
        fprintf(stderr, "%s: ignored unsupported, duplicate or invalid %.*s = %.*s\n", source, MIN(length, 64),
                json + name->start, MIN(size, 96), json + field->start);
    }
    free(tokens);
}

static void finish_choices(PropChoices *choices, const char *folder)
{
    s32 valid = 0;

    for (s32 i = 0; i < choices->count; i++)
    {
        PropSound *sound = &choices->items[i];

        if (*sound->subtitle && !sound->wave)
            fprintf(stderr, "%s: subtitle %u needs a Duke Talk WAV\n", folder, sound->number);
        if (sound->id)
            choices->items[valid++] = *sound;
    }
    choices->count = valid;
}

PropChoices model_tile_duketalk(const char *folder, const char *path)
{
    PropProperties prop = { 0 };
    size_t size;
    bool missing;
    char *json = file_read_limited(path, &size, &missing, 64 * 1024);

    if (json)
    {
        read_properties(&prop, folder, json, size, path);
        free(json);
        finish_choices(&prop.sounds[PROP_DUKETALK], path);
    }
    else if (!missing)
        fprintf(stderr, "%s: cannot read texture properties (maximum 64 KiB)\n", path);
    return prop.sounds[PROP_DUKETALK];
}

void model_load_prop_properties(Model *model, const char *folder)
{
    cgltf_size node;
    PropProperties *prop;

    for (node = 0; node < model->data->nodes_count; node++)
    {
        const cgltf_node *root = &model->data->nodes[node];
        const char *json = root->extras.data;

        if ((root->parent != NULL) || (json == NULL) || (strstr(json, "dnzh_") == NULL))
            continue;
        if (!model->prop)
        {
            model->prop = calloc(1, sizeof(*model->prop));
            if (!model->prop)
                return;
            model->prop->health = 1;
        }
        read_properties(model->prop, folder, json, strlen(json), NULL);
    }
    prop = model->prop;
    if (!prop)
        return;
    if ((prop->type == PROP_TOILET) && !model_has_marker(model, MARKER_BOWL))
    {
        fprintf(stderr, "%s: toilet requires a bowl marker\n", folder);
        prop->type = PROP_UNTYPED;
    }
    for (s32 event = 0; event < PROP_EVENT_COUNT; event++)
        finish_choices(&prop->sounds[event], folder);
}

const PropProperties *model_prop_properties(const Model *model)
{
    return model != NULL ? model->prop : NULL;
}

void model_get_bounds(const Model *model, f32 low[3], f32 high[3])
{
    memcpy(low, model->low, sizeof(model->low));
    memcpy(high, model->high, sizeof(model->high));
}

Gfx *model_get_rest_list(const Model *model)
{
    return model->restList;
}

bool model_can_draw(s32 matrices)
{
    return (gEnvMapOn == 0) && (gModelMatrixCount + matrices <= ARRAY_COUNT(gpDynamic->mtx3));
}

Mtx *model_next_matrix(void)
{
    if (gModelMatrixCount >= ARRAY_COUNT(gpDynamic->mtx3))
        return NULL;
    return &gpDynamic->mtx3[gModelMatrixCount++];
}

s32 model_get_parent(const Model *model, s32 node)
{
    const cgltf_node *parent = (node >= 0) ? model->data->nodes[node].parent : NULL;

    return (parent != NULL) ? (s32)cgltf_node_index(model->data, parent) : -1;
}

bool model_place_node(Model *model, s32 node, s32 clip, f32 ticks, Matrix4f placed)
{
    Matrix4f world;
    f32 length;
    s32 row, axis;

    memcpy(world, sIdentity, sizeof(Matrix4f));
    if (node >= 0)
    {
        memset(model->posed, 0, model->data->nodes_count * sizeof(bool));
        posed_world(model, (cgltf_size)node, clip, (clip >= 0) ? MIN(ticks, model->clips[clip].ticks) : 0.0f);
        memcpy(world, model->worlds[node], sizeof(Matrix4f));
    }
    hand_space_matrix(model, world, placed);
    for (row = 0; row < 3; row++)
    {
        length = sqrtf((placed[row][0] * placed[row][0]) + (placed[row][1] * placed[row][1]) +
                       (placed[row][2] * placed[row][2]));
        if (length <= 0.0f)
            return false;
        for (axis = 0; axis < 3; axis++)
            placed[row][axis] *= GLTF_AXIS_SIGN(row) / length;
    }
    for (axis = 0; axis < 3; axis++)
        placed[3][axis] *= GLTF_UNITS_PER_METRE;
    return true;
}

static bool draw_model(Model *model, s32 clip, f32 ticks, bool damaged)
{
    bool tinted = (gModelTintMode != 0);

    if ((model == NULL) || !model_can_draw(0))
        return false;

    if (model->hasFlipbooks)
        turn_flipbooks(model);
    gSPTexture(gpDisplayList++, TEXTURE_SCALE_FULL, TEXTURE_SCALE_FULL, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    if (tinted)
    {
        gDPSetPrimColor(gpDisplayList++, 0, 0, 255, 255, 255, gModelTintAlpha);
        gDPSetCombineMode(gpDisplayList++, G_CC_LIT_TEXEL_PRIM_FADE, G_CC_PASS2);
    }
    else if (gModelTranslucentMode)
    {
        /* The third-person camera fades the player with environment alpha. */
        gDPSetCombineMode(gpDisplayList++, G_CC_LIT_TEXEL_ENV_FADE, G_CC_PASS2);
    }
    else
    {
        gDPSetCombineMode(gpDisplayList++, G_CC_MODULATEIDECALA, G_CC_PASS2);
    }
    if ((clip >= 0) && model_can_draw(model->partCount))
    {
        emit_parts(model, clip, MIN(ticks, model->clips[clip].ticks), &gpDisplayList,
                   &gpDynamic->mtx3[gModelMatrixCount], false);
        gModelMatrixCount += model->partCount;
    }
    else
        gSPDisplayList(gpDisplayList++, (damaged && model->damagedList) ? model->damagedList : model->restList);
    if (tinted)
    {
        gDPSetCombineMode(gpDisplayList++, G_CC_GAME_TWO_COLOUR, G_CC_PASS2);
    }
    restore_game_textures();
    return true;
}

bool model_draw(Model *model, s32 clip, f32 ticks)
{
    return draw_model(model, clip, ticks, false);
}

bool model_draw_limb(Model *model, bool damaged)
{
    return draw_model(model, -1, 0.0f, damaged);
}

bool model_draw_parts(Model *model, s32 clip, f32 ticks, ModelPartSetup setup)
{
    cgltf_size i;
    f32 life;

    if ((model == NULL) || (clip < 0) || !model_can_draw(model->partCount))
        return false;

    gSPTexture(gpDisplayList++, TEXTURE_SCALE_FULL, TEXTURE_SCALE_FULL, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureLUT(gpDisplayList++, G_TT_NONE);
    memset(model->posed, 0, model->data->nodes_count * sizeof(bool));
    for (i = 0; i < model->data->nodes_count; i++)
    {
        const Mesh *mesh = node_mesh(model, i);
        Mtx *matrix;

        if ((mesh == NULL) || (mesh->list == NULL) || !part_life(&model->clips[clip], i, ticks, &life))
            continue;
        posed_world(model, i, clip, ticks);
        matrix = model_next_matrix();
        draw_matrix(model, mesh, model->worlds[i], matrix);
        setup(model->data->nodes[i].name, life);
        gSPMatrix(gpDisplayList++, matrix, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
        gSPDisplayList(gpDisplayList++, mesh->list);
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    }
    restore_game_textures();
    return true;
}

s32 model_find_clip(const Model *model, const char *name)
{
    s32 i;

    for (i = 0; (model != NULL) && (i < model->clipCount); i++)
        if (strcmp(model->clips[i].name, name) == 0)
            return i;
    return -1;
}

s32 model_find_clip_variant(const Model *model, const char *name, u32 pick)
{
    size_t length = strlen(name);
    s32 found[CLIP_VARIANTS_MAX];
    s32 count = 0;
    s32 i;

    for (i = 0; (model != NULL) && (i < model->clipCount) && (count < ARRAY_COUNT(found)); i++)
    {
        const char *clip = model->clips[i].name;

        if ((strncmp(clip, name, length) == 0) && ((clip[length] == 0) || (clip[length] == '_')))
            found[count++] = i;
    }
    return (count > 0) ? found[pick % count] : -1;
}

const char *model_get_clip_name(const Model *model, s32 clip)
{
    return ((model != NULL) && (clip >= 0)) ? model->clips[clip].name : "";
}

f32 model_get_clip_ticks(const Model *model, s32 clip)
{
    return ((model != NULL) && (clip >= 0)) ? model->clips[clip].ticks : 0.0f;
}

s32 model_count_cues(const Model *model, s32 clip)
{
    return ((model != NULL) && (clip >= 0)) ? model->clips[clip].cueCount : 0;
}

const ModelCue *model_get_cue(const Model *model, s32 clip, s32 index)
{
    return ((model != NULL) && (clip >= 0)) ? &model->clips[clip].cues[index] : NULL;
}

bool model_has_marker(const Model *model, Marker marker)
{
    return (model != NULL) && (model->markers[marker] != NULL);
}

bool model_find_marker(const Model *model, Marker marker, f32 at[3])
{
    s32 axis;

    if (!model_has_marker(model, marker))
        return false;
    for (axis = 0; axis < 3; axis++)
        at[axis] = model->markerRest[marker][3][axis] * GLTF_UNITS_PER_METRE;
    return true;
}

bool model_get_marker_motion(Model *model, Marker marker, s32 clip, f32 ticks, f32 moved[3], f32 *pitched)
{
    const f32(*rest)[4];
    Matrix4f now;
    cgltf_size node;
    s32 axis;

    if (!model_has_marker(model, marker) || (clip < 0))
        return false;
    rest = model->markerRest[marker];
    node = cgltf_node_index(model->data, model->markers[marker]);
    memset(model->posed, 0, model->data->nodes_count * sizeof(bool));
    posed_world(model, node, clip, MIN(ticks, model->clips[clip].ticks));
    hand_space_matrix(model, model->worlds[node], now);
    for (axis = 0; axis < 3; axis++)
        moved[axis] = (now[3][axis] - rest[3][axis]) * GLTF_UNITS_PER_METRE;
    *pitched = (atan2f(now[1][2], now[1][1]) - atan2f(rest[1][2], rest[1][1])) * DEGREES_PER_RADIAN;
    return true;
}

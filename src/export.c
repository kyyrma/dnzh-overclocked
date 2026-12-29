#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "names.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/37090.h"
#include "code0/data/modelinfo.h"
#include "code0/edl.h"
#include "code0/data/E0640.h"
#include "code1/code1.h"
#include "code1/EB300.h"
#include "static/11B300.h"
#include "static/mapinfo.h"
#include "static/tileinfo.h"

#include "anim.h"
#include "assets.h"
#include "audio/playback.h"
#include "audio/render.h"
#include "file.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "image.h"
#include "model.h"
#include "model_cmd.h"
#include "placed.h"
#include "png.h"
#include "pose.h"
#include "replacements.h"
#include "rom.h"
#include "screens.h"
#include "soundplayer.h"
#include "textures.h"
#include "weapon.h"
#include "weapon_select.h"
#include "export.h"

#define OUTPUT_FOLDER             "exported"
/* loadModelTexturePalette swaps this magenta for transparent grey */
#define HIDDEN_COLOUR             0xF83F
#define HIDDEN_SHOWN_AS           0x8420
/* a model's data size is 16 bits and a triangle command takes 4 bytes */
#define TRIANGLES_MAX             (0x10000 / 4)
/* a vertex command loads up to 255 points from a first slot up to 255 */
#define SLOT_COUNT                (256 + 255)
#define NAME_LENGTH               32
#define FOLDER_LENGTH             128
#define PATH_LENGTH               (FOLDER_LENGTH + NAME_LENGTH + sizeof(".png"))
#define SOUND_FADE_SECONDS        1.0f
#define SOUND_SECONDS_MAX         15.0f
#define SONG_FADE_SECONDS         8.0f
#define SONG_SECONDS_MAX          900.0f
#define VOLUME_FULL               100
#define CHAPTERS                  5
#define GLTF_FLOAT                5126
#define GLTF_UNSIGNED_INT         5125
#define GLTF_ARRAY_BUFFER         34962
#define GLTF_ELEMENT_ARRAY_BUFFER 34963
#define GLTF_NEAREST              9728
#define GLTF_REPEAT               10497

/* a surface is a 15 bit colour, or a texture and its palette under the textured flag */
#define SURFACE_TEXTURED             0x10000
#define SURFACE_OF(texture, palette) (SURFACE_TEXTURED | ((texture) << 8) | (palette))
#define SURFACE_TEXTURE(surface)     (((surface) >> 8) & 0xFF)
#define SURFACE_PALETTE(surface)     ((surface) & 0xFF)

typedef struct {
    u16 point;
    s8 s, t;
} Corner;

typedef struct {
    s32 material;
    Corner corners[3];
} Triangle;

typedef struct {
    s32 material, corners, indices;
    f64 low[3], high[3];
} Part;

typedef struct {
    const char *name;
    ModelInfo **models;
    s32 first, count;
} List;

static const List sLists[EXPORT_LIST_COUNT] = {
    [EXPORT_PROPS] = { "props", gModelList, MODELLIST, ARRAY_COUNT(gModelList) },
    [EXPORT_WEAPONS] = { "weapons", gWeaponModels, 0, ARRAY_COUNT(gWeaponModels) },
    [EXPORT_CHARACTERS] = { "characters", NULL, MODELLIST, ARRAY_COUNT(gModelList) },
    [EXPORT_MODELS] = { "models", NULL, 1, 0 },
    [EXPORT_TEXTURES] = { "textures", NULL, 0, MAXTILES },
    [EXPORT_SOUNDS] = { "sounds", NULL, 1, 0 },
    [EXPORT_MUSIC] = { "music", NULL, 0, 0 },
    [EXPORT_LEVELS] = { "levels", NULL, 0, TOTAL_MAP_COUNT },
    [EXPORT_CHAPTERS] = { "chapters", NULL, 1, CHAPTERS },
};

static const char *const sUnpickedNames[ARRAY_COUNT(gWeaponModels)] = {
    [WEAPON_HAVOC_HEATSEEKERS] = "HAVOC_HEATSEEKERS",       [WEAPON_PEACEKEEPER_MAGNUM] = "PEACEKEEPER_MAGNUM",
    [WEAPON_ENFORCER_PEACEKEEPER] = "ENFORCER_PEACEKEEPER", [WEAPON_ENFORCER_BLASTER] = "ENFORCER_BLASTER",
    [WEAPON_RIPPER_KNIFE] = "JACK_THE_RIPPER_KNIFE",
};

static const char sUsage[] = "Usage: Overclocked -export <category> <number|range|all>\n"
                             "\n"
                             "Categories:\n"
                             "    textures, characters, weapons, props, models,\n"
                             "    sounds, music, levels, chapters\n"
                             "\n"
                             "Examples:\n"
                             "    Overclocked -export textures 5645\n"
                             "    Overclocked -export textures 3760-3767\n"
                             "    Overclocked -export characters all";

/* The assembled reference and each standalone scene share the same geometry and images.
   Only the range of primitives and materials used by each mesh needs to survive the next joint. */
typedef struct {
    char name[NAME_LENGTH];
    s32 firstPart, parts, firstMaterial, materials, bytes, joint;
} Mesh;

static Triangle sTriangles[TRIANGLES_MAX];
static Part sParts[TRIANGLES_MAX];
static s32 sSurfaces[TRIANGLES_MAX];
static bool sMasked[TRIANGLES_MAX];
static Corner sCorners[TRIANGLES_MAX * 3];
static u32 sOrder[TRIANGLES_MAX * 3];

static List list_of(s32 kind)
{
    List from = sLists[kind];

    if (kind == EXPORT_MODELS)
        from.models = assets_models(&from.count);
    if (kind == EXPORT_SOUNDS)
        from.count = soundplayer_effect_count() - from.first;
    if (kind == EXPORT_MUSIC)
        from.count = soundplayer_song_count();
    return from;
}

static s32 tile_info_index(s32 number)
{
    s32 id;

    for (id = 0; id < ARRAY_COUNT(gTileInfo); id++)
        if ((gTileInfo[id].tile == number) && (gTileInfo[id].ramaddr != NULL))
            return id;
    return -1;
}

static bool has_item(s32 kind, const List *from, s32 number)
{
    if (kind == EXPORT_PROPS && getSkeleton(number))
        return false;
    if (kind == EXPORT_WEAPONS && number == WEAPON_PIPEBOMB_REMOTE)
        return false;
    if (kind == EXPORT_CHARACTERS)
        return getSkeleton(number) != NULL;
    if (kind == EXPORT_TEXTURES)
        return tile_info_index(number) >= 0;
    return (from->models == NULL) || (from->models[number - from->first] != NULL);
}

/* Only write under exported, even when a folder already exists as a link. */
static bool make_folder(char *folder, char *report, size_t size)
{
    char *end = folder;
    do
    {
        end = strchr(end, '/');
        if (end != NULL)
            *end = 0;
        if (!file_make_folder(folder) || !file_is_folder(folder))
        {
            snprintf(report, size, "cannot create folder %s", folder);
            return false;
        }
        if (end != NULL)
            *end++ = '/';
    } while (end != NULL);
    return true;
}

static void spell_for_file(char *name)
{
    char *letter;

    for (letter = name; *letter != 0; letter++)
        if ((*letter == ' ') || (*letter == '\n'))
            *letter = '_';
}

static s32 read_triangles(const ModelInfo *info, Mesh *mesh)
{
    const u8 *cmd = info->ramaddr + info->cmd_off;
    const u8 *end = info->ramaddr + MODEL_DSIZE(info);
    s32 points = info->vertex_info->size / (s32)sizeof(ModelVertex);
    Corner slots[SLOT_COUNT] = { 0 };
    s32 count = 0;
    s32 palette = 0;
    s32 texture = 0;
    s32 colour = 0;
    s32 surface, material, length, i;
    bool textured = false;

    mesh->materials = 0;
    for (; cmd < end; cmd += length)
    {
        length = model_cmd_length(cmd);
        switch (cmd[0])
        {
        case CMD_VERTICES_8:
        case CMD_VERTICES_16:
            for (i = 0; i < cmd[2]; i++)
            {
                const u8 *texcoord = model_cmd_texcoord(cmd, i);

                slots[cmd[1] + i].point = model_cmd_point(cmd, i);
                slots[cmd[1] + i].s = (s8)texcoord[0];
                slots[cmd[1] + i].t = (s8)texcoord[1];
            }
            break;
        case CMD_PALETTE:
        case CMD_PALETTE_ALT:
            palette = cmd[1];
            break;
        case CMD_TEXTURE:
        case CMD_TEXTURE_ALT:
            texture = cmd[1];
            textured = true;
            break;
        case CMD_COLOUR:
            colour = ((cmd[1] << 8) | cmd[2]) & 0x7FFF;
            textured = false;
            break;
        case CMD_TRIANGLE:
            if ((mesh->firstPart + count == TRIANGLES_MAX) || (mesh->firstMaterial + count == TRIANGLES_MAX))
                return -1;
            surface = textured ? SURFACE_OF(texture, palette) : colour;
            for (material = mesh->firstMaterial;
                 (material < mesh->firstMaterial + mesh->materials) && (sSurfaces[material] != surface); material++)
                ;
            if (material == mesh->firstMaterial + mesh->materials)
            {
                sSurfaces[material] = surface;
                mesh->materials++;
            }
            sTriangles[count].material = material;
            for (i = 0; i < 3; i++)
            {
                Corner *corner = &sTriangles[count].corners[i];

                *corner = slots[cmd[1 + i]];
                if (corner->point >= points)
                    return -1;
                if (!textured)
                    corner->s = corner->t = 0;
            }
            count++;
            break;
        case CMD_END:
            return count;
        default:
            return -1;
        }
    }
    return -1;
}

static f64 colour_channel(s32 colour, s32 shift)
{
    return ((colour >> shift) & 31) / 31.0;
}

static f64 srgb_to_linear(f64 value)
{
    return (value <= 0.04045) ? (value / 12.92) : pow((value + 0.055) / 1.055, 2.4);
}

static void surface_name(s32 surface, char *name)
{
    s32 texture = SURFACE_TEXTURE(surface);
    s32 palette = SURFACE_PALETTE(surface);

    if (!(surface & SURFACE_TEXTURED))
        snprintf(name, NAME_LENGTH, "colour_%02x%02x%02x", (s32)((colour_channel(surface, 10) * 255.0) + 0.5),
                 (s32)((colour_channel(surface, 5) * 255.0) + 0.5), (s32)((colour_channel(surface, 0) * 255.0) + 0.5));
    else if (texture == palette)
        snprintf(name, NAME_LENGTH, "texture_%02d", texture);
    else
        snprintf(name, NAME_LENGTH, "texture_%02d_palette_%02d", texture, palette);
}

/* Replace the directory entry, never write through a link to an author's working file. */
static bool save_png(const char *path, s32 width, s32 height, const u8 *pixels)
{
    char temp[PATH_LENGTH + sizeof(".tmp")];

    snprintf(temp, sizeof(temp), "%s.tmp", path);
    if (!png_write_new(temp, width, height, pixels, IMAGE_RGBA32_BYTES, false))
        return false;
    if (file_replace(temp, path))
        return true;
    remove(temp);
    return false;
}

static bool write_texture(const ModelInfo *info, s32 surface, const char *path, bool *masked)
{
    const ModelTextureInfo *sizes = (const ModelTextureInfo *)(info->ramaddr + info->texture_info_off);
    const ModelTextureInfo *size = &sizes[SURFACE_TEXTURE(surface)];
    const u8 *colours = info->ramaddr + sizes[SURFACE_PALETTE(surface)].offset;
    const u8 *tile = info->ramaddr + size->offset;
    s32 count = size->dimx * size->dimy;
    s32 i;
    u8 *pixels = (count > 0) ? (u8 *)malloc((size_t)count * IMAGE_RGBA32_BYTES) : NULL;
    bool written;

    if (pixels == NULL)
        return false;
    *masked = false;
    for (i = 0; i < count; i++)
    {
        u16 colour = image_tile_colour(colours, image_tile_index(tile, i));

        if (colour == HIDDEN_COLOUR)
            colour = HIDDEN_SHOWN_AS;
        image_colour_rgba32(colour, &pixels[i * IMAGE_RGBA32_BYTES]);
        *masked = *masked || !(colour & 1);
    }
    written = save_png(path, size->dimx, size->dimy, pixels);
    free(pixels);
    return written;
}

static bool finish_model_file(FILE *file, const char *temp, const char *path)
{
    bool written = !ferror(file);

    if ((fclose(file) == 0) && written && file_replace(temp, path))
        return true;
    remove(temp);
    return false;
}

/* Each part is one glTF primitive, written to the buffer as four runs: positions, normals, texture
   coordinates and indices. write_scene numbers its buffer views and accessors by that order. */
static bool write_shape(const ModelInfo *info, s32 triangles, Mesh *mesh, const char *path)
{
    const ModelTextureInfo *sizes = (const ModelTextureInfo *)(info->ramaddr + info->texture_info_off);
    const ModelVertex *points = (const ModelVertex *)info->vertex_info->ramaddr;
    const ModelLight *lights = (const ModelLight *)(info->ramaddr + info->lights_off);
    char temp[PATH_LENGTH + sizeof(".tmp")];
    FILE *file;
    s32 from, to, i, j, k;

    snprintf(temp, sizeof(temp), "%s.tmp", path);
    file = file_open(temp, "wbx");
    if (file == NULL)
        return false;
    mesh->parts = mesh->bytes = 0;
    for (from = 0; from < triangles; from = to)
    {
        Part *part = &sParts[mesh->firstPart + mesh->parts++];
        s32 surface = sSurfaces[sTriangles[from].material];
        const ModelTextureInfo *size = &sizes[SURFACE_TEXTURE(surface)];

        part->material = sTriangles[from].material;
        part->corners = part->indices = 0;
        for (to = from; (to < triangles) && (sTriangles[to].material == part->material); to++)
        {
            for (i = 0; i < 3; i++)
            {
                const Corner *corner = &sTriangles[to].corners[i];

                for (j = 0; (j < part->corners) && (memcmp(&sCorners[j], corner, sizeof(Corner)) != 0); j++)
                    ;
                if (j == part->corners)
                    sCorners[part->corners++] = *corner;
                sOrder[part->indices++] = (u32)j;
            }
        }
        for (j = 0; j < part->corners; j++)
        {
            const ModelVertex *point = &points[sCorners[j].point];
            f64 at[3] = { point->x, point->y, point->z };
            f32 packed[3];

            for (k = 0; k < 3; k++)
            {
                at[k] *= GLTF_AXIS_SIGN(k) / (f64)GLTF_UNITS_PER_METRE;
                part->low[k] = (j == 0) ? at[k] : MIN(part->low[k], at[k]);
                part->high[k] = (j == 0) ? at[k] : MAX(part->high[k], at[k]);
                packed[k] = (f32)at[k];
            }
            fwrite(packed, sizeof(packed), 1, file);
        }
        for (j = 0; j < part->corners; j++)
        {
            const s8 *normal = lights[sCorners[j].point].n;
            f64 length = sqrt((f64)((normal[0] * normal[0]) + (normal[1] * normal[1]) + (normal[2] * normal[2])));
            f32 packed[3] = { 0.0f, 1.0f, 0.0f };

            for (k = 0; (length > 0.0) && (k < 3); k++)
                packed[k] = (f32)(normal[k] * GLTF_AXIS_SIGN(k) / length);
            fwrite(packed, sizeof(packed), 1, file);
        }
        for (j = 0; j < part->corners; j++)
        {
            f32 packed[2] = { 0.5f, 0.5f };

            if (surface & SURFACE_TEXTURED)
            {
                packed[0] = (f32)((f64)sCorners[j].s / size->dimx);
                packed[1] = (f32)((f64)sCorners[j].t / size->dimy);
            }
            fwrite(packed, sizeof(packed), 1, file);
        }
        mesh->bytes += part->corners * 32 + part->indices * 4;
        fwrite(sOrder, sizeof(sOrder[0]), part->indices, file);
    }
    return finish_model_file(file, temp, path);
}

/* The game uses row vectors. Save the same axes as glTF columns, changing basis
   on both sides so a local vertex lands in the same place in its parent's space. */
static void write_joints(FILE *file, const Mesh *meshes, s32 count, const Skeleton *body, Anim *idle)
{
    s32 i, j, row, col, mesh = 0;
    s32 joints = SKELETON_JOINT_COUNT(body);

    for (i = 0; i < joints; i++)
    {
        Matrix4f matrix;
        bool first = true;

        fprintf(file, "%s\n{", i ? "," : "");
        if ((mesh < count) && (meshes[mesh].joint == i))
        {
            fprintf(file, "\"name\":\"%s\",\"mesh\":%d,", meshes[mesh].name, mesh);
            mesh++;
        }
        else
            fprintf(file, "\"name\":\"joint_%d\",", i);
        pose_frame_matrix(body, idle, 0, i, matrix);
        fprintf(file, "\"matrix\":[");
        for (row = 0; row < 4; row++)
        {
            f32 scale = row == 3 ? 1.0f / GLTF_UNITS_PER_METRE : GLTF_AXIS_SIGN(row);
            for (col = 0; col < 3; col++)
                fprintf(file, "%.9g,", matrix[row][col] * scale * GLTF_AXIS_SIGN(col));
            fputs(row == 3 ? "1]" : "0,", file);
        }
        for (j = 0; j < joints; j++)
            if (JOINT_PARENT(&SKELETON_JOINTS(body)[j]) == i)
            {
                fprintf(file, "%s%d", first ? ",\"children\":[" : ",", j);
                first = false;
            }
        fputs(first ? "}" : "]}", file);
    }
    /* Stand the assembly upright without changing any individual part's local axes. */
    fprintf(file, ",\n{\"name\":\"Reference\",\"rotation\":[0.70710678,0,0,0.70710678],\"children\":[0]}");
}

static bool write_scene(const Mesh *meshes, s32 count, const Skeleton *body, Anim *idle, const char *path)
{
    char temp[PATH_LENGTH + sizeof(".tmp")];
    FILE *file;
    char label[NAME_LENGTH];
    s32 images = 0;
    s32 first = meshes[0].firstPart;
    s32 parts = meshes[count - 1].firstPart + meshes[count - 1].parts - first;
    s32 i, k, m;

    snprintf(temp, sizeof(temp), "%s.tmp", path);
    file = file_open(temp, "wx");
    if (file == NULL)
        return false;
    fprintf(file, "{\n\"asset\":{\"version\":\"2.0\"},\n\"scene\":0,\n\"scenes\":[{\"nodes\":[%d]}],\n\"nodes\":[",
            body ? SKELETON_JOINT_COUNT(body) : 0);
    if (body != NULL)
        write_joints(file, meshes, count, body, idle);
    else
        fprintf(file, "{\"name\":\"%s\",\"mesh\":0}", meshes->name);
    fprintf(file, "],\n\"meshes\":[");
    for (m = 0; m < count; m++)
    {
        const Mesh *mesh = &meshes[m];
        fprintf(file, "%s{\"name\":\"%s\",\"primitives\":[", m ? "," : "", mesh->name);
        for (i = 0; i < mesh->parts; i++)
        {
            s32 part = mesh->firstPart + i;
            s32 index = 4 * (part - first);
            fprintf(file,
                    "%s\n{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TEXCOORD_0\":%d},"
                    "\"indices\":%d,\"material\":%d}",
                    i ? "," : "", index, index + 1, index + 2, index + 3,
                    sParts[part].material - meshes[0].firstMaterial);
        }
        fprintf(file, "\n]}");
    }
    fprintf(file, "],\n\"materials\":[");
    s32 materials = meshes[count - 1].firstMaterial + meshes[count - 1].materials;
    for (i = meshes[0].firstMaterial; i < materials; i++)
    {
        s32 surface = sSurfaces[i];

        surface_name(surface, label);
        fprintf(file, "%s\n{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":1,",
                (i > meshes[0].firstMaterial) ? "," : "", label);
        if (surface & SURFACE_TEXTURED)
            fprintf(file, "\"baseColorTexture\":{\"index\":%d}}%s}", images++,
                    sMasked[i] ? ",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.5" : "");
        else
            fprintf(file, "\"baseColorFactor\":[%.17g,%.17g,%.17g,1]}}", srgb_to_linear(colour_channel(surface, 10)),
                    srgb_to_linear(colour_channel(surface, 5)), srgb_to_linear(colour_channel(surface, 0)));
    }
    fprintf(file, "\n],\n\"accessors\":[");
    for (i = 0; i < parts; i++)
    {
        const Part *part = &sParts[first + i];

        fprintf(file,
                "%s\n{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"VEC3\","
                "\"min\":[%.17g,%.17g,%.17g],\"max\":[%.17g,%.17g,%.17g]}",
                (i > 0) ? "," : "", i * 4, GLTF_FLOAT, part->corners, part->low[0], part->low[1], part->low[2],
                part->high[0], part->high[1], part->high[2]);
        fprintf(file, ",\n{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"VEC3\"}", (i * 4) + 1,
                GLTF_FLOAT, part->corners);
        fprintf(file, ",\n{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"VEC2\"}", (i * 4) + 2,
                GLTF_FLOAT, part->corners);
        fprintf(file, ",\n{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"SCALAR\"}", (i * 4) + 3,
                GLTF_UNSIGNED_INT, part->indices);
    }
    fprintf(file, "\n],\n\"bufferViews\":[");
    for (m = 0; m < count; m++)
    {
        s32 offset = 0;
        for (i = 0; i < meshes[m].parts; i++)
        {
            const Part *part = &sParts[meshes[m].firstPart + i];
            s32 lengths[4] = { part->corners * 12, part->corners * 12, part->corners * 8, part->indices * 4 };
            for (k = 0; k < 4; k++)
            {
                fprintf(file, "%s\n{\"buffer\":%d,\"byteOffset\":%d,\"byteLength\":%d,\"target\":%d}",
                        (m || offset) ? "," : "", m, offset, lengths[k],
                        k == 3 ? GLTF_ELEMENT_ARRAY_BUFFER : GLTF_ARRAY_BUFFER);
                offset += lengths[k];
            }
        }
    }
    fprintf(file, "\n],\n\"buffers\":[");
    for (m = 0; m < count; m++)
        fprintf(file, "%s{\"uri\":\"%s%smodel.bin\",\"byteLength\":%d}", m ? "," : "", body ? meshes[m].name : "",
                body ? "/" : "", meshes[m].bytes);
    fprintf(file, "]");
    if (images > 0)
    {
        fprintf(file,
                ",\n\"samplers\":[{\"magFilter\":%d,\"minFilter\":%d,\"wrapS\":%d,\"wrapT\":%d}],"
                "\n\"textures\":[",
                GLTF_NEAREST, GLTF_NEAREST, GLTF_REPEAT, GLTF_REPEAT);
        for (i = 0; i < images; i++)
            fprintf(file, "%s{\"source\":%d,\"sampler\":0}", (i > 0) ? "," : "", i);
        fprintf(file, "],\n\"images\":[");
        k = 0;
        for (m = 0; m < count; m++)
            for (i = meshes[m].firstMaterial; i < meshes[m].firstMaterial + meshes[m].materials; i++)
                if (sSurfaces[i] & SURFACE_TEXTURED)
                {
                    surface_name(sSurfaces[i], label);
                    fprintf(file, "%s\n{\"name\":\"%s\",\"uri\":\"%s%s%s.png\"}", k++ ? "," : "", label,
                            body ? meshes[m].name : "", body ? "/" : "", label);
                }
        fprintf(file, "\n]");
    }
    fprintf(file, "\n}\n");
    return finish_model_file(file, temp, path);
}

typedef enum { WRITTEN, SKIPPED, FAILED } ExportResult;

static ExportResult export_model(ExportList list, s32 number, char *report, size_t size)
{
    List from = list_of(list);
    s32 slot = number - from.first;
    Mesh meshes[SKELETON_LIMBS_MAX] = { 0 };
    char folder[FOLDER_LENGTH], inside[FOLDER_LENGTH], path[PATH_LENGTH];
    char name[NAME_LENGTH], surface[NAME_LENGTH];
    s32 i, j, count = 0, joints = 1;
    const Skeleton *body = NULL;
    const char *title = NULL;

    if ((slot < 0) || (slot >= from.count))
    {
        snprintf(report, size, "%s has no number %d", from.name, number);
        return SKIPPED;
    }
    if (list == EXPORT_PROPS && getSkeleton(number))
    {
        snprintf(report, size, "%d is a character: use -export characters %d", number, number);
        return SKIPPED;
    }
    if (list == EXPORT_WEAPONS && number == WEAPON_PIPEBOMB_REMOTE)
    {
        snprintf(report, size, "%d is the Pipe Bomb detonator: use -export weapons %d", number, WEAPON_PIPEBOMB);
        return SKIPPED;
    }
    if (list == EXPORT_CHARACTERS)
    {
        body = getSkeleton(number);
        if (!body || (SKELETON_JOINT_COUNT(body) > SKELETON_LIMBS_MAX))
        {
            snprintf(report, size, "no character at %d", number);
            return SKIPPED;
        }
        joints = SKELETON_JOINT_COUNT(body);
    }
    if (list == EXPORT_WEAPONS)
    {
        title = sUnpickedNames[number] ? sUnpickedNames[number] : weapon_select_get_name(number);
        if (number == WEAPON_PIPEBOMB)
            joints = 2; /* the bomb and its detonator */
    }
    if (title != NULL)
        snprintf(name, sizeof(name), "%d_%s", number, title);
    else
        snprintf(name, sizeof(name), "%d", number);
    spell_for_file(name);
    if (list == EXPORT_MODELS)
        snprintf(folder, sizeof(folder), OUTPUT_FOLDER "/models/%s", name);
    else
        snprintf(folder, sizeof(folder), OUTPUT_FOLDER "/models/%s/%s", from.name, name);

    for (j = 0; j < joints; j++)
    {
        Mesh *mesh = &meshes[count];
        const ModelInfo *info;
        const char *part = NULL;
        char joint[16];
        s32 triangles;

        if (body)
        {
            info = limb_model(body, j);
            part = replacements_part_name(body, j, joint);
        }
        else if (j == 1)
        {
            info = gWeaponModels[WEAPON_PIPEBOMB_REMOTE];
            part = "remote";
        }
        else
            info = from.models[slot];
        if (!info || !info->vertex_info)
            continue;
        mesh->joint = j;
        if (count > 0)
        {
            mesh->firstPart = mesh[-1].firstPart + mesh[-1].parts;
            mesh->firstMaterial = mesh[-1].firstMaterial + mesh[-1].materials;
        }
        triangles = read_triangles(info, mesh);
        if (triangles < 0)
        {
            snprintf(report, size, "cannot read %s %d", from.name, number);
            return FAILED;
        }
        if (!triangles)
            continue;
        snprintf(mesh->name, sizeof(mesh->name), "%s", part ? part : name);
        snprintf(inside, sizeof(inside), "%s%s%s", folder, part ? "/" : "", part ? part : "");
        if (!make_folder(inside, report, size))
            return FAILED;
        for (i = mesh->firstMaterial; i < mesh->firstMaterial + mesh->materials; i++)
        {
            if (!(sSurfaces[i] & SURFACE_TEXTURED))
                continue;
            surface_name(sSurfaces[i], surface);
            snprintf(path, sizeof(path), "%s/%s.png", inside, surface);
            if (!write_texture(info, sSurfaces[i], path, &sMasked[i]))
                goto failed;
        }
        snprintf(path, sizeof(path), "%s/model.bin", inside);
        if (!write_shape(info, triangles, mesh, path))
            goto failed;
        snprintf(path, sizeof(path), "%s/model.gltf", inside);
        if (!write_scene(mesh, 1, NULL, NULL, path))
            goto failed;
        count++;
    }
    if (!count)
    {
        snprintf(report, size, "%s %d has no model data", from.name, number);
        return SKIPPED;
    }
    if (body)
    {
        snprintf(path, sizeof(path), "%s/reference.gltf", folder);
        if (!write_scene(meshes, count, body, anim_idle(body), path))
            goto failed;
    }
    snprintf(report, size, "saved to %s", folder);
    return WRITTEN;
failed:
    snprintf(report, size, "cannot write %s", path);
    return FAILED;
}

static ExportResult export_texture(s32 number, char *report, size_t size)
{
    List from = list_of(EXPORT_TEXTURES);
    s32 id = tile_info_index(number);
    s32 count = (id >= 0) ? gTileInfo[id].dimx * gTileInfo[id].dimy : 0;
    u8 *pixels = (count > 0) ? (u8 *)malloc((size_t)count * IMAGE_RGBA32_BYTES) : NULL;
    char folder[FOLDER_LENGTH], path[PATH_LENGTH];
    bool written;

    if ((count > 0) && (pixels == NULL))
    {
        snprintf(report, size, "cannot allocate picture %d", number);
        return FAILED;
    }
    if ((pixels == NULL) || !image_read_tile(id, pixels))
    {
        free(pixels);
        snprintf(report, size, "%s %d has no picture", from.name, number);
        return SKIPPED;
    }
    snprintf(folder, sizeof(folder), OUTPUT_FOLDER "/textures");
    if (!make_folder(folder, report, size))
    {
        free(pixels);
        return FAILED;
    }
    snprintf(path, sizeof(path), "%s/" TILE_FILENAME, folder, number);
    written = save_png(path, gTileInfo[id].dimx, gTileInfo[id].dimy, pixels);
    free(pixels);
    if (written && (gTileInfo[id].flags & TILE_SHARES_PALETTE))
        snprintf(report, size, "reference only: %s", path);
    else
        snprintf(report, size, written ? "saved to %s" : "could not write %s", path);
    return written ? WRITTEN : FAILED;
}

static ExportResult export_picture(ExportList list, s32 number, char *report, size_t size)
{
    bool level = list == EXPORT_LEVELS;
    s32 entry = 0;
    s32 id = level ? screens_level_block(number, &entry) : chapter_picture_block(number);
    if (id < 0)
    {
        snprintf(report, size, "map %d has no original preview", number);
        return SKIPPED;
    }
    const ScreenImage *picture = assets_screen(id, entry);
    s32 count = picture->width * picture->height;
    const u8 *block = gEdlBlocks[id].romstart;
    u8 *pixels = (u8 *)malloc((size_t)count * IMAGE_RGBA32_BYTES);
    char folder[FOLDER_LENGTH], path[PATH_LENGTH];
    bool written = pixels != NULL;
    s32 i;

    for (i = 0; written && (i < count); i++)
        image_colour_rgba32(image_tile_colour(block + picture->paloff, block[picture->texoff + i]),
                            &pixels[i * IMAGE_RGBA32_BYTES]);
    if (written)
    {
        snprintf(folder, sizeof(folder), OUTPUT_FOLDER "/interface%s", level ? "/levels" : "");
        if (!make_folder(folder, report, size))
        {
            free(pixels);
            return FAILED;
        }
        snprintf(path, sizeof(path), "%s/%s%d.png", folder, level ? "" : "chapter_", number);
        written = save_png(path, picture->width, picture->height, pixels);
    }
    free(pixels);
    if (written)
        snprintf(report, size, "saved to %s", path);
    else
        snprintf(report, size, "could not write %s %d", sLists[list].name, number);
    return written ? WRITTEN : FAILED;
}

static ExportResult export_sound(ExportList list, s32 number, char *report, size_t size)
{
    List from = list_of(list);
    bool song = (list == EXPORT_MUSIC);
    char folder[FOLDER_LENGTH], path[PATH_LENGTH], name[NAME_LENGTH];
    char temp[PATH_LENGTH + sizeof(".tmp")];
    FILE *file;
    musHandle handle;
    s32 frames;

    if ((number < from.first) || (number >= from.first + from.count))
    {
        snprintf(report, size, "%s has no number %d", from.name, number);
        return FAILED;
    }
    snprintf(folder, sizeof(folder), OUTPUT_FOLDER "/%s", from.name);
    if (!make_folder(folder, report, size))
        return FAILED;
    if (song)
        snprintf(name, sizeof(name), "%02d_%s", number, soundplayer_song_name(number));
    else
        snprintf(name, sizeof(name), "%04d", number);
    spell_for_file(name);
    snprintf(path, sizeof(path), "%s/%s.wav", folder, name);
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    file = file_open(temp, "wbx");
    if (file == NULL)
    {
        snprintf(report, size, "cannot create %s", temp);
        return FAILED;
    }

    playback_lock();
    soundplayer_hush();
    setVolume(VOLUME_FULL, VOLUME_FULL);
    handle = song ? soundplayer_start_song(number) : MusStartEffect(number);
    frames = (handle == 0) ? 0
                           : render_to_wav(file, handle, song ? SONG_FADE_SECONDS : SOUND_FADE_SECONDS,
                                           song ? SONG_SECONDS_MAX : SOUND_SECONDS_MAX);
    soundplayer_hush();
    audio_apply_volume();
    playback_unlock();

    if (!file_close_synced(file))
        frames = -1;
    if ((frames > 0) && file_replace(temp, path))
    {
        snprintf(report, size, "saved to %s", path);
        return WRITTEN;
    }
    remove(temp);
    if (frames == 0)
    {
        snprintf(report, size, "%s %d makes no sound", from.name, number);
        return SKIPPED;
    }
    snprintf(report, size, "cannot write %s", path);
    return FAILED;
}

static ExportResult export_one(ExportList list, s32 number, char *report, size_t size)
{
    switch (list)
    {
    case EXPORT_TEXTURES:
        return export_texture(number, report, size);
    case EXPORT_CHAPTERS:
    case EXPORT_LEVELS:
        return export_picture(list, number, report, size);
    case EXPORT_SOUNDS:
    case EXPORT_MUSIC:
        return export_sound(list, number, report, size);
    default:
        return export_model(list, number, report, size);
    }
}

bool export_item(ExportList list, s32 number, char *report, size_t size)
{
    return export_one(list, number, report, size) == WRITTEN;
}

static bool read_number(const char **text, s32 *number)
{
    char *end;
    s64 value;

    if ((**text < '0') || (**text > '9'))
        return false;
    value = strtoll(*text, &end, 10);
    if (value > INT_MAX)
        return false;
    *number = (s32)value;
    *text = end;
    return true;
}

static bool read_range(const char *text, s32 *low, s32 *high)
{
    if (!read_number(&text, low))
        return false;
    *high = *low;
    if (*text == '-')
    {
        text++;
        if (!read_number(&text, high))
            return false;
    }
    return (*text == 0) && (*low <= *high);
}

static void describe_export(ExportList kind, s32 number)
{
    char levels[PLACED_LEVELS_LENGTH];

    if (kind == EXPORT_WEAPONS)
    {
        printf("  WEAPON SLOT %d", number);
        if ((number >= ARRAY_COUNT(gWeaponPickupPicnum)) || (gWeaponPickupPicnum[number] < 0))
        {
            putchar('\n');
            return;
        }
        number = gWeaponPickupPicnum[number];
        printf("  PICKUP %d", number);
    }
    else if (kind == EXPORT_CHARACTERS)
    {
        printf("  CHARACTER %d", number);
        for (s32 i = 0; i < ARRAY_COUNT(gCharacterList); i++)
            if (gCharacterList[i].picnum == number)
            {
                printf(" %s", gCharacterList[i].actor);
                break;
            }
    }
    else if ((kind != EXPORT_PROPS) && (kind != EXPORT_TEXTURES))
        return;
    placed_describe_levels(number, kind == EXPORT_TEXTURES, levels, sizeof(levels));
    printf("  %s\n", levels);
}

static bool export_range(const char *list, const char *which)
{
    char report[EXPORT_REPORT_LENGTH];
    s32 wrote = 0;
    s32 skipped = 0;
    s32 failed = 0;
    s32 kind, low, high, last, number;
    List from;

    for (kind = 0; (kind < EXPORT_LIST_COUNT) && (strcmp(list, sLists[kind].name) != 0); kind++)
        ;
    if (kind == EXPORT_LIST_COUNT)
    {
        puts(sUsage);
        return false;
    }
    from = list_of(kind);
    low = from.first;
    high = last = from.first + from.count - 1;
    if ((strcmp(which, "all") != 0) && !read_range(which, &low, &high))
    {
        puts(sUsage);
        return false;
    }
    for (number = MAX(low, from.first); number <= MIN(high, last); number++)
    {
        if ((low != high) && !has_item(kind, &from, number))
            continue;
        ExportResult result = export_one((ExportList)kind, number, report, sizeof(report));
        puts(report);
        switch (result)
        {
        case WRITTEN:
            wrote++;
            if ((low == high) || (kind == EXPORT_CHARACTERS) || (kind == EXPORT_WEAPONS))
                describe_export((ExportList)kind, number);
            break;
        case SKIPPED:
            skipped++;
            break;
        case FAILED:
            failed++;
            break;
        }
    }
    printf("wrote %d, skipped %d\n", wrote, skipped);
    if (failed > 0)
        printf("failed %d\n", failed);
    return (wrote > 0) && (failed == 0);
}

void export_run_if_asked(int argc, char *argv[])
{
    if ((argc < 2) || (strcmp(argv[1], "-export") != 0))
        return;
    if (argc != 4)
    {
        puts(sUsage);
        exit(1);
    }
    if (!rom_find())
    {
        puts(ROM_MISSING_TEXT);
        exit(1);
    }
    if (!load_assets())
        exit(1);
    rom_free();
    initAudio();
    exit(export_range(argv[2], argv[3]) ? 0 : 1);
}

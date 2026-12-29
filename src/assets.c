#include "assets.h"

#include "asset_data.h"
#include "asset_ids.h"
#include "banks.h"
#include "code0/edl.h"
#include "code0/engine.h"
#include "code1/EB300.h"
#include "rom.h"
#include "static/tileinfo.h"

/* Raw saves contain pointers to these records. Keep them in the executable
   image, outside the game's evictable cache and its snapshot sections. */
#define ASSET_BYTES (64u * 1024 * 1024)
_Alignas(16) static u8 sStorage[ASSET_BYTES];
static size_t sUsed;

void *asset_alloc(size_t bytes)
{
    size_t start = (sUsed + 15) & ~(size_t)15;
    if (bytes > ASSET_BYTES - start)
    {
        fprintf(stderr, "Assets exceed %u bytes\n", ASSET_BYTES);
        abort();
    }
    sUsed = start + bytes;
    return sStorage + start;
}

ModelInfo **assets_models(s32 *count)
{
    *count = ARRAY_COUNT(sModels);
    return sModels;
}

Anim **assets_anims(s32 *count)
{
    *count = ARRAY_COUNT(sAnims);
    return sAnims;
}

/* Every EDL stream in the validated US image has a big-endian size header.
   The plain records may include trailing linker padding. */
static u8 *unpack(size_t *size)
{
    s32 length;
    u8 *src = rom_next_asset(&length);
    if (memcmp(src, "EDL", 3) == 0)
    {
        if (read_be32(src + 4) > (u32)length || read_be32(src + 8) > ASSET_BYTES)
            return NULL;
        *size = read_be32(src + 8);
        u8 *data = asset_alloc(*size);
        return decompressEDL(src, data) == 0 ? data : NULL;
    }

    *size = length;
    return memcpy(asset_alloc(length), src, length);
}

static void native_shorts(u8 *data, size_t bytes)
{
#if SYS_ENDIAN == SYS_LITTLE_ENDIAN
    for (size_t i = 0; i < bytes; i += 2)
    {
        u16 value = read_be16(data + i);
        memcpy(data + i, &value, sizeof(value));
    }
#endif
}

static bool read_tile(TileInfo *tile)
{
    s32 length;
    u8 *src = rom_next_asset(&length);
    bool compressed = memcmp(src, "EDL", 3) == 0;
    u32 size = compressed ? read_be32(src + 8) : (u32)length;
    bool shared = (tile->flags & TILE_SHARES_PALETTE) != 0;
    if (tile->filesize > length || size > UINT16_MAX || (!shared && size < TILE_PALETTE_BYTES))
        return false;

    /* Reserve a full rectangle for drawing even when the record ends early. */
    size_t pixels = (size_t)tile->dimx * tile->dimy;
    size_t rectangle = shared ? pixels : TILE_PALETTE_BYTES + (pixels + 1) / 2;
    u8 *data = asset_alloc(size < rectangle ? rectangle : size);
    if (compressed)
    {
        if (decompressEDL(src, data) != 0)
            return false;
    }
    else
        memcpy(data, src, size);

    /* Embedded CI4 palettes are little-endian. The renderer and exporter expect
       big-endian RGBA5551, as in model palettes. */
    if (!shared)
    {
        for (int i = 0; i < TILE_PALETTE_BYTES; i += 2)
        {
            u8 low = data[i];
            data[i] = data[i + 1];
            data[i + 1] = low;
        }
    }
    tile->ramaddr = data;
    /* The raw ROM span includes linker padding. Keep the original byte count
       for those tiles so the viewer doesn't mistake padding for pixels. */
    if (compressed)
        tile->filesize = (u16)size;
    return true;
}

static bool read_model(ModelInfo *model)
{
    ModelVertexInfo *vertices = model->vertex_info;
    if (vertices == NULL)
        return true;

    /* The ROM stores model and animation records uncompressed. The vertex payload
       has its own aligned file offset after the commands and lights. */
    s32 length;
    u8 *src = rom_next_asset(&length);
    s32 offset = vertices->fileoff - model->fileoff;
    if (offset < model->unk8 || offset > length - model->vertex_size)
        return false;
    u8 *data = memcpy(asset_alloc(length), src, length);
    model->ramaddr = data;
    vertices->ramaddr = data + offset;
    native_shorts(vertices->ramaddr, model->vertex_size);
    for (size_t i = model->texture_info_off; i < model->cmd_off; i += sizeof(ModelTextureInfo))
    {
        ModelTextureInfo texture = {
            (s16)read_be16(src + i), (s16)read_be16(src + i + 2), (s32)read_be32(src + i + 4)
        };
        memcpy(data + i, &texture, sizeof(texture));
    }
    return true;
}

static bool read_anim(Anim *anim)
{
    s32 length;
    u8 *src = rom_next_asset(&length);
    if (anim->dsize > length)
        return false;
    anim->ramaddr = memcpy(asset_alloc(anim->dsize), src, anim->dsize);
    native_shorts(anim->ramaddr, anim->dsize);
    ANIM_ROOT_KEYS(anim) = (RootKey *)anim->ramaddr;
    ANIM_LIMB_KEYS(anim) = (LimbKey *)(ANIM_ROOT_KEYS(anim) + ANIM_FRAME_COUNT(anim));
    return true;
}

/* Each map array consists of fixed-size records with consecutive 32-bit,
   16-bit, then byte fields. */
static void native_records(u8 *data, size_t size, size_t stride, size_t shortsOffset, size_t bytesOffset)
{
    for (size_t pos = 0; pos < size; pos += stride)
    {
        u8 *record = data + pos;
        for (size_t i = 0; i < shortsOffset; i += 4)
        {
            u32 value = read_be32(record + i);
            memcpy(record + i, &value, sizeof(value));
        }
        native_shorts(record + shortsOffset, bytesOffset - shortsOffset);
    }
}

static bool read_map(MapInfo *map)
{
    size_t vertexBytes, wallBytes, sectorBytes, spriteBytes;
    u8 *vertices = unpack(&vertexBytes);
    u8 *walls = unpack(&wallBytes);
    u8 *sectors = unpack(&sectorBytes);
    u8 *sprites = unpack(&spriteBytes);

    if (!vertices || !walls || !sectors || !sprites ||
        wallBytes != map->walls * sizeof(WallType) || sectorBytes != map->sectors * sizeof(SectorType) ||
        spriteBytes != map->sprites * sizeof(SpriteType))
        return false;

    size_t triangles = 0;
    for (int i = 0; i < map->sectors; i++)
    {
        const u8 *sector = sectors + i * sizeof(SectorType);
        triangles += sector[offsetof(SectorType, floorvtxnum)] + sector[offsetof(SectorType, ceilingvtxnum)];
    }
    if (vertexBytes != triangles * 3 * sizeof(Vertex))
        return false;

    native_records(vertices, vertexBytes, sizeof(Vertex), 0, offsetof(VertexV, cn));
    native_records(walls, wallBytes, sizeof(WallType), offsetof(WallType, point2), offsetof(WallType, shade));
    native_records(sectors, sectorBytes, sizeof(SectorType), offsetof(SectorType, wallptr),
                   offsetof(SectorType, ceilingshade));
    native_records(sprites, spriteBytes, sizeof(SpriteType), offsetof(SpriteType, cstat), offsetof(SpriteType, unk24));

    /* loadMap reads this entire span with one readRom call. */
    map->rom_start = vertices;
    map->rom_end = sprites + spriteBytes;
    map->wall_offset = (s32)(walls - vertices);
    map->sector_offset = (s32)(sectors - vertices);
    map->sprite_offset = (s32)(sprites - vertices);
    return true;
}

/* CI8 pictures loaded with gDPLoadTextureBlockS are pre-swizzled for
   alternating TMEM rows. Each odd row exchanges the halves of every word. */
static void linearize(u8 *data, const ScreenImage *image)
{
    for (; image->texoff >= 0; image++)
    {
        for (int y = 1; y < image->height; y += 2)
        {
            u8 *row = data + image->texoff + y * image->width;
            for (int x = 0; x < image->width; x += 8)
            {
                u8 tmp[4];
                memcpy(tmp, row + x, 4);
                memcpy(row + x, row + x + 4, 4);
                memcpy(row + x + 4, tmp, 4);
            }
        }
    }
}

const ScreenImage *assets_screen(s32 block, s32 entry)
{
    static const ScreenImage *const pictures[ARRAY_COUNT(sArtIds)] = {
        D_800DFA40, D_800DFA68, D_800DFA90, D_800DFAB8, D_800DFAE0, D_800E0778,
        gChapterPicture, gChapterPicture, gChapterPicture, gChapterPicture, gChapterPicture,
        D_800DFB08, D_800DFFCC, D_800E0404, gLevelPictures, D_800E064C,
        [28] = D_800E07DC, [29] = D_800E0804,
    };
    return pictures[block] ? &pictures[block][entry] : NULL;
}

static bool read_art(int id)
{
    const ScreenImage *picture = assets_screen(id, 0);
    edlUnkStruct1 *block = &gEdlBlocks[id];
    size_t size;
    u8 *data = unpack(&size);
    if (!data)
        return false;
    if (picture)
        linearize(data, picture);

    /* Title and menu geometry has a big-endian count, native XYZ triples,
       then a byte stream parsed by swap16/swap32 in code0/82480.c. */
    for (int i = 0; i < sArtModels[id]; i++)
    {
        u8 *item = data + block->offset[i];
        native_shorts(item + 2, read_be16(item) * sizeof(ModelVertex));
    }
    block->romstart = data;
    block->romend = data + size;
    block->handle = &block->romstart;
    return true;
}

bool load_assets(void)
{
    rom_assets_open();
    for (int i = 0; i < TILENUM; i++)
        if (!read_tile(&gTileInfo[i]))
            return false;
    for (int i = 0; i < ARRAY_COUNT(sModels); i++)
        if (!read_model(sModels[i]))
            return false;
    for (int i = 0; i < ARRAY_COUNT(sAnims); i++)
        if (!read_anim(sAnims[i]))
            return false;
    for (int i = 0; i < ARRAY_COUNT(sMapIds); i++)
        if (!read_map(&gMapInfo[sMapIds[i]]))
            return false;
    for (int i = 0; i < ARRAY_COUNT(D_801CBCE8); i++)
    {
        s32 size;
        u8 *src = rom_next_asset(&size);
        D_801CBCE8[i] = memcpy(asset_alloc(size), src, size);
    }
    for (int i = 0; i < ARRAY_COUNT(sArtIds); i++)
        if (!read_art(sArtIds[i]))
            return false;
    return banks_load();
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "common.h"
#include "code0/9410.h"
#include "code0/edl.h"
#include "static/tileinfo.h"

#include "assets.h"
#include "fast3d/gfx_api.h"
#include "configfile.h"
#include "gamedefs.h"
#include "image.h"
#include "imagefile.h"
#include "file.h"
#include "player_state.h"
#include "packs.h"
#include "model.h"
#include "textures.h"

#define FOLDER           "textures"
#define BLEED_TEXELS     4
/* Mark unreached texels 0 and texels with nonzero alpha 1. Later marks record which pass supplied
   the colour so each pass takes colour only from earlier passes. */
#define FIRST_BLEED_PASS 2
#define PATH_LENGTH      160

typedef struct {
    uintptr_t texels;
    s32 tileIndex;
} Entry;

typedef struct {
    u8 *pixels;
    s32 width, height, pack;
    bool checkedDukeTalk;
    PropChoices duketalk;
} DecodedTile;

typedef struct {
    char folder[PATH_LENGTH];
    PackPicture *preview;
} TileProbe;

static Entry sEntries[TILENUM];
static s32 sCount;
static bool sIndexed;
static bool sUnavailable[TILENUM];
static bool sOriginalTiles;
static DecodedTile sDecoded[TILENUM];

/* Read the top tile pack's wall, sector and sprite files during the opening
   camera. Each reader reads up to 4 MiB and prepares up to 6 MiB of RGBA.
   Keep the encoded bytes for larger tiles. Only the drawing thread selects
   the actual pack and uploads to GL. Readers never touch the live map. */
typedef struct {
    s32 number;
    s32 width, height; /* A positive width identifies prepared RGBA data. */
    u8 *data;
    size_t size;
} TileRead;

typedef struct {
    SDL_Thread *thread;
    SDL_sem *start;
} Reader;

static TileRead sReads[TILENUM];
static s32 sOrder[TILENUM], sFrequency[TILENUM], sRequested;
static Reader sReaders[2];
static SDL_sem *sFinished;
static bool sReading;
static s32 sReaderCount;
static SDL_atomic_t sNext, sStop;
static SDL_SpinLock sReadLock;
static const char *sRoot;

static int frequent_first(const void *p, const void *q)
{
    s32 a = *(const s32 *)p, b = *(const s32 *)q;

    return sFrequency[b] - sFrequency[a];
}

static void read_tiles(void)
{
    size_t remaining = 4 * 1024 * 1024;
    size_t pixelsLeft = 6 * 1024 * 1024 / IMAGE_RGBA32_BYTES;
    s32 requestIndex;

    while (remaining && !SDL_AtomicGet(&sStop) && ((requestIndex = SDL_AtomicAdd(&sNext, 1)) < sRequested))
    {
        TileRead *tile = &sReads[sOrder[requestIndex]];
        char path[PATH_LENGTH];
        size_t size;
        bool missing;
        u8 *data, *pixels;
        s32 width, height;

        snprintf(path, sizeof(path), "%s" FOLDER "/" TILE_FILENAME, sRoot, tile->number);
        if (!file_is_asset(path))
            continue;
        data = file_read_limited(path, &size, &missing, remaining);
        if (!data)
            continue;
        remaining -= size;
        pixels = (pixelsLeft && size) ? imagefile_decode_limited(data, size, pixelsLeft, &width, &height) : NULL;
        if (pixels)
        {
            pixelsLeft -= (size_t)width * height;
            textures_bleed_transparent(pixels, width, height);
            free(data);
            data = pixels;
        }
        SDL_AtomicLock(&sReadLock);
        if (pixels)
        {
            tile->width = width;
            tile->height = height;
        }
        tile->data = data;
        tile->size = size;
        SDL_AtomicUnlock(&sReadLock);
    }
    file_release_listing();
}

static int SDLCALL wait_for_map(void *arg)
{
    Reader *reader = arg;

    while (SDL_SemWait(reader->start) == 0 && sRoot)
    {
        read_tiles();
        SDL_SemPost(sFinished);
    }
    return 0;
}

/* Each reader signals once per map. Join this batch before reusing its
   slots or discarding bytes left over after an on-demand load. */
static void stop_reads(void)
{
    s32 i;

    if (!sReading)
        return;
    SDL_AtomicSet(&sStop, 1);
    for (i = 0; i < sReaderCount; i++)
        SDL_SemWait(sFinished);
    sReading = false;
    for (i = 0; i < TILENUM; i++)
        free(sReads[i].data);
    memset(sReads, 0, sizeof(sReads));
}

static void close_readers(void)
{
    stop_reads();
    sRoot = NULL;
    while (sReaderCount)
    {
        Reader *reader = &sReaders[--sReaderCount];

        SDL_SemPost(reader->start);
        SDL_WaitThread(reader->thread, NULL);
        SDL_DestroySemaphore(reader->start);
    }
    SDL_DestroySemaphore(sFinished);
}

void textures_init(void)
{
    s32 i;

    /* Start once. Creating a thread during a map change can stall the
       next buffer swap even when the new thread does no work. */
    s32 limit = MIN(SDL_GetCPUCount() - 1, ARRAY_COUNT(sReaders));

    if (!packs_tile_count() || (limit < 1))
        return;
    sFinished = SDL_CreateSemaphore(0);
    if (!sFinished)
        return;
    if (atexit(close_readers) != 0)
    {
        SDL_DestroySemaphore(sFinished);
        return;
    }
    for (i = 0; i < limit; i++)
    {
        Reader *reader = &sReaders[i];

        reader->start = SDL_CreateSemaphore(0);
        if (!reader->start)
            break;
        reader->thread = SDL_CreateThread(wait_for_map, "tiles", reader);
        if (!reader->thread)
        {
            SDL_DestroySemaphore(reader->start);
            break;
        }
        sReaderCount++;
    }
}

static void request_tile(s32 tile)
{
    s32 tileIndex;

    if ((tile <= 0) || (tile >= MAXTILES))
        return;
    tileIndex = getTileId(tile);
    if ((tileIndex < TILENUM) && (gTileInfo[tileIndex].tile == tile) &&
        !(gTileInfo[tileIndex].flags & TILE_SHARES_PALETTE) && !sUnavailable[tileIndex] && !sDecoded[tileIndex].pixels)
    {
        if (sFrequency[tileIndex]++ == 0)
            sOrder[sRequested++] = tileIndex;
        sReads[tileIndex].number = tile;
    }
}

void textures_load_map(void)
{
    s32 i;

    stop_reads();
    if (!sReaderCount || !configUseReplacements || !packs_tile_count())
        return;

    memset(sFrequency, 0, sizeof(sFrequency));
    sRequested = 0;
    for (i = 0; i < gNumWalls; i++)
    {
        request_tile(gpWall[i].picnum);
        request_tile(gpWall[i].overpicnum);
    }
    for (i = 0; i < gNumSectors; i++)
    {
        request_tile(gpSector[i].floorpicnum);
        request_tile(gpSector[i].ceilingpicnum);
    }
    for (i = 0; i < MAXSPRITES; i++)
        if (!sprite_is_free(&gpSprite[i]))
            request_tile(gpSprite[i].picnum);

    qsort(sOrder, sRequested, sizeof(sOrder[0]), frequent_first);
    /* Pack roots keep their addresses. textures_frame discards pending reads if priority changes. */
    sRoot = packs_tile_root(0);
    SDL_AtomicSet(&sStop, 0);
    SDL_AtomicSet(&sNext, 0);
    sReading = true;
    for (i = 0; i < sReaderCount; i++)
        SDL_SemPost(sReaders[i].start);
}

static u8 *read_tile(s32 tileIndex, s32 pack, const char *path, s32 *width, s32 *height)
{
    TileRead ready = { 0 };
    u8 *pixels;

    if (!pack && sReading)
    {
        SDL_AtomicLock(&sReadLock);
        ready = sReads[tileIndex];
        sReads[tileIndex].data = NULL;
        SDL_AtomicUnlock(&sReadLock);
    }
    if (!ready.data)
        pixels = imagefile_load(path, width, height);
    else if (ready.width)
    {
        *width = ready.width;
        *height = ready.height;
        return ready.data;
    }
    else
    {
        pixels = ready.size ? imagefile_decode(ready.data, ready.size, width, height) : NULL;
        free(ready.data);
        if (!pixels)
            fprintf(stderr, "%s: cannot read image\n", path);
    }
    if (pixels)
        textures_bleed_transparent(pixels, *width, *height);
    return pixels;
}

static bool probe_tile(const char *name, void *context)
{
    TileProbe *probe = context;
    PackPicture *preview = probe->preview;
    char expected[32];
    s32 tile, i;

    if (sscanf(name, "tile_%5d", &tile) != 1)
        return false;
    snprintf(expected, sizeof(expected), TILE_FILENAME, tile);
    if (strcmp(expected, name) != 0)
        return false;
    for (i = 0; i < TILENUM; i++)
        if ((gTileInfo[i].tile == tile) && (gTileInfo[i].ramaddr != NULL) &&
            !(gTileInfo[i].flags & TILE_SHARES_PALETTE))
        {
            snprintf(preview->path, sizeof(preview->path), "%s/%s", probe->folder, expected);
            if (!imagefile_probe(preview->path))
                return false;
            preview->tileIndex = i;
            return true;
        }
    return false;
}

void textures_scan_pack(const char *root, PackPicture *preview)
{
    TileProbe probe = { .preview = preview };

    snprintf(probe.folder, sizeof(probe.folder), "%s" FOLDER, root);
    if (!file_find_in_folder(probe.folder, probe_tile, &probe))
    {
        preview->path[0] = '\0';
        if (file_is_folder(probe.folder))
            fprintf(stderr, "%s: no usable tiles. Copy the exported PNG with its full name, e.g. tile_0132.png. "
                            "Shared-palette tiles are for reference only.\n", probe.folder);
    }
}

/* Read directly from the game data. The live image cache can contain a higher-priority pack. */
static void load_original(const PackPicture *source, Picture *picture)
{
    u8 *pixels;

    if (source->tileIndex >= 0)
    {
        const TileInfo *info = &gTileInfo[source->tileIndex];

        pixels = malloc((size_t)info->dimx * info->dimy * IMAGE_RGBA32_BYTES);
        if (pixels && image_read_tile(source->tileIndex, pixels))
            *picture = (Picture){ pixels, info->dimx, info->dimy };
        else
            free(pixels);
    }
    else if (source->block >= 0)
    {
        const ScreenImage *screen = assets_screen(source->block, source->entry);
        const u8 *data = gEdlBlocks[source->block].romstart;
        const u8 *indices;
        bool tally = screen == gChapterPicture;
        s32 i, count, width, height;

        if (screen == NULL)
            return;
        indices = data + screen->texoff;
        width = screen->width;
        height = screen->height;
        /* The tally displays the middle 480 lines of a 320 x 512 image at 4:3.
           Repeat each column so a square-pixel preview has the same proportions. */
        if (tally)
        {
            height = SCREEN_HEIGHT * 2;
            indices += (screen->height - height) / 2 * width;
            width *= 2;
        }
        count = width * height;
        pixels = malloc((size_t)count * IMAGE_RGBA32_BYTES);
        if (!pixels)
            return;
        for (i = 0; i < count; i++)
            image_colour_rgba32(image_tile_colour(data + screen->paloff, indices[tally ? i / 2 : i]),
                                pixels + i * IMAGE_RGBA32_BYTES);
        *picture = (Picture){ pixels, width, height };
    }
}

const Picture *textures_preview(const PackPicture *source, bool replacement)
{
    static const PackPicture *last;
    static Picture original, replaced;
    const Picture *shown = replacement ? &replaced : &original;

    if (source != last)
    {
        free((void *)original.pixels);
        free((void *)replaced.pixels);
        original = replaced = (Picture){ 0 };
        last = source;
        load_original(source, &original);
        image_load_colour(source->path, &replaced);
        if (original.pixels)
            image_forget_texture(original.pixels);
        if (replaced.pixels)
            image_forget_texture(replaced.pixels);
    }
    return shown->pixels ? shown : NULL;
}

static int by_address(const void *a, const void *b)
{
    uintptr_t left = ((const Entry *)a)->texels;
    uintptr_t right = ((const Entry *)b)->texels;

    return (left > right) - (left < right);
}

static void index_tiles(void)
{
    s32 i;

    for (i = 0; i < TILENUM; i++)
        if ((gTileInfo[i].ramaddr != NULL) && !(gTileInfo[i].flags & TILE_SHARES_PALETTE))
        {
            sEntries[sCount].texels = (uintptr_t)gTileInfo[i].ramaddr + TILE_PALETTE_BYTES;
            sEntries[sCount].tileIndex = i;
            sCount++;
        }
    qsort(sEntries, sCount, sizeof(Entry), by_address);
    sIndexed = true;
}

static const Entry *entry_at(uintptr_t addr)
{
    s32 low = 0;
    s32 high = sCount - 1;
    s32 mid;
    const Entry *found = NULL;
    const TileInfo *info;

    while (low <= high)
    {
        mid = (low + high) / 2;
        if (sEntries[mid].texels <= addr)
        {
            found = &sEntries[mid];
            low = mid + 1;
        }
        else
            high = mid - 1;
    }
    if (found == NULL)
        return NULL;
    info = &gTileInfo[found->tileIndex];
    return (addr - found->texels < (uintptr_t)info->dimx * info->dimy / 2) ? found : NULL;
}

static bool own_palette(const TileInfo *info, const u16 *palette)
{
    const u8 *own = info->ramaddr;
    s32 i;

    for (i = 0; i < TILE_PALETTE_COLOURS; i++)
        if (palette[i] != image_tile_colour(own, i))
            return false;
    return true;
}

static u8 *crop(const u8 *pixels, s32 width, s32 left, s32 top, s32 cropWidth, s32 cropHeight)
{
    u8 *out = (u8 *)malloc((size_t)cropWidth * cropHeight * IMAGE_RGBA32_BYTES);
    s32 y;

    for (y = 0; (out != NULL) && (y < cropHeight); y++)
        memcpy(out + ((size_t)y * cropWidth * IMAGE_RGBA32_BYTES),
               pixels + ((((size_t)(top + y) * width) + left) * IMAGE_RGBA32_BYTES),
               (size_t)cropWidth * IMAGE_RGBA32_BYTES);
    return out;
}

/* Bilinear filtering mixes in transparent texels. Extend nearby colours without changing alpha. */
void textures_bleed_transparent(u8 *pixels, s32 width, s32 height)
{
    /* Leave a transparent border around the mask so all eight neighbours
       can be tested together, even on an edge or a one-pixel image. */
    const s32 stride = width + 2;
    u8 *reached;
    s32 pass, x, y, dx, dy, count, sum[3];
    u8 *pixel;

    for (x = 0; x < width * height; x++)
        if (!pixels[x * IMAGE_RGBA32_BYTES + IMAGE_RGBA32_ALPHA])
            break;
    if (x == width * height)
        return;

    reached = calloc((size_t)stride, height + 2);
    if (!reached)
        return;
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++)
            reached[(y + 1) * stride + x + 1] = pixels[(y * width + x) * IMAGE_RGBA32_BYTES + IMAGE_RGBA32_ALPHA] != 0;
    for (pass = FIRST_BLEED_PASS; pass < FIRST_BLEED_PASS + BLEED_TEXELS; pass++)
        for (y = 0; y < height; y++)
            for (x = 0; x < width; x++)
            {
                u8 *p = reached + (y + 1) * stride + x + 1;

                if (*p || !(p[-stride - 1] | p[-stride] | p[-stride + 1] | p[-1] | p[1] |
                            p[stride - 1] | p[stride] | p[stride + 1]))
                    continue;
                count = sum[0] = sum[1] = sum[2] = 0;
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++)
                    {
                        if (!p[dy * stride + dx] || p[dy * stride + dx] >= pass)
                            continue;
                        pixel = pixels + ((((y + dy) * width) + x + dx) * IMAGE_RGBA32_BYTES);
                        sum[0] += pixel[0];
                        sum[1] += pixel[1];
                        sum[2] += pixel[2];
                        count++;
                    }
                if (count == 0)
                    continue;
                pixel = pixels + (((y * width) + x) * IMAGE_RGBA32_BYTES);
                pixel[0] = (u8)(sum[0] / count);
                pixel[1] = (u8)(sum[1] / count);
                pixel[2] = (u8)(sum[2] / count);
                *p = (u8)pass;
            }
    free(reached);
}

bool textures_replace_ci4(const uint8_t *texels, const uint16_t *palette, uint32_t width, uint32_t height,
                          uint32_t maxSize, bool (*upload)(const uint8_t *, uint32_t, uint32_t))
{
    const Entry *entry;
    const TileInfo *info;
    char path[PATH_LENGTH];
    DecodedTile *decoded;
    s32 offset, stride, left, top, pack, packCount;

    if (!configUseReplacements || (texels == NULL))
        return false;
    packCount = packs_tile_count();
    if (!packCount)
        return false;
    if (!sIndexed)
        index_tiles();
    entry = entry_at((uintptr_t)texels);
    if ((entry == NULL) || sUnavailable[entry->tileIndex])
        return false;

    info = &gTileInfo[entry->tileIndex];
    if (!own_palette(info, palette))
        return false;

    offset = (s32)((uintptr_t)texels - entry->texels);
    stride = info->dimx / 2;
    top = offset / stride;
    left = (offset % stride) * 2;
    if ((left + width > info->dimx) || (top + height > info->dimy))
        return false;

    decoded = &sDecoded[entry->tileIndex];
    for (pack = decoded->pixels ? decoded->pack : 0; pack < packCount; pack++)
    {
        uint32_t w, h;

        if (decoded->pixels == NULL)
        {
            snprintf(path, sizeof(path), "%s" FOLDER "/" TILE_FILENAME, packs_tile_root(pack), info->tile);
            decoded->pixels = read_tile(entry->tileIndex, pack, path, &decoded->width, &decoded->height);
            if (decoded->pixels == NULL)
                continue;
            if (decoded->pack != pack)
            {
                free(decoded->duketalk.items);
                decoded->duketalk = (PropChoices){ 0 };
                decoded->checkedDukeTalk = false;
                decoded->pack = pack;
            }
        }

        w = (width * decoded->width) / info->dimx;
        h = (height * decoded->height) / info->dimy;
        if (w && h && (w <= maxSize) && (h <= maxSize))
        {
            s32 firstRow = (top * decoded->height) / info->dimy;
            bool uploaded;

            if (w == decoded->width)
                uploaded = upload(decoded->pixels + ((size_t)firstRow * w * IMAGE_RGBA32_BYTES), w, h);
            else
            {
                u8 *pixels =
                    crop(decoded->pixels, decoded->width, (left * decoded->width) / info->dimx, firstRow, w, h);

                uploaded = (pixels != NULL) && upload(pixels, w, h);
                free(pixels);
            }
            if (uploaded)
                return true;
        }
        fprintf(stderr, "%s" FOLDER "/" TILE_FILENAME ": unusable texture, trying next pack\n", packs_tile_root(pack),
                info->tile);
        free(decoded->pixels);
        decoded->pixels = NULL;
    }
    sUnavailable[entry->tileIndex] = true;
    return false;
}

/* Use can precede the first draw. Only probe images if a companion exists,
   and never borrow a line from underneath a higher priority picture. */
static PropChoices read_duketalk(DecodedTile *decoded, s32 tile)
{
    char path[PATH_LENGTH], folder[PATH_LENGTH];
    s32 pack, count = packs_tile_count();

    if (!decoded->pixels)
    {
        for (pack = 0; pack < count; pack++)
        {
            snprintf(path, sizeof(path), "%s" FOLDER "/tile_%04d.json", packs_tile_root(pack), tile);
            if (file_is_asset(path))
                break;
        }
        if (pack == count)
            return (PropChoices){ 0 };
        for (pack = 0; pack < count; pack++)
        {
            snprintf(path, sizeof(path), "%s" FOLDER "/" TILE_FILENAME, packs_tile_root(pack), tile);
            if (imagefile_probe(path))
                break;
        }
        if (pack == count)
            return (PropChoices){ 0 };
        decoded->pack = pack;
    }
    snprintf(folder, sizeof(folder), "%s" FOLDER, packs_tile_root(decoded->pack));
    snprintf(path, sizeof(path), "%s/tile_%04d.json", folder, tile);
    if (!file_is_asset(path))
        return (PropChoices){ 0 };
    return model_tile_duketalk(folder, path);
}

const PropChoices *textures_duketalk(s32 tile)
{
    s32 index;
    DecodedTile *decoded;

    if (!configUseReplacements || !packs_tile_count() || (tile <= 0) || (tile >= MAXTILES))
        return NULL;
    index = getTileId(tile);
    if ((index >= TILENUM) || (gTileInfo[index].tile != tile) ||
        (gTileInfo[index].flags & TILE_SHARES_PALETTE) || sUnavailable[index])
        return NULL;
    decoded = &sDecoded[index];
    if (!decoded->checkedDukeTalk)
    {
        decoded->duketalk = read_duketalk(decoded, tile);
        decoded->checkedDukeTalk = true;
    }
    return decoded->duketalk.count ? &decoded->duketalk : NULL;
}

const char *textures_cached_pack(int tile)
{
    s32 i;

    for (i = 0; i < TILENUM; i++)
        if ((sDecoded[i].pixels != NULL) && (gTileInfo[i].tile == tile))
            return packs_tile_name(sDecoded[i].pack);
    return NULL;
}

void textures_frame(void)
{
    s32 i;
    bool original = !configUseReplacements;

    if (packs_refresh_images())
        memset(sUnavailable, 0, sizeof(sUnavailable));
    else if (original == sOriginalTiles)
        return;
    stop_reads();
    sOriginalTiles = original;
    for (i = 0; i < TILENUM; i++)
    {
        free(sDecoded[i].pixels);
        free(sDecoded[i].duketalk.items);
        sDecoded[i] = (DecodedTile){ 0 };
    }
    gfx_texture_cache_clear();
}

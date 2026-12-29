#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WUFFS_IMPLEMENTATION
#define WUFFS_CONFIG__STATIC_FUNCTIONS
#define WUFFS_CONFIG__MODULES
#define WUFFS_CONFIG__MODULE__ADLER32
#define WUFFS_CONFIG__MODULE__BASE
#define WUFFS_CONFIG__MODULE__CRC32
#define WUFFS_CONFIG__MODULE__DEFLATE
#define WUFFS_CONFIG__MODULE__JPEG
#define WUFFS_CONFIG__MODULE__PNG
#define WUFFS_CONFIG__MODULE__VP8
#define WUFFS_CONFIG__MODULE__WEBP
#define WUFFS_CONFIG__MODULE__ZLIB
#include "../libs/wuffs/wuffs-v0.4.c"

#include "file.h"
#include "image.h"
#include "imagefile.h"

/* Keep the Wuffs implementation in one translation unit. Its PNG decoder
   already includes the IEEE CRC-32 tables used to verify the ROM. */
bool file_matches_crc32(unsigned char *data, size_t size, unsigned int expected)
{
    wuffs_crc32__ieee_hasher crc;
    wuffs_base__status status = wuffs_crc32__ieee_hasher__initialize(&crc, sizeof(crc), WUFFS_VERSION, 0);

    return wuffs_base__status__is_ok(&status) &&
           (wuffs_crc32__ieee_hasher__update_u32(&crc, wuffs_base__make_slice_u8(data, size)) == expected);
}

bool file_inflate(unsigned char *data, size_t size, unsigned char *output, size_t capacity)
{
    wuffs_deflate__decoder *decoder = wuffs_deflate__decoder__alloc();
    if (!decoder)
        return false;
    uint8_t work[WUFFS_DEFLATE__DECODER_WORKBUF_LEN_MAX_INCL_WORST_CASE];
    wuffs_base__io_buffer in = wuffs_base__ptr_u8__reader(data, size, true);
    wuffs_base__io_buffer out = wuffs_base__ptr_u8__writer(output, capacity);
    wuffs_base__status status = wuffs_deflate__decoder__transform_io(decoder, &out, &in,
                                                                    wuffs_base__make_slice_u8(work, sizeof(work)));
    free(decoder);
    return wuffs_base__status__is_ok(&status) && out.meta.wi == capacity && in.meta.ri == size;
}

static wuffs_base__image_decoder *decoder_for(const u8 *data, size_t size)
{
    static const u8 png[] = { 0x89, 'P', 'N', 'G' };
    static const u8 jpeg[] = { 0xFF, 0xD8, 0xFF };

    if ((size >= sizeof(png)) && (memcmp(data, png, sizeof(png)) == 0))
        return wuffs_png__decoder__alloc_as__wuffs_base__image_decoder();
    if ((size >= sizeof(jpeg)) && (memcmp(data, jpeg, sizeof(jpeg)) == 0))
        return wuffs_jpeg__decoder__alloc_as__wuffs_base__image_decoder();
    return wuffs_webp__decoder__alloc_as__wuffs_base__image_decoder();
}

u8 *imagefile_load(const char *path, s32 *width, s32 *height)
{
    bool missing;
    size_t size;
    u8 *pixels, *data;

    if ((strncmp(path, "packs/", 6) == 0) && !file_is_asset(path))
        return NULL;
    data = file_read_limited(path, &size, &missing, 64 * 1024 * 1024);
    if (missing)
        return NULL;

    pixels = (data != NULL && size != 0) ? imagefile_decode(data, size, width, height) : NULL;
    if (pixels == NULL)
        fprintf(stderr, "%s: cannot read image\n", path);
    free(data);
    return pixels;
}

bool imagefile_probe(const char *path)
{
    s32 width, height;
    u8 *pixels = imagefile_load(path, &width, &height);

    if (pixels == NULL)
        return false;
    free(pixels);
    return true;
}

u8 *imagefile_decode(const u8 *data, size_t size, s32 *width, s32 *height)
{
    return imagefile_decode_limited(data, size, (size_t)-1, width, height);
}

u8 *imagefile_decode_limited(const u8 *data, size_t size, size_t maxPixels, s32 *width, s32 *height)
{
    wuffs_base__image_decoder *decoder = decoder_for(data, size);
    wuffs_base__io_buffer source = wuffs_base__ptr_u8__reader((u8 *)data, size, true);
    wuffs_base__image_config config;
    wuffs_base__pixel_buffer target;
    wuffs_base__status status;
    u8 *pixels = NULL;
    u8 *work = NULL;
    size_t workSize;

    if (decoder == NULL)
        return NULL;

    status = wuffs_base__image_decoder__decode_image_config(decoder, &config, &source);
    if (!wuffs_base__status__is_ok(&status))
        goto done;
    *width = (s32)wuffs_base__pixel_config__width(&config.pixcfg);
    *height = (s32)wuffs_base__pixel_config__height(&config.pixcfg);
    /* Consumers index RGBA bytes with signed offsets, even for images they downsample before drawing. */
    if ((*width <= 0) || (*height <= 0) || (*width > 8192) || (*height > 8192) ||
        (*width > (32 * 1024 * 1024) / *height) || ((size_t)*width > maxPixels / *height))
        goto done;
    wuffs_base__pixel_config__set(&config.pixcfg, WUFFS_BASE__PIXEL_FORMAT__RGBA_NONPREMUL,
                                  WUFFS_BASE__PIXEL_SUBSAMPLING__NONE, *width, *height);

    workSize = (size_t)wuffs_base__image_decoder__workbuf_len(decoder).max_incl;
    /* malloc(0) may return NULL */
    work = (u8 *)malloc(workSize + 1);
    pixels = (u8 *)malloc((size_t)*width * *height * IMAGE_RGBA32_BYTES);
    if ((work == NULL) || (pixels == NULL))
        goto failed;
    status = wuffs_base__pixel_buffer__set_from_slice(
        &target, &config.pixcfg, wuffs_base__make_slice_u8(pixels, (size_t)*width * *height * IMAGE_RGBA32_BYTES));
    if (wuffs_base__status__is_ok(&status))
        status = wuffs_base__image_decoder__decode_frame(decoder, &target, &source, WUFFS_BASE__PIXEL_BLEND__SRC,
                                                         wuffs_base__make_slice_u8(work, workSize), NULL);
    if (wuffs_base__status__is_ok(&status))
        goto done;
failed:
    free(pixels);
    pixels = NULL;
done:
    free(work);
    free(decoder);
    return pixels;
}

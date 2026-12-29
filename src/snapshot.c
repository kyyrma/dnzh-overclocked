#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__)
#include <limits.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <unistd.h>
#include <SDL.h>
#elif defined(__linux__)
#include <sys/personality.h>
#include <unistd.h>
#include <SDL.h>
#endif

#include "common.h"

#include "audio/playback.h"
#include "gamenames.h"
#include "snapshot.h"

#define FILE_MAGIC   0x51535A45
#define REGION_COUNT 3
#define CACHE_REGION 2

typedef struct {
    u8 *start;
    u8 *end;
} Region;

struct Snapshot {
    Region regions[REGION_COUNT];
    u8 data[];
};

/* a raw dump of the sections named in snapshot_sections.h and of the cache arena, which holds pointers,
   so only the same build loaded at the same image base reads it back */
typedef struct {
    u32 magic;
    u32 build;
    u64 base;
    u64 sizes[REGION_COUNT];
} Header;

#if defined(_MSC_VER)

#define PE_HEADER_OFFSET    0x3C
#define PE_TIMESTAMP_OFFSET 8

extern u8 __ImageBase[];

#pragma data_seg(".gdata$a")
static u8 sDataStart = 1;
#pragma data_seg(".gdata$z")
static u8 sDataEnd = 1;
#pragma data_seg()
#pragma bss_seg(".gbss$a")
static u8 sBssStart;
#pragma bss_seg(".gbss$z")
static u8 sBssEnd;
#pragma bss_seg()

#define DATA_START (&sDataStart)
#define DATA_END   (&sDataEnd)
#define BSS_START  (&sBssStart)
#define BSS_END    (&sBssEnd)

static u32 build_id(void)
{
    s32 peHeader;
    u32 linkTime;

    memcpy(&peHeader, &__ImageBase[PE_HEADER_OFFSET], sizeof(peHeader));
    memcpy(&linkTime, &__ImageBase[peHeader + PE_TIMESTAMP_OFFSET], sizeof(linkTime));
    return linkTime;
}

void snapshot_disable_aslr(char *argv[])
{
}

#elif SNAPSHOT_SUPPORTED

#define ASLR_ENV "DNZH_ASLR_OFF_TRIED"

static u32 sBuildId;
static bool sBuildIdComputed;

#ifdef __APPLE__

/* private flag from Apple's spawn_private.h, absent from the public SDK */
#ifndef _POSIX_SPAWN_DISABLE_ASLR
#define _POSIX_SPAWN_DISABLE_ASLR 0x0100
#endif

extern char **environ;
extern u8 sDataStart __asm("section$start$__DATA$gdata");
extern u8 sDataEnd __asm("section$end$__DATA$gdata");
extern u8 sBssStart __asm("section$start$__DATA$gbss");
extern u8 sBssEnd __asm("section$end$__DATA$gbss");

#define DATA_START (&sDataStart)
#define DATA_END   (&sDataEnd)
#define BSS_START  (&sBssStart)
#define BSS_END    (&sBssEnd)

static bool own_path(char *path, size_t size)
{
    uint32_t length = (uint32_t)size;

    return _NSGetExecutablePath(path, &length) == 0;
}

void snapshot_disable_aslr(char *argv[])
{
    char path[PATH_MAX];
    posix_spawnattr_t attributes;

    if ((_dyld_get_image_vmaddr_slide(0) == 0) || (getenv(ASLR_ENV) != NULL) || !own_path(path, sizeof(path)))
        return;

    /* tried once, so a refused re-exec leaves the game running with saves that load only in this run */
    setenv(ASLR_ENV, "1", 1);
    if (posix_spawnattr_init(&attributes) != 0)
        return;
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETEXEC | _POSIX_SPAWN_DISABLE_ASLR);
    posix_spawn(NULL, path, NULL, &attributes, argv, environ);
    posix_spawnattr_destroy(&attributes);
}

#else

/* weak, so a build made without the gdata and gbss sections still links and only cannot save */
extern u8 __start_gdata[] __attribute__((weak));
extern u8 __stop_gdata[] __attribute__((weak));
extern u8 __start_gbss[] __attribute__((weak));
extern u8 __stop_gbss[] __attribute__((weak));

#define DATA_START __start_gdata
#define DATA_END   __stop_gdata
#define BSS_START  __start_gbss
#define BSS_END    __stop_gbss
#define SELF_PATH  "/proc/self/exe"

static bool own_path(char *path, size_t size)
{
    snprintf(path, size, "%s", SELF_PATH);
    return true;
}

void snapshot_disable_aslr(char *argv[])
{
    int persona = personality(0xFFFFFFFF);

    if ((persona == -1) || ((persona & ADDR_NO_RANDOMIZE) != 0) || (getenv(ASLR_ENV) != NULL))
        return;

    setenv(ASLR_ENV, "1", 1);
    if (personality(persona | ADDR_NO_RANDOMIZE) != -1)
        execv(SELF_PATH, argv);
}

#endif

/* Reserve 0 for failure to read the executable, even if the inverted CRC-32 is 0. */
static u32 build_id(void)
{
    char path[4096];
    u8 bytes[4096];
    u32 crc = 0;
    size_t count;
    FILE *file;

    if (sBuildIdComputed)
        return sBuildId;
    sBuildIdComputed = true;
    file = own_path(path, sizeof(path)) ? fopen(path, "rb") : NULL;
    if (file == NULL)
        return 0;

    while ((count = fread(bytes, 1, sizeof(bytes), file)) > 0)
        crc = SDL_crc32(crc, bytes, count);
    if (ferror(file))
    {
        fclose(file);
        return 0;
    }
    if (fclose(file) != 0)
        return 0;
    sBuildId = (crc == 0xFFFFFFFF) ? 1 : ~crc;
    return sBuildId;
}

#else

#define DATA_START ((u8 *)NULL)
#define DATA_END   ((u8 *)NULL)
#define BSS_START  ((u8 *)NULL)
#define BSS_END    ((u8 *)NULL)

static u32 build_id(void)
{
    return 0;
}

void snapshot_disable_aslr(char *argv[])
{
}

#endif

static bool current_layout(Region *regions, Header *header)
{
    s32 i;

    regions[0] = (Region){ DATA_START, DATA_END };
    regions[1] = (Region){ BSS_START, BSS_END };
    regions[CACHE_REGION] = (Region){ gCacheMemStart, gCacheMemEnd };

    memset(header, 0, sizeof(*header));
    header->magic = FILE_MAGIC;
    header->build = build_id();
    header->base = (u64)(uintptr_t)regions[0].start;
    for (i = 0; i < REGION_COUNT; i++)
    {
        if ((regions[i].start == NULL) || (regions[i].end <= regions[i].start))
            return false;
        header->sizes[i] = regions[i].end - regions[i].start;
    }
    return header->build != 0;
}

static bool all_zero(const u8 *block, size_t size)
{
    static const u8 zeros[SNAPSHOT_BLOCK_SIZE];

    return memcmp(block, zeros, size) == 0;
}

bool snapshot_write(FILE *file)
{
    Region regions[REGION_COUNT];
    Header header;
    size_t capacity = 0, bytes;
    u8 *payload, *next;
    bool ok;
    s32 i;

    if (!current_layout(regions, &header) || (fwrite(&header, sizeof(header), 1, file) != 1))
        return false;

    /* Allow one marker per block. Keep disk I/O outside the mixer's lock. */
    for (i = 0; i < REGION_COUNT; i++)
    {
        size_t size = regions[i].end - regions[i].start;
        size_t markers = 1 + (size - 1) / SNAPSHOT_BLOCK_SIZE;

        if ((size > SIZE_MAX - capacity) || (markers > SIZE_MAX - capacity - size))
            return false;
        capacity += size + markers;
    }
    payload = (u8 *)malloc(capacity);
    if (payload == NULL)
        return false;
    next = payload;
    playback_lock();
    for (i = 0; i < REGION_COUNT; i++)
    {
        const u8 *block = regions[i].start;

        while (block < regions[i].end)
        {
            size_t size = MIN(SNAPSHOT_BLOCK_SIZE, regions[i].end - block);
            bool untouched = (i == CACHE_REGION) && !gSnapshotCacheUsed[(block - regions[i].start) / SNAPSHOT_BLOCK_SIZE];
            u8 used = !untouched && !all_zero(block, size);

            *next++ = used;
            if (used)
            {
                memcpy(next, block, size);
                next += size;
            }
            block += size;
        }
    }
    playback_unlock();

    bytes = next - payload;
    ok = (fwrite(payload, 1, bytes, file) == bytes) && !ferror(file);
    free(payload);
    return ok;
}

static bool read_header(FILE *file, Region *regions)
{
    Header header, saved;

    return current_layout(regions, &header) && (fread(&saved, sizeof(saved), 1, file) == 1) &&
           (memcmp(&saved, &header, sizeof(header)) == 0);
}

bool snapshot_matches(FILE *file)
{
    Region regions[REGION_COUNT];
    long at = ftell(file);
    bool same;

    if (at < 0)
        return false;
    same = read_header(file, regions);
    return (fseek(file, at, SEEK_SET) == 0) && same;
}

Snapshot *snapshot_read(FILE *file)
{
    Region regions[REGION_COUNT];
    Snapshot *snapshot;
    size_t bytes = sizeof(Snapshot);
    u8 *block;
    s32 i;

    if (!read_header(file, regions))
        return NULL;
    for (i = 0; i < REGION_COUNT; i++)
    {
        size_t size = regions[i].end - regions[i].start;

        if (size > SIZE_MAX - bytes)
            return NULL;
        bytes += size;
    }

    /* Omitted blocks stay zero. Only the running game's layout determines the allocation. */
    snapshot = (Snapshot *)calloc(1, bytes);
    if (snapshot == NULL)
        return NULL;
    memcpy(snapshot->regions, regions, sizeof(regions));
    block = snapshot->data;
    for (i = 0; i < REGION_COUNT; i++)
    {
        size_t left = regions[i].end - regions[i].start;

        while (left > 0)
        {
            size_t size = MIN(SNAPSHOT_BLOCK_SIZE, left);
            u8 used;

            if ((fread(&used, 1, 1, file) != 1) || (used > 1) || (used && (fread(block, 1, size, file) != size)))
            {
                free(snapshot);
                return NULL;
            }
            block += size;
            left -= size;
        }
    }
    if ((fgetc(file) != EOF) || ferror(file))
    {
        free(snapshot);
        return NULL;
    }
    return snapshot;
}

void snapshot_restore(const Snapshot *snapshot)
{
    const u8 *data = snapshot->data;
    u8 before[sizeof(gSnapshotCacheUsed)];
    s32 i;

    /* The game sections restore the allocation map before the arena. A
       block never handed out on either timeline is already entirely zero.
       Copy the union to clear stale bytes and to restore live zero blocks. */
    memcpy(before, gSnapshotCacheUsed, sizeof(before));
    for (i = 0; i < REGION_COUNT; i++)
    {
        const Region *region = &snapshot->regions[i];
        size_t size = region->end - region->start;

        if (i == CACHE_REGION && size == CACHE_ARENA_SIZE)
        {
            for (size_t j = 0; j < sizeof(before); j++)
                if (before[j] || gSnapshotCacheUsed[j])
                {
                    size_t offset = j * SNAPSHOT_BLOCK_SIZE;

                    memcpy(region->start + offset, data + offset, SNAPSHOT_BLOCK_SIZE);
                }
        }
        else
            memcpy(region->start, data, size);
        data += size;
    }
}

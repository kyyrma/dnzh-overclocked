#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <SDL.h>

#include "file.h"
#include "rom.h"

#define LAYOUT_COUNT      (sizeof(sLayout) / sizeof(sLayout[0]))

typedef struct {
    uint32_t offset;
    uint32_t size;
} RomEntry;

static const RomEntry sLayout[] = {
#include "rom_layout_us.h"
};
/* CRC-32 of the whole big-endian image, so the offsets in the layout table can be trusted */
static const uint32_t sRomCrc32 = 0x9A3258D7;

static uint8_t *sRom;
static size_t sEntry;

static void to_big_endian(uint8_t *rom)
{
    static const uint8_t v64[4] = { 0x37, 0x80, 0x40, 0x12 };
    static const uint8_t n64[4] = { 0x40, 0x12, 0x37, 0x80 };
    bool swap2 = (memcmp(rom, v64, 4) == 0);
    bool swap4 = (memcmp(rom, n64, 4) == 0);
    size_t i;

    if (!swap2 && !swap4)
        return;
    for (i = 0; i < ROM_SIZE; i += 4)
    {
        uint32_t word;

        memcpy(&word, &rom[i], 4);
        word = swap4 ? SDL_Swap32(word) : (((word & 0x00FF00FF) << 8) | ((word >> 8) & 0x00FF00FF));
        memcpy(&rom[i], &word, 4);
    }
}

bool rom_extension(const char *name)
{
    const char *ext = strrchr(name, '.');

    return (ext != NULL) &&
           (SDL_strcasecmp(ext, ".z64") == 0 || SDL_strcasecmp(ext, ".n64") == 0 ||
            SDL_strcasecmp(ext, ".v64") == 0 || SDL_strcasecmp(ext, ".rom") == 0);
}

RomStatus rom_import(const char *path)
{
    bool missing;
    size_t size;
    uint8_t *rom = file_read_limited(path, &size, &missing, ROM_SIZE);
    if (!rom)
        return ROM_UNREADABLE;
    if (size != ROM_SIZE)
    {
        free(rom);
        return ROM_INCOMPLETE;
    }
    to_big_endian(rom);
    if (!file_matches_crc32(rom, ROM_SIZE, sRomCrc32))
    {
        bool wrong = rom[0] == 0x80 && rom[1] == 0x37 && rom[2] == 0x12 && rom[3] == 0x40 &&
                     (rom[0x3e] != 'E' || memcmp(rom + 0x20, "DUKE", 4) != 0);
        free(rom);
        return wrong ? ROM_WRONG : ROM_INVALID;
    }

    rom_free();
    sRom = rom;
    return ROM_OK;
}

bool rom_write(const char *path)
{
    FILE *file = sRom ? file_open(path, "wbx") : NULL;
    if (!file)
        return false;
    bool written = fwrite(sRom, 1, ROM_SIZE, file) == ROM_SIZE;
    return file_close_synced(file) && written;
}

static bool load_if_rom(const char *name, void *context)
{
    return rom_extension(name) && (rom_import(name) == ROM_OK);
}

bool rom_configured(void)
{
    char path[ROM_PATH_LENGTH];
    FILE *file = file_open(ROM_PATH_FILE, "r");
    bool found = false;

    if (file != NULL)
    {
        if (fgets(path, sizeof(path), file) != NULL)
        {
            path[strcspn(path, "\r\n")] = '\0';
            found = rom_import(path) == ROM_OK;
        }
        fclose(file);
    }

    return found;
}

bool rom_find(void)
{
    return rom_configured() || file_find_in_folder(".", load_if_rom, NULL);
}

void rom_free(void)
{
    free(sRom);
    sRom = NULL;
}

void rom_assets_open(void)
{
    if (sRom == NULL)
    {
        printf("rom: assets opened with no ROM loaded\n");
        abort();
    }
    sEntry = 0;
}

uint8_t *rom_next_asset(int32_t *size)
{
    const RomEntry *entry;

    if (sEntry >= LAYOUT_COUNT)
    {
        fprintf(stderr, "rom: asset %zu read out of step\n", sEntry);
        abort();
    }

    entry = &sLayout[sEntry++];
    if (size != NULL)
        *size = (int32_t)entry->size;
    return sRom + entry->offset;
}

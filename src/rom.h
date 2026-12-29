#ifndef ROM_H
#define ROM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROM_PATH_FILE    "rom.txt"
#define ROM_PATH_LENGTH  4096
#define ROM_SIZE         0x2000000
#define ROM_MISSING_TEXT "No valid US ROM found. Run Setup or write the ROM path in " ROM_PATH_FILE "."

typedef enum { ROM_OK, ROM_UNREADABLE, ROM_INCOMPLETE, ROM_WRONG, ROM_INVALID } RomStatus;
RomStatus rom_import(const char *path);
bool rom_configured(void);
bool rom_extension(const char *name);
bool rom_write(const char *path);
bool rom_find(void);
void rom_free(void);

void rom_assets_open(void);
/* Borrow the next layout entry until rom_free. The loader owns any converted data. */
uint8_t *rom_next_asset(int32_t *size);

#ifdef __cplusplus
}
#endif

#endif

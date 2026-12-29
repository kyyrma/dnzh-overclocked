#ifndef SAVEGAME_H
#define SAVEGAME_H

#include <stdbool.h>
#include <stdint.h>
#include "image.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SAVEGAME_FOLDER      "save"
#define SAVEGAME_NAME_LENGTH 40
#define SAVEGAME_FILE_LENGTH 32

typedef enum {
    SAVE_MANUAL,
    SAVE_QUICK,
    SAVE_AUTO,
    SAVE_KIND_COUNT,
} SaveKind;

typedef struct {
    uint32_t magic;
    int32_t kind;
    int32_t map;
    int32_t difficulty;
    int64_t stamp;
    char name[SAVEGAME_NAME_LENGTH];
} SaveHeader;

typedef struct {
    char file[SAVEGAME_FILE_LENGTH];
    SaveHeader header;
    bool loadable;
} SaveEntry;

void savegame_refresh(void);
int savegame_count(void);
/* A refresh can reorder or reallocate the list. Reacquire entries after a refresh or deletion. */
const SaveEntry *savegame_get_entry(int index);
void savegame_default_name(char *name);
void savegame_save(const char *name, const SaveEntry *replaced);
void savegame_load(const SaveEntry *entry);
void savegame_delete(const SaveEntry *entry);
/* The menu shares one preview. Requesting another save's picture frees the previous pixels. */
const Picture *savegame_get_picture(const SaveEntry *entry, bool *changed);
bool savegame_is_playing(void);

void savegame_load_map(void);
void savegame_checkpoint_tick(bool controlled);
void savegame_frame(void);
bool savegame_is_capturing(void);
void savegame_after_draw(void);
void savegame_finish_preview(void);
bool savegame_continue(void);

#ifdef __cplusplus
}
#endif

#endif

#ifndef EXPORT_H
#define EXPORT_H

#include "common.h"

#define EXPORT_REPORT_LENGTH 128

typedef enum {
    EXPORT_PROPS,
    EXPORT_WEAPONS,
    EXPORT_CHARACTERS,
    EXPORT_MODELS,
    EXPORT_TEXTURES,
    EXPORT_SOUNDS,
    EXPORT_MUSIC,
    EXPORT_CHAPTERS,
    EXPORT_LEVELS,
    EXPORT_LIST_COUNT,
} ExportList;

bool export_item(ExportList list, s32 number, char *report, size_t size);
void export_run_if_asked(int argc, char *argv[]);

#endif

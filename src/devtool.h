#ifndef DEVTOOL_H
#define DEVTOOL_H

#include <stdbool.h>
#include <stddef.h>
#include "levels.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DEVTOOL_PLACE_LENGTH 96

extern int gStartMap;
extern MapRoster gStartRoster;

bool devtool_show_help(int argc, char *argv[]);
void devtool_parse_args(int argc, char *argv[]);
void devtool_assign_keyboard(void);
int devtool_exit_status(void);
bool devtool_is_headless(void);
void devtool_describe_place(char *text, size_t size);
int devtool_inspect(char *text, size_t size, bool *model);
void devtool_export_original(int picnum, bool model, char *text, size_t size);
const char *const *devtool_get_demo_plays(int *count);
const char *devtool_get_demo_record(void);
void devtool_load_map(void);
void devtool_tick(void);

#ifdef __cplusplus
}
#endif

#endif

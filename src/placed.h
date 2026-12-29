#ifndef PLACED_H
#define PLACED_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PLACED_LEVELS_LENGTH 160

void placed_describe_levels(int picnum, bool texture, char *text, size_t size);

#ifdef __cplusplus
}
#endif

#endif

#ifndef WINDOW_H
#define WINDOW_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int window_monitor_count(void);
const char *window_monitor_name(int monitor);
void window_monitor_size(int monitor, int *width, int *height);
void window_place(int monitor, bool fullscreen, int width, int height);
void window_drawable_size(int *width, int *height);
/* Frame clock for menu holds and repeat. */
uint32_t window_milliseconds(void);

#ifdef __cplusplus
}
#endif

#endif

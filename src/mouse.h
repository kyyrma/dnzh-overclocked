#ifndef MOUSE_H
#define MOUSE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void mouse_set_capture(bool capture);
void mouse_get_delta(int *dx, int *dy);
void mouse_peek_delta(int *dx, int *dy);
bool mouse_position(float *x, float *y);

#ifdef __cplusplus
}
#endif

#endif

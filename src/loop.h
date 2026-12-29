#ifndef LOOP_H
#define LOOP_H

#ifdef __cplusplus
extern "C" {
#endif

void loop_frame(double seconds);
void loop_draw(void);
void loop_before_swap(void);

#ifdef __cplusplus
}
#endif

#endif

#ifndef PHOTO_H
#define PHOTO_H

#include <stdbool.h>
#include <PR/ultratypes.h>

#ifdef __cplusplus
extern "C" {
#endif

void photo_frame(double seconds);
bool photo_is_watching(void);
bool photo_is_free_camera(void);
bool photo_hides_body(void);
bool photo_is_plain(s16 player);
f32 photo_get_time_scale(void);
f32 photo_get_degrees(void);
void photo_apply_view(void);
void photo_before_draw(void);
void photo_after_draw(void);
void photo_draw(void);
void photo_request_capture(void);
void photo_save_capture(void);

#ifdef __cplusplus
}
#endif

#endif

#ifndef DISPLAY_H
#define DISPLAY_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ASPECT_AUTO,
    ASPECT_4_3,
    ASPECT_16_9,
    ASPECT_21_9,
    ASPECT_COUNT,
};

float display_aspect_ratio(void);
int display_count_window_heights(void);
int display_get_window_height(int index);
void display_apply(void);
/* Readbacks return bottom-up RGB rows or NULL. The caller frees the pixels. */
unsigned char *display_read_pixels(int x, int y, int width, int height);
unsigned char *display_read_frame(int *width, int *height);

#ifdef __cplusplus
}
#endif

#endif

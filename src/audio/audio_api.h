#ifndef AUDIO_API_H
#define AUDIO_API_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

struct AudioAPI {
    bool (*init)(void (*mix)(int16_t *stereo, int frames));
    /* Queue levels are in stereo frames. */
    int (*buffered)(void);
    int (*get_desired_buffered)(void);
    void (*play)(const uint8_t *buf, size_t bytes);
};

#endif

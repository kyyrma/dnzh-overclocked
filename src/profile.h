#ifndef PROFILE_H
#define PROFILE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* clang-format off */
#define PROFILE_PHASES(X) \
    X(EVENTS, "window events and input") \
    X(FEATURES, "port features per frame") \
    X(TICK, "game ticks") \
    X(DRAW, "building display lists") \
    X(RENDER, "running display lists") \
    X(TEXTURES, "importing textures") \
    X(SHADERS, "compiling shaders") \
    X(AUDIO, "audio") \
    X(GRAPHICS_CARD, "waiting for the graphics card") \
    X(PRESENT, "menu and swap")

#define PROFILE_COUNTERS(X) \
    X(TICKS, "ticks taken") \
    X(DRAW_CALLS, "draw calls") \
    X(TRIANGLES, "triangles") \
    X(TEXTURE_IMPORTS, "texture imports") \
    X(SHADER_COMPILES, "shader compiles")
/* clang-format on */

#define PROFILE_NAME(name, label) PROFILE_##name,
enum { PROFILE_PHASES(PROFILE_NAME) PROFILE_PHASE_COUNT };
enum { PROFILE_COUNTERS(PROFILE_NAME) PROFILE_COUNTER_COUNT };
#undef PROFILE_NAME

void profile_start(const char *path);
bool profile_finish(void);
bool profile_on(void);
int profile_phase(int phase);
void profile_drain(void);
void profile_count(int counter, int amount);
void profile_frame(void);

#ifdef __cplusplus
}
#endif

#endif

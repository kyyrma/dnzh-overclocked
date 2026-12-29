#ifndef LIGHTS_H
#define LIGHTS_H

/* how many point lights can burn at once, which is also the size of the shader's light arrays */
#define LIGHTS_MAX 12

#ifdef __cplusplus
extern "C" {
#endif

void lights_load_map(void);
void lights_before_tick(void);
void lights_after_tick(void);
void lights_blast(int effect, int x, int y, int z);
void lights_glow_shocked(short sprite, unsigned short *r, unsigned short *g, unsigned short *b);
int lights_has_eyes(const void *texels);
void lights_begin_eyes(short sprite, int limb);
void lights_end_eyes(void);
void lights_enable_world(void);
int lights_get_shown(float place[][4], float colour[][3]);

#ifdef __cplusplus
}
#endif

#endif

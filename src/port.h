#ifndef PORT_H
#define PORT_H

#include "fast3d/gfx_api.h"
#include "configfile.h"

void port_quit(void);
void port_apply_frame_rate(void);
void port_apply_texture_filter(void);
float draw2d_aspect(void);

#define BORDER_SIZE 0
#define ASPECT_RATIO (draw2d_aspect())

#endif

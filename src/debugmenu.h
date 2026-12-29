#ifndef DEBUGMENU_H
#define DEBUGMENU_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

union SDL_Event;

void debugmenu_init(void);
void debugmenu_shutdown(void);
bool debugmenu_process_event(const union SDL_Event *event);
bool debugmenu_is_open(void);
void debugmenu_draw(void);

#ifdef __cplusplus
}
#endif

#endif

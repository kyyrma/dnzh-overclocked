#ifndef VIEWERKIT_H
#define VIEWERKIT_H

#include "common.h"
#include "input.h"
#include "menukit.h"

enum { VIEWER_PAGE = MENUKIT_BUTTONS_MAX };
extern const MenuButton gViewerPage;

void viewerkit_grid_typing(bool enabled);
const char *viewerkit_grid_hint(void);
/* Resolve editing and navigation before the viewer acts on confirmed or declined. */
s32 viewerkit_step_grid(MenuInput *input, MenuPresses pressed, s32 shown, const char *const *labels, s32 count);
void viewerkit_report_export(bool wrote, char *report);

#endif

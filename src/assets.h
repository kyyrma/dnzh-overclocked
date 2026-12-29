#ifndef ASSETS_H
#define ASSETS_H

#include <stdbool.h>
#include "code0/data/modelinfo.h"
#include "gamenames.h"

bool load_assets(void);
ModelInfo **assets_models(s32 *count);
Anim **assets_anims(s32 *count);
const ScreenImage *assets_screen(s32 block, s32 entry);

#endif

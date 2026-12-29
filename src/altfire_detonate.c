#include "common.h"
#include "code0/audio.h"
#include "code0/6ACA0.h"
#include "code0/7A430.h"

#include "coop.h"
#include "gamenames.h"
#include "weapon.h"
#include "altfire_detonate.h"

#define SFX_DETONATOR_CLICK 230

static void press(s16 player, s16 weapon)
{
    detonatePipebombs(player);
}

const AltFire gDetonateAltFire = {
    .press = press,
};

void altfire_detonate_click(s16 player)
{
    if (countPlayerProjectiles(player, WEAPON_PIPEBOMB) > 0)
        playPlayerSfx(player, SFX_DETONATOR_CLICK);
}

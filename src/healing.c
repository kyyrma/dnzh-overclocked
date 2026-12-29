#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/engine.h"
#include "code0/37090.h"
#include "code0/41940.h"
#include "code0/pragmas.h"
#include "code0/tile.h"
#include "code0/code0.h"

#include "gamedefs.h"
#include "gamenames.h"
#include "player_state.h"
#include "use.h"
#include "samples.h"
#include "healing.h"

#define STAY_RADIUS 128 /* Map XY units from where the player used the prop */

typedef struct {
    s32 x, y;
    s16 sprite;
    s32 due;
} PendingHeal;

static PendingHeal sPending[MAXPLAYERS];
static struct {
    s16 spent;
    PropVoice action, result;
} sStations[MAXSPRITES];

bool healing_pending(s16 sprite)
{
    for (s16 player = 0; player < MAXPLAYERS; player++)
        if (sPending[player].sprite == sprite)
            return true;
    return false;
}

static void award(s16 player, s16 sprite, s16 amount)
{
    s32 health = ACTOR_HEALTH(player_actor(player));

    if ((health <= 0) || (health >= PLAYER_MAX_HEALTH(&gPlayer[player])))
        return;
    healPlayer(player, amount);
    samples_stop_prop(sStations[sprite].result);
    sStations[sprite].result = samples_play_prop(use_sound_id(sprite, PROP_SOUND_HEAL), sprite);
}

void healing_use(s16 player, s16 sprite)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    const PropProperties *prop = use_prop(sprite);
    PendingHeal *pending = &sPending[player];

    if (prop->delay && ((pending->sprite >= 0) || healing_pending(sprite)))
        return;
    samples_stop_prop(sStations[sprite].action);
    if (prop->charges && (sStations[sprite].spent >= prop->charges))
    {
        sStations[sprite].action = samples_play_prop(use_sound_id(sprite, PROP_SOUND_EMPTY), sprite);
        return;
    }
    /* Spend the charge at contact, even at full health or if Duke walks away. */
    if (prop->charges)
        sStations[sprite].spent++;
    sStations[sprite].action = samples_play_prop(use_sound_id(sprite, PROP_SOUND_USE), sprite);
    if (!prop->delay)
    {
        award(player, sprite, prop->health);
        return;
    }
    pending->x = body->x;
    pending->y = body->y;
    pending->sprite = sprite;
    pending->due = gGameTicks + prop->delay;
}

void healing_tick(s16 player)
{
    PendingHeal *pending = &sPending[player];
    s16 sprite = pending->sprite;
    const PropProperties *prop;
    const SpriteType *body;

    if (sprite < 0)
        return;
    body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    prop = use_prop(sprite);
    if ((prop->type != PROP_HEAL) || !player_has_actor(player) ||
        (approxDistance2d(body->x, body->y, pending->x, pending->y) > STAY_RADIUS))
    {
        pending->sprite = -1;
        return;
    }
    if (gGameTicks >= pending->due)
    {
        pending->sprite = -1;
        award(player, sprite, prop->health);
    }
}

void healing_forget_sprite(s16 sprite)
{
    samples_stop_prop(sStations[sprite].action);
    samples_stop_prop(sStations[sprite].result);
    memset(&sStations[sprite], 0, sizeof(sStations[sprite]));
    for (s16 player = 0; player < MAXPLAYERS; player++)
        if (sPending[player].sprite == sprite)
            sPending[player].sprite = -1;
}

void healing_load_map(void)
{
    memset(sStations, 0, sizeof(sStations));
    for (s16 player = 0; player < MAXPLAYERS; player++)
        sPending[player] = (PendingHeal){ .sprite = -1 };
}

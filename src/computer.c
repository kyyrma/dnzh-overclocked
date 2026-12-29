#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/audio.h"
#include "code0/debug.h"
#include "code0/A06F0.h"
#include "code0/code0.h"

#include "coop.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "player_state.h"
#include "wheel.h"
#include "computer.h"

#define NEWS_TICKS  (8 * TICKS_PER_SECOND)
#define FADE_TICKS  12
#define PULSE_TICKS TICKS_PER_SECOND
#define PULSE_LOW   0.45f

static u8 sKnown[ARRAY_COUNT(gObjectiveState)];
static s32 sNews[MAXPLAYERS];

void computer_load_map(void)
{
    memset(sKnown, 0, sizeof(sKnown));
    memset(sNews, 0, sizeof(sNews));
}

void computer_frame(void)
{
    s16 player;

    for (player = 0; player < gPlayerCount; player++)
    {
        bool pressed = input_player_pressed(player, ACT_COMPUTER);
        Inventory *items = &gInventory[player];

        if (pressed && player_is_in_campaign_play(player) && !wheel_is_open(player))
        {
            bool open = !INVENTORY_ACTIVE(items)[ITEM_COMPUTER];

            INVENTORY_ACTIVE(items)[ITEM_COMPUTER] = open;
            INVENTORY_CHARGE(items)[ITEM_COMPUTER] = open ? COMPUTER_OPEN_CHARGE : COMPUTER_SHUT_CHARGE;
            if (open)
            {
                gTerminalPage[player] = 0;
                gTerminalFade[player] = 0xFF;
            }
            coop_play_player_sound(player, open ? SOUND_COMPUTER_OPEN : SOUND_COMPUTER_SHUT);
            sNews[player] = 0;
        }
    }
}

void computer_tick(void)
{
    bool news = false;
    s32 slot;
    s16 player;

    for (slot = 1; slot < ARRAY_COUNT(gObjectiveState); slot++)
    {
        u8 state = gObjectiveState[slot];

        if ((state != sKnown[slot]) && ((state == OBJECTIVE_CURRENT) || (state == OBJECTIVE_DONE)))
            news = true;
        sKnown[slot] = state;
    }

    for (player = 0; player < gPlayerCount; player++)
    {
        if (news)
            sNews[player] = NEWS_TICKS;
        else if ((sNews[player] > 0) && player_is_in_campaign_play(player))
            sNews[player]--;
    }
}

bool computer_is_open(s16 player)
{
    return CAMPAIGN && (INVENTORY_ACTIVE(&gInventory[player])[ITEM_COMPUTER] != 0);
}

f32 computer_news_strength(s16 player)
{
    s32 left = sNews[player];
    s32 gone = NEWS_TICKS - left;
    s32 beat;
    f32 strength;

    if ((left <= 0) || !player_is_in_campaign_play(player))
        return 0.0f;

    beat = gone % (PULSE_TICKS * 2);
    if (beat > PULSE_TICKS)
        beat = (PULSE_TICKS * 2) - beat;
    strength = 1.0f - ((1.0f - PULSE_LOW) * beat / PULSE_TICKS);
    if (gone < FADE_TICKS)
        strength *= (f32)gone / FADE_TICKS;
    if (left < FADE_TICKS)
        strength *= (f32)left / FADE_TICKS;
    return strength;
}

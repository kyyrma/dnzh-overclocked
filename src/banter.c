#include "snapshot_sections.h"

#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/code0.h"
#include "names.h"

#include "configfile.h"
#include "coop.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "voiceline.h"
#include "banter.h"

#define REPLY_TIMEOUT_TICKS 60

typedef struct {
    s16 waiting, called;
    bool shortOnly;
} Call;

typedef struct {
    u16 soldier;
    bool isShort, dukeFirst;
    u16 duke[3];
} Pairing;

typedef enum {
    EXCHANGE_NONE,
    EXCHANGE_DUKE_FIRST,
    EXCHANGE_SOLDIER_DUE,
    EXCHANGE_SOLDIER_SAYS,
} Step;

typedef struct {
    Step step;
    s16 player, soldier, called, waited;
    u16 soldierLine, dukeReply;
    musHandle playing;
} Exchange;

static const Call sCalls[] = {
    { 10, 12, true },
    { 11, 12, true },
    { 20, 25 },
    { 21, 25 },
    { ACTOR_STATE_IDLE, ACTOR_STATE_ANSWER_START },
    { 40, 45 },
    { 41, 45 },
};

/* clang-format off */
static const Pairing sPairings[] = {
    { SOUND_SOLDIER_REPORTING,        true,  false, { SOUND_DUKE_LETS_BOOGIE, SOUND_DUKE_SMOKE_EM } },
    { SOUND_SOLDIER_YES_SIR,          true,  true,  { SOUND_DUKE_LETS_BOOGIE } },
    { SOUND_SOLDIER_TOO_QUIET,        false, false, { SOUND_DUKE_SMOKE_EM } },
    { SOUND_SOLDIER_BUG_HUNT,         false, false, { SOUND_DUKE_DONT_LIKE_IT } },
    { SOUND_SOLDIER_WHATEVER_YOU_SAY, true,  true,  { SOUND_DUKE_SHOW_YOU_HOW } },
    { SOUND_SOLDIER_READY_TO_ROCK,    false, false, { SOUND_DUKE_SHOOT_SOMETHING, SOUND_DUKE_GET_THE_LEAD_OUT } },
};
/* clang-format on */

static Exchange sExchange;
static u32 sLastSoldierLine, sLastDukeLine;

static const Call *call_from(s16 state)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sCalls); i++)
        if (sCalls[i].waiting == state)
            return &sCalls[i];
    return NULL;
}

static const Pairing *pick_pairing(bool shortOnly)
{
    u16 lines[ARRAY_COUNT(sPairings)];
    s32 count = 0;
    s32 i;
    u16 line;

    for (i = 0; i < ARRAY_COUNT(sPairings); i++)
        if (!shortOnly || sPairings[i].isShort)
            lines[count++] = sPairings[i].soldier;
    line = voiceline_pick(&sLastSoldierLine, lines, count);
    for (i = 0; i < ARRAY_COUNT(sPairings); i++)
        if (sPairings[i].soldier == line)
            return &sPairings[i];
    return NULL;
}

bool banter_use(s16 player, s16 soldier)
{
    const Call *call;
    const Pairing *pairing;
    u16 dukeLine;

    if (!configMoreInteractions || (player < 0))
        return false;
    if (sExchange.step != EXCHANGE_NONE)
        return true;
    call = call_from(SPRITE_STATE(&gpSprite[soldier]));
    if (call == NULL)
        return false;
    pairing = pick_pairing(call->shortOnly);
    if (pairing == NULL)
        return false;

    dukeLine = voiceline_pick(&sLastDukeLine, pairing->duke, ARRAY_COUNT(pairing->duke));
    memset(&sExchange, 0, sizeof(sExchange));
    sExchange.player = player;
    sExchange.soldier = soldier;
    sExchange.called = call->called;
    sExchange.soldierLine = pairing->soldier;
    if (pairing->dukeFirst && (dukeLine != 0))
    {
        sExchange.step = EXCHANGE_DUKE_FIRST;
        sExchange.playing = playPlayerSfx(player, dukeLine);
        return true;
    }
    sExchange.step = EXCHANGE_SOLDIER_DUE;
    sExchange.dukeReply = dukeLine;
    return false;
}

void banter_play_soldier(s16 soldier, u16 picked)
{
    bool paired = (sExchange.step == EXCHANGE_SOLDIER_DUE) && (soldier == sExchange.soldier);
    musHandle playing = playSfx(paired ? sExchange.soldierLine : picked);

    if (paired)
    {
        /* Duke answers when the line ends, even if it failed to start. */
        sExchange.step = (sExchange.dukeReply != 0) ? EXCHANGE_SOLDIER_SAYS : EXCHANGE_NONE;
        sExchange.playing = playing;
    }
}

void banter_tick(s16 player)
{
    Exchange *exchange = &sExchange;
    SpriteType *soldier;
    const Call *call;

    if ((exchange->step == EXCHANGE_NONE) || (player != exchange->player))
        return;
    soldier = &gpSprite[exchange->soldier];
    if ((soldier->statnum != STAT_PROP) || ((soldier->picnum != MARINE) && (soldier->picnum != SERGEANT)))
    {
        exchange->step = EXCHANGE_NONE;
        return;
    }
    switch (exchange->step)
    {
    case EXCHANGE_DUKE_FIRST:
        call = call_from(SPRITE_STATE(soldier));
        if ((call == NULL) || (call->called != exchange->called))
            exchange->step = EXCHANGE_NONE;
        else if (MusHandleAsk(exchange->playing) == 0)
        {
            SPRITE_STATE(soldier) = exchange->called;
            exchange->step = EXCHANGE_SOLDIER_DUE;
        }
        break;
    case EXCHANGE_SOLDIER_DUE:
        if (++exchange->waited > REPLY_TIMEOUT_TICKS)
            exchange->step = EXCHANGE_NONE;
        break;
    case EXCHANGE_SOLDIER_SAYS:
        if (MusHandleAsk(exchange->playing) == 0)
        {
            playPlayerSfx(player, exchange->dukeReply);
            exchange->step = EXCHANGE_NONE;
        }
        break;
    default:
        break;
    }
}

void banter_load_map(void)
{
    sLastSoldierLine = 0;
    sLastDukeLine = 0;
    memset(&sExchange, 0, sizeof(sExchange));
}

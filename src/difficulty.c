#include <stdio.h>

#include "common.h"
#include "configfile.h"
#include "coop.h"
#include "corpse.h"
#include "gamenames.h"
#include "difficulty.h"

typedef struct {
    int incoming, outgoing, movement, ammo;
} Balance;

/* Percentages except for ammo, which is a whole number of pickups. */
static const Balance sOriginal[] = {
    { 25, 200, 100, 1 },
    { 75, 150, 100, 1 },
    { 100, 100, 100, 1 },
};
static const Balance sOverclocked[] = {
    { 50, 150, 100, 1 },
    { 75, 125, 110, 1 },
    { 100, 100, 130, 2 },
};

/* Damn I'm Good shares Hard's tuning and mission limits, but has its own records. */
int difficulty_base(void)
{
    return MIN(gConfig.difficulty, DIFFICULTY_HARD);
}

bool difficulty_enemies_respawn(void)
{
    return CAMPAIGN && (gConfig.difficulty == DIFFICULTY_DAMN);
}

static const Balance *balance_of(int difficulty, bool campaign)
{
    const Balance *table = (campaign && configDifficultyBalance) ? sOverclocked : sOriginal;

    return &table[MIN(difficulty, DIFFICULTY_HARD)];
}

static const Balance *balance(void)
{
    return balance_of(gConfig.difficulty, CAMPAIGN);
}

int difficulty_incoming_percent(void)
{
    return balance()->incoming;
}

int difficulty_outgoing_percent(void)
{
    return balance()->outgoing;
}

int difficulty_movement_percent(void)
{
    return balance()->movement;
}

int difficulty_ammo_multiplier(void)
{
    return difficulty_enemies_respawn() ? balance()->ammo : 1;
}

static DifficultyFact *add_fact(DifficultyFact *fact, const char *name, const char *format, int number)
{
    fact->name = name;
    snprintf(fact->value, sizeof(fact->value), format, number);
    return fact + 1;
}

/* The campaign difficulty menu opens before the game mode is set. */
int difficulty_describe(int difficulty, DifficultyFact facts[DIFFICULTY_FACTS_MAX])
{
    const Balance *b = balance_of(difficulty, true);
    DifficultyFact *fact = facts;

    fact = add_fact(fact, "DAMAGE TAKEN", "%d%%", b->incoming);
    fact = add_fact(fact, "DAMAGE DEALT", "%d%%", b->outgoing);
    fact = add_fact(fact, "ENEMY SPEED", "%d%%", b->movement);
    if (difficulty == DIFFICULTY_DAMN)
    {
        if (b->ammo > 1)
            fact = add_fact(fact, "AMMO PICKUPS", "%d%%", b->ammo * 100);
        fact = add_fact(fact, "ENEMY RESPAWN", "%d s", CORPSE_RETURN_SECONDS);
    }
    return (int)(fact - facts);
}

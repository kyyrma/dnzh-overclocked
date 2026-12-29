#include "common.h"
#include "code0/41940.h"
#include "static/11B300.h"

#include "configfile.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "damage.h"

typedef struct {
    bool *option;
    s16 body;
    s16 attack;
    s16 percent;
} DamageOverride;

static const DamageOverride sOverrides[] = {
    { &configGasNoImmunities, BODY_SPORE_EGGS, ATTACK_GAS, 100 },
    { &configGasNoImmunities, BODY_BROODMOTHER, ATTACK_GAS, 100 },
    { &configGasNoImmunities, BODY_SAVAGE_GRUNT, ATTACK_GAS, 100 },
    { &configGasNoImmunities, BODY_WAR_PIG, ATTACK_GAS, 100 },
    { &configOverclockedFreeze, BODY_CHIMERA, ATTACK_FREEZE, 100 },
    { &configOverclockedFreeze, BODY_PARAPSYCHE, ATTACK_FREEZE, 100 },
    { &configOverclockedFreeze, BODY_SPORE_EGGS, ATTACK_FREEZE, 100 },
    { &configOverclockedFreeze, BODY_BROODMOTHER, ATTACK_FREEZE, 100 },
    { &configOverclockedFreeze, BODY_PIG_COP, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_RIOT_PIG, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_ZOMBIE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_BROODLING, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_CAPITALIST_PIG, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_COWBOY_GRUNT, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_SAVAGE_GRUNT, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_SOLDIER_GRUNT, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_WAR_PIG, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_ROAD_HOG, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_BRAINSTORM, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_BOSS_ZERO, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_CUSTER, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_RIPPER, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_COWBOY_DUKE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_APOCALYPSE_DUKE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_POSH_DUKE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_BATTLEDRESS_DUKE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_EVIL_DUKE, ATTACK_FREEZE, 200 },
    { &configOverclockedFreeze, BODY_XTERMINATOR, ATTACK_FREEZE, 200 },
};

static s16 sOriginal[ARRAY_COUNT(sOverrides)];
static bool sOriginalKept;

void damage_apply(void)
{
    s32 i;

    setDifficultyDamage();
    for (i = 0; i < ARRAY_COUNT(sOverrides); i++)
    {
        const DamageOverride *override = &sOverrides[i];
        s16 *percent = &gDamagePercent[override->body][override->attack];

        if (!sOriginalKept)
            sOriginal[i] = *percent;
        *percent = *override->option ? override->percent : sOriginal[i];
    }
    sOriginalKept = true;
}

#include <stdio.h>
#include <SDL.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "names.h"
#include "code0/37090.h"
#include "code0/main.h"
#include "code0/data/modelinfo.h"

#include "configfile.h"
#include "file.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gfx_ext.h"
#include "lights.h"
#include "limbs.h"
#include "model.h"
#include "packs.h"
#include "pickups.h"
#include "weapon.h"
#include "wounds.h"
#include "replacements.h"

#define ROOT         "models"
#define PATH_LENGTH  1024
#define LABEL_LENGTH 40
#define HELD_FOLDER  "held"
#define ANY_PACK     (-1)

enum {
    FOLDER_WEAPONS,
    FOLDER_PROPS,
    FOLDER_SPECIALS,
    FOLDER_CHARACTERS,
    FOLDER_COUNT
};

/* Keep the optional accessory separate from rigs with a visible joint zero. */
enum { PART_HEADWEAR = SKELETON_LIMBS_MAX, PARTS_MAX };

typedef struct {
    char key[PACK_KEY_LENGTH], label[LABEL_LENGTH];
    char *deferred; /* folder awaiting construction, including entries in inactive packs */
    Model *model, *held, *views[MODEL_VIEW_COUNT], *parts[PARTS_MAX];
    s32 next, folder, slot, packId, priority;
    bool on, remoteOnly;
} Replacement;

static const char *const sSpecialNames[SPECIAL_COUNT] = {
    [SPECIAL_EXPANSION_PAK] = "EXPANSION_PAK",
    [SPECIAL_BLAST] = "BLAST",
};

static const char *const sViewFolders[] = {
    [MODEL_VIEW_FIRST_PERSON] = "first_person",
    [MODEL_VIEW_THIRD_PERSON] = "third_person",
    [MODEL_VIEW_WORLD] = "world",
};

/* Each zero-based asset slot holds the head of a replacement chain.
   Heads and next links store the index in sFound plus one. Zero ends the chain. */
static s32 sWeapons[ARRAY_COUNT(gWeaponModels)], sProps[ARRAY_COUNT(gModelList)], sSpecials[SPECIAL_COUNT],
    sCharacters[ARRAY_COUNT(gModelList)];

static s16 sLivingPicnums[ARRAY_COUNT(gModelList)];

static const struct {
    const char *name, *label;
    s32 first, count, *heads;
    const char *const *slotNames;
} sFolders[FOLDER_COUNT] = {
    [FOLDER_WEAPONS] = { "weapons", "WEAPON SLOT", 0, ARRAY_COUNT(sWeapons), sWeapons, NULL },
    [FOLDER_PROPS] = { "props", "PROP", MODELLIST, ARRAY_COUNT(sProps), sProps, NULL },
    [FOLDER_SPECIALS] = { "specials", "SPECIAL", 0, SPECIAL_COUNT, sSpecials, sSpecialNames },
    [FOLDER_CHARACTERS] = { "characters", "CHARACTER", MODELLIST, ARRAY_COUNT(sCharacters), sCharacters, NULL },
};

static const char *const sLimbFolders[LIMB_COUNT] = {
    "headwear",   "pelvis",          "left_thigh",    "left_shin",  "left_foot",      "right_thigh",
    "right_shin", "right_foot",      "torso",         "head",       "left_upper_arm", "left_forearm",
    "left_hand",  "right_upper_arm", "right_forearm", "right_hand",
};

const char *replacements_part_name(const Skeleton *body, s32 limb, char joint[16])
{
    if (SKELETON_KIND(body) == SKELETON_HUMAN)
        return sLimbFolders[limb];
    snprintf(joint, 16, "joint_%d", limb);
    return joint;
}

static Replacement *sFound;
static s32 sCount, sCapacity;

static s32 slot_named(s32 folder, const char *name)
{
    char *rest;
    long number;
    s32 i;

    if (sFolders[folder].slotNames != NULL)
    {
        for (i = 0; i < sFolders[folder].count; i++)
            if (strcmp(name, sFolders[folder].slotNames[i]) == 0)
                return i;
        return -1;
    }
    if ((name[0] < '0') || (name[0] > '9'))
        return -1;
    number = strtol(name, &rest, 10);
    if ((rest == name) || ((*rest != '\0') && (*rest != '_')) || (number < sFolders[folder].first) ||
        (number >= sFolders[folder].first + sFolders[folder].count))
        return -1;
    return (s32)number - sFolders[folder].first;
}

static void set_name(Replacement *found, const char *pack, const char *name)
{
    s32 folder = found->folder;
    s32 number = sFolders[folder].first + found->slot;
    const char *label = strchr(name, '_');
    char *letter;

    if (sFolders[folder].slotNames != NULL)
    {
        snprintf(found->key, sizeof(found->key), "%s/%s/%s", pack, sFolders[folder].name, name);
        snprintf(found->label, sizeof(found->label), "%s", name);
    }
    else
    {
        snprintf(found->key, sizeof(found->key), "%s/%s/%d", pack, sFolders[folder].name, number);
        if ((label != NULL) && (label[strspn(label, "_ ")] != '\0'))
            snprintf(found->label, sizeof(found->label), "%s", label + 1);
        else
            snprintf(found->label, sizeof(found->label), "%s %d", sFolders[folder].label, number);
    }
    for (letter = found->label; *letter != '\0'; letter++)
        if (*letter == '_')
            *letter = ' ';
    font_to_capitals(found->label);
    found->on = packs_entry_enabled(found->key);
}

static Model *first_model(const Replacement *found)
{
    s32 i;

    if (found->model != NULL)
        return found->model;
    if (found->held != NULL)
        return found->held;
    for (i = 0; i < MODEL_VIEW_COUNT; i++)
        if (found->views[i] != NULL)
            return found->views[i];
    for (i = 0; i < PARTS_MAX; i++)
        if (found->parts[i] != NULL)
            return found->parts[i];
    return NULL;
}

/* Listing stops at the first model file, without decoding it. Loading stores each result in *target
   and returns false even on success so the caller visits the other views or parts. */
static bool load_inside(const char *path, const char *subfolder, Model **target, bool load, bool limb)
{
    char inside[PATH_LENGTH];

    if (subfolder != NULL)
    {
        if (snprintf(inside, sizeof(inside), "%s/%s", path, subfolder) >= PATH_LENGTH)
            return false;
        path = inside;
    }
    if (!load)
        return model_present(path);
    *target = limb ? model_load_limb(path) : model_load(path);
    return false;
}

static bool load_replacement(Replacement *found, const char *path, bool load)
{
    s32 folder = found->folder, i;

    if ((folder == FOLDER_PROPS) &&
        ((gModelList[found->slot] == NULL) || (getSkeleton(MODELLIST + found->slot) != NULL)))
    {
        fprintf(stderr, "%s: expected a prop number from the Model Viewer\n", path);
        return false;
    }

    if (folder == FOLDER_CHARACTERS)
    {
        const Skeleton *body = getSkeleton(MODELLIST + found->slot);
        bool human;
        s32 count;

        if ((body == NULL) || (SKELETON_JOINT_COUNT(body) > SKELETON_LIMBS_MAX))
        {
            fprintf(stderr, "%s: no supported skeleton for this character\n", path);
            return false;
        }
        human = SKELETON_KIND(body) == SKELETON_HUMAN;
        count = human ? LIMB_COUNT : SKELETON_JOINT_COUNT(body);
        for (i = 0; i < count; i++)
        {
            char joint[16];
            s32 part = (human && (i == LIMB_ROOT)) ? PART_HEADWEAR : i;

            if ((part != PART_HEADWEAR) && (limb_model(body, i) == NULL))
                continue;
            if (load_inside(path, replacements_part_name(body, i, joint), &found->parts[part], load,
                            part != PART_HEADWEAR))
                return true;
        }
    }
    else
    {
        if (folder == FOLDER_WEAPONS)
        {
            if (load_inside(path, HELD_FOLDER, &found->held, load, false))
                return true;
            for (i = 0; i < ARRAY_COUNT(sViewFolders); i++)
                if (load_inside(path, sViewFolders[i], &found->views[i], load, false))
                    return true;
        }
        if (load_inside(path, NULL, &found->model, load, false))
            return true;
        if ((folder == FOLDER_WEAPONS) && (found->slot == WEAPON_PIPEBOMB))
        {
            /* Check the remote last so even a deferred preview knows which original to show. */
            found->remoteOnly = first_model(found) == NULL;
            if (load_inside(path, "remote", &found->views[MODEL_VIEW_REMOTE], load, false))
                return true;
        }
    }
    return first_model(found) != NULL;
}

typedef struct {
    const char *pack;
    s32 folder, first;
    char path[PATH_LENGTH];
} Scan;

/* Different targets can have the same artist label, even across categories. */
void replacements_distinguish_label(s32 pack, s32 index)
{
    const PackContent *content = packs_content(pack);
    Replacement *found = &sFound[index];
    char suffix[32];
    s32 i;

    for (i = 0; i < PACK_PICTURES; i++)
        if (packs_has_picture(content, i) && (strcmp(found->label, packs_picture_label(i)) == 0))
            break;
    if (i == PACK_PICTURES)
    {
        for (i = content->first; i < index; i++)
            if (replacements_is_listed(i) && (strcmp(found->label, sFound[i].label) == 0))
                break;
        if (i == index)
            return;
    }
    snprintf(suffix, sizeof(suffix), " %s %d", sFolders[found->folder].label,
             sFolders[found->folder].first + found->slot);
    found->label[sizeof(found->label) - 1 - strlen(suffix)] = '\0';
    strcat(found->label, suffix);
}

typedef struct {
    SDL_atomic_t next;
    s32 end;
} LoadBatch;

/* Workers build independent models. Keep the slots fixed until they join. */
static int SDLCALL load_models(void *context)
{
    LoadBatch *batch = context;
    s32 i;

    while ((i = SDL_AtomicAdd(&batch->next, 1)) < batch->end)
        load_replacement(&sFound[i], sFound[i].deferred, true);
    file_release_listing();
    return 0;
}

static void load_batch(s32 first, s32 end)
{
    SDL_Thread *workers[11];
    LoadBatch batch = { .end = end };
    s32 count = 0;
    s32 limit = MIN(SDL_GetCPUCount() - 1, (end - first) / 8);

    SDL_AtomicSet(&batch.next, first);
    while ((count < limit) && (count < ARRAY_COUNT(workers)))
    {
        workers[count] = SDL_CreateThread(load_models, "models", &batch);
        if (!workers[count])
            break;
        count++;
    }
    load_models(&batch);
    while (count > 0)
        SDL_WaitThread(workers[--count], NULL);
}

/* Register prop sounds serially in the caller's traversal order, after the batch joins. */
static bool finish_model(Replacement *found)
{
    bool loaded = first_model(found) != NULL;

    if (found->deferred == NULL)
        return loaded;
    if (!loaded)
        fprintf(stderr, "%s: no usable model.glb or model.gltf\n", found->deferred);
    else if (found->folder == FOLDER_PROPS)
        model_load_prop_properties(found->model, found->deferred);
    free(found->deferred);
    found->deferred = NULL;
    return loaded;
}

static bool scan_replacement(const char *name, void *context)
{
    Scan *scan = context;
    s32 folder = scan->folder, slot = slot_named(folder, name);
    Replacement found = { .folder = folder, .slot = slot };
    char path[PATH_LENGTH];
    s32 i;

    if ((slot < 0) || !file_is_local_path(name) ||
        (snprintf(path, sizeof(path), "%s/%s", scan->path, name) >= PATH_LENGTH))
    {
        fprintf(stderr, "%s/%s: unknown or invalid replacement name\n", scan->path, name);
        return false;
    }

    if (sCount == sCapacity)
    {
        s32 capacity = sCapacity ? sCapacity * 2 : 64;
        Replacement *grown = realloc(sFound, capacity * sizeof(Replacement));

        if (grown == NULL)
        {
            fprintf(stderr, "%s: out of memory adding replacement\n", path);
            return false;
        }
        sFound = grown;
        sCapacity = capacity;
    }

    for (i = scan->first; i < sCount; i++)
        if ((sFound[i].folder == folder) && (sFound[i].slot == slot))
        {
            fprintf(stderr, "%s: duplicate replacement in this pack, skipped\n", path);
            return false;
        }
    if (!load_replacement(&found, path, false))
    {
        fprintf(stderr, "%s: no usable model.glb or model.gltf\n", path);
        return false;
    }
    found.deferred = malloc(strlen(path) + 1);
    if (found.deferred == NULL)
    {
        fprintf(stderr, "%s: out of memory listing model\n", path);
        return false;
    }
    strcpy(found.deferred, path);
    set_name(&found, scan->pack, name);
    sFound[sCount++] = found;
    return false;
}

void replacements_scan_pack(const char *pack, const char *root, bool enabled)
{
    Scan scan = { .pack = pack, .first = sCount };
    s32 i, kept = sCount;

    for (scan.folder = 0; scan.folder < FOLDER_COUNT; scan.folder++)
    {
        snprintf(scan.path, sizeof(scan.path), "%s" ROOT "/%s", root, sFolders[scan.folder].name);
        file_find_sorted(scan.path, scan_replacement, &scan);
    }
    if (!enabled)
        return;
    load_batch(scan.first, sCount);
    /* Only discovery may drop failed models. The menu retains indices after that. */
    for (i = scan.first; i < sCount; i++)
        if (finish_model(&sFound[i]))
            sFound[kept++] = sFound[i];
    sCount = kept;
}

void replacements_refresh(void)
{
    s32 i, j;

    memset(sWeapons, 0, sizeof(sWeapons));
    memset(sProps, 0, sizeof(sProps));
    memset(sSpecials, 0, sizeof(sSpecials));
    memset(sCharacters, 0, sizeof(sCharacters));
    for (i = 0; i < WOUNDED_CHARACTERS; i++)
        for (j = 0; j < WOUNDED_VERSIONS; j++)
            sLivingPicnums[gWoundedCharacters[i].wounded[j] - MODELLIST] = gWoundedCharacters[i].living;
    for (i = packs_count() - 1; i >= 0; i--)
    {
        const PackContent *pack = packs_content(i);

        if (!packs_enabled(i))
            continue;
        if (pack->count && sFound[pack->first].deferred)
            load_batch(pack->first, pack->first + pack->count);
        for (j = pack->first + pack->count - 1; j >= pack->first; j--)
        {
            Replacement *found = &sFound[j];
            s32 *head = &sFolders[found->folder].heads[found->slot];

            if (!finish_model(found))
                continue;
            found->packId = pack->id;
            found->priority = i;
            found->next = *head;
            *head = j + 1;
        }
    }
    pickups_reset();
}

static const Replacement *next_active(s32 index)
{
    for (; index != 0; index = sFound[index - 1].next)
        if (sFound[index - 1].on)
            return &sFound[index - 1];
    return NULL;
}

static const Replacement *find_active(s32 folder, s32 slot)
{
    if (!configUseReplacements || (slot < 0) || (slot >= sFolders[folder].count))
        return NULL;
    return next_active(sFolders[folder].heads[slot]);
}

/* Wounded characters reuse the living character's models for uninjured limbs. */
static const Replacement *find_part(s32 slot, s32 part, s32 pack)
{
    s32 limb = (part == PART_HEADWEAR) ? LIMB_HEAD : part;
    s16 living = sLivingPicnums[slot];
    const Replacement *own, *shared = NULL;

    if ((pack == ANY_PACK) && !configUseReplacements)
        return NULL;
    own = next_active(sCharacters[slot]);
    while ((own != NULL) && ((own->parts[part] == NULL) || ((pack != ANY_PACK) && (own->packId != pack))))
        own = next_active(own->next);
    if ((living != 0) && (limb_model(getSkeleton(living), limb) == limb_model(getSkeleton(MODELLIST + slot), limb)))
        shared = find_part(living - MODELLIST, part, pack);
    if ((own == NULL) || ((shared != NULL) && (shared->priority < own->priority)))
        return shared;
    return own;
}

const Model *replacements_preview_part(s32 index, s16 limb)
{
    s32 part = (limb == -1) ? PART_HEADWEAR : limb;
    const Replacement *found = &sFound[index];

    if (found->parts[part] == NULL)
        found = find_part(found->slot, part, found->packId);
    return (found != NULL) ? found->parts[part] : NULL;
}

ReplacementTarget replacements_target(s32 index)
{
    const Replacement *found = &sFound[index];
    s32 slot = found->slot;
    ReplacementTarget target = { .picnum = -1 };

    switch (found->folder)
    {
    case FOLDER_WEAPONS:
        target.weapon = true;
        target.model = gWeaponModels[found->remoteOnly ? WEAPON_PIPEBOMB_REMOTE : slot];
        break;
    case FOLDER_PROPS:
        target.picnum = MODELLIST + slot;
        target.model = gModelList[slot];
        break;
    case FOLDER_SPECIALS:
        target.expansionPak = slot == SPECIAL_EXPANSION_PAK;
        break;
    case FOLDER_CHARACTERS:
        target.picnum = MODELLIST + slot;
        break;
    }
    return target;
}

/* The game has already selected the visible joint and substituted armour or equipment.
   A preview shows only its own pack. */
void replacements_draw_limb(s16 picnum, s16 limb, ModelInfo *original, s32 preview, s16 sprite)
{
    const Skeleton *body = getSkeleton(picnum);
    const Replacement *part = NULL, *wear = NULL;
    s32 slot = picnum - MODELLIST;
    s32 pack = (preview >= 0) ? sFound[preview].packId : ANY_PACK;
    u32 damage = (sprite >= 0) ? wounds_damage_mask(sprite) : 0;
    bool glow = false;

    if ((body != NULL) && (limb < SKELETON_LIMBS_MAX) && (limb_model(body, limb) == original))
    {
        part = find_part(slot, limb, pack);
        if ((limb == LIMB_HEAD) && (SKELETON_KIND(body) == SKELETON_HUMAN))
        {
            glow = configGlowingEyes && (sprite >= 0) && lights_has_eyes(sprite);
            wear = find_part(slot, PART_HEADWEAR, pack);
        }
    }
    if (glow)
        gSPExtraGeometryMode(gpDisplayList++, 0, G_GLOW_EXT);
    if ((part == NULL) || !model_draw_limb(part->parts[limb], configVisibleDamage && (damage & (1u << limb))))
        drawModel(original);
    if (glow)
        gSPExtraGeometryMode(gpDisplayList++, G_GLOW_EXT, 0);
    if (wear != NULL)
        model_draw(wear->parts[PART_HEADWEAR], -1, 0.0f);
}

static Model *weapon_view(const Replacement *found, ModelView view)
{
    /* A missing detonator must never fall back to the bomb in the other hand. */
    if ((view == MODEL_VIEW_REMOTE) || (found->views[view] != NULL))
        return found->views[view];
    if ((view != MODEL_VIEW_WORLD) && (found->held != NULL))
        return found->held;
    return found->model;
}

static Model *find_weapon(s32 weapon, ModelView view, const Replacement **source)
{
    const Replacement *found = find_active(FOLDER_WEAPONS, weapon);

    for (; found != NULL; found = next_active(found->next))
    {
        Model *model = weapon_view(found, view);

        if (model != NULL)
        {
            if (source != NULL)
                *source = found;
            return model;
        }
    }
    return NULL;
}

Model *replacements_get_weapon(s32 weapon, ModelView view)
{
    return find_weapon(weapon, view, NULL);
}

static const Replacement *find_prop(s32 picnum)
{
    const Replacement *prop = find_active(FOLDER_PROPS, picnum - MODELLIST);
    const Replacement *fromWeapon = NULL;
    s32 weapon = weapon_from_pickup(picnum);

    if (weapon >= 0)
        find_weapon(weapon, MODEL_VIEW_WORLD, &fromWeapon);
    if ((prop == NULL) || ((fromWeapon != NULL) && (fromWeapon->priority < prop->priority)))
        return fromWeapon;
    return prop;
}

Model *replacements_get_prop(s32 picnum)
{
    const Replacement *found = find_prop(picnum);

    return ((found != NULL) && (found->folder == FOLDER_PROPS)) ? found->model : NULL;
}

Model *replacements_get_special(s32 special)
{
    const Replacement *found = find_active(FOLDER_SPECIALS, special);

    return (found != NULL) ? found->model : NULL;
}

s32 replacements_count(void)
{
    return sCount;
}

const char *replacements_get_label(s32 index)
{
    return sFound[index].label;
}

void replacements_describe_target(s32 index, char *text, size_t size)
{
    const Replacement *found = &sFound[index];
    s32 folder = found->folder;

    if (sFolders[folder].slotNames != NULL)
        snprintf(text, size, "%s", found->label);
    else
        snprintf(text, size, "%s %d", sFolders[folder].label, sFolders[folder].first + found->slot);
}

static s32 overriding_pack(s32 winner, const Replacement *source)
{
    if (source == NULL)
        return winner;
    if ((winner != -1) && (winner != source->packId))
        return REPLACEMENT_MULTIPLE_PACKS;
    return source->packId;
}

const char *replacements_model_pack(s32 picnum, bool character)
{
    s32 slot = picnum - MODELLIST;
    s32 pack = -1;
    s32 i;

    if (character)
    {
        for (i = 0; i < PARTS_MAX; i++)
            pack = overriding_pack(pack, find_part(slot, i, ANY_PACK));
        if (pack == REPLACEMENT_MULTIPLE_PACKS)
            return "MULTIPLE PACKS";
    }
    else
    {
        const Replacement *source = find_prop(picnum);

        if (source)
            pack = source->packId;
    }
    for (i = 0; i < packs_count(); i++)
        if (packs_content(i)->id == pack)
            return packs_name(i);
    return NULL;
}

s32 replacements_overridden_by(s32 index)
{
    const Replacement *found = &sFound[index];
    s32 winner = -1;
    s32 i;

    /* A single surviving view or limb means this model is still in use. */
    if (found->folder == FOLDER_WEAPONS)
    {
        for (i = 0; i < MODEL_VIEW_COUNT; i++)
        {
            const Replacement *source = NULL;

            if (weapon_view(found, i) == NULL)
                continue;
            if (i == MODEL_VIEW_WORLD)
            {
                /* A dedicated pickup also supplies the HUD icon. */
                if (found->slot >= ARRAY_COUNT(gWeaponPickupPicnum))
                    continue;
                source = find_prop(gWeaponPickupPicnum[found->slot]);
            }
            else
                find_weapon(found->slot, i, &source);
            if (source == found)
                return -1;
            winner = overriding_pack(winner, source);
        }
    }
    else if (found->folder == FOLDER_CHARACTERS)
    {
        for (i = 0; i < PARTS_MAX; i++)
        {
            const Replacement *source;

            if (found->parts[i] == NULL)
                continue;
            source = find_part(found->slot, i, ANY_PACK);
            if (source == found)
                return -1;
            winner = overriding_pack(winner, source);
        }
    }
    else
    {
        const Replacement *source = (found->folder == FOLDER_PROPS) ? find_prop(MODELLIST + found->slot)
                                                                    : find_active(found->folder, found->slot);

        if (source != found)
            winner = overriding_pack(winner, source);
    }
    return winner;
}

bool replacements_is_on(s32 index)
{
    return sFound[index].on;
}

bool replacements_is_listed(s32 index)
{
    const Replacement *found = &sFound[index];

    return (found->folder != FOLDER_SPECIALS) || (found->slot != SPECIAL_BLAST);
}

bool replacements_toggle(s32 index)
{
    Replacement *found = &sFound[index];

    found->on = !found->on;
    if (first_model(found) != NULL)
        pickups_reset();
    return packs_set_entry(found->key, found->on);
}

Model *replacements_get_shown_model(s32 index)
{
    return first_model(&sFound[index]);
}

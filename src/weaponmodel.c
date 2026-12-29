#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/37090.h"
#include "code0/graphics.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"

#include "casings.h"
#include "coop.h"
#include "firstperson.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "kick.h"
#include "limbs.h"
#include "model.h"
#include "player_state.h"
#include "pose.h"
#include "replacements.h"
#include "throw.h"
#include "vec3.h"
#include "weapon.h"
#include "weaponmodel.h"

#define CLIP_NAME_LENGTH  64
#define CLIP_IDLE         "idle"
#define CLIP_RELOAD       "reload"
#define CLIP_RELOAD_EARLY "reload_early"
#define CLIP_START        "_start"
#define CLIP_LOOP         "_loop"
#define CLIP_END          "_end"
#define CLIP_SPECIAL_AMMO "_special"
#define CLIP_FLAGS        (WEAPON_FLAG_PAIRED | WEAPON_FLAG_SPECIAL_AMMO)
#define SHOT_GAP_TICKS    4

typedef enum {
    PLAY_ONCE,
    PLAY_LOOPED,
    /* Hold the last frame until the reload timer expires. */
    PLAY_THROUGH_RELOAD,
    PLAY_STARTING,
    PLAY_KEPT_UP,
} PlaybackMode;

enum { HAND_SUFFIX_DUAL_LEFT, HAND_SUFFIX_DUAL, HAND_SUFFIX_NONE };

typedef struct {
    s16 weapon, flags;
    /* the clip in each view's model, or -1 where that model has none */
    s32 clips[MODEL_VIEW_HELD_COUNT];
    /* Clip indices belong to a particular model. The player can switch models mid-clip. */
    const Model *models[MODEL_VIEW_HELD_COUNT];
    PlaybackMode mode;
    /* The longer of the two clips sets the duration in ticks. */
    f32 before, now, ticks;
    bool waits;
    char baseClipName[CLIP_NAME_LENGTH];
    /* ticks since the last shot, while a _start or _loop clip plays */
    s32 sinceShot;
} Playback;

static const char *const sViewNames[MODEL_VIEW_HELD_COUNT] = {
    [MODEL_VIEW_FIRST_PERSON] = "_first_person",
    [MODEL_VIEW_THIRD_PERSON] = "_third_person",
};
static const char *const sHandSuffixes[] = {
    [HAND_SUFFIX_DUAL_LEFT] = "_dual_left",
    [HAND_SUFFIX_DUAL] = "_dual",
    [HAND_SUFFIX_NONE] = "",
};

static Playback sPlaying[MAXPLAYERS][HAND_COUNT];
static Playback sNext[MAXPLAYERS][HAND_COUNT];
static bool sReloadsEarly[MAXPLAYERS];
static s16 sReloadLeft[MAXPLAYERS];

static ModelView view_drawn(void)
{
    return firstperson_is_drawing() ? MODEL_VIEW_FIRST_PERSON : MODEL_VIEW_THIRD_PERSON;
}

static s32 find_clip(const Model *model, const char *animation, bool paired, Hand hand, ModelView view)
{
    char name[CLIP_NAME_LENGTH];
    s32 from = !paired ? HAND_SUFFIX_NONE : (hand == HAND_LEFT) ? HAND_SUFFIX_DUAL_LEFT : HAND_SUFFIX_DUAL;
    s32 clip = -1;
    s32 i;

    for (i = from; (clip < 0) && (i < ARRAY_COUNT(sHandSuffixes)); i++)
    {
        snprintf(name, sizeof(name), "%s%s%s", animation, sHandSuffixes[i], sViewNames[view]);
        clip = model_find_clip(model, name);
        if (clip < 0)
        {
            snprintf(name, sizeof(name), "%s%s", animation, sHandSuffixes[i]);
            clip = model_find_clip(model, name);
        }
    }
    return clip;
}

static bool play(s16 player, Hand hand, s16 weapon, const char *animation, PlaybackMode mode)
{
    Playback played = { .weapon = weapon, .mode = mode, .waits = true };
    s16 flags = gWeaponState[player][weapon][WEAPON_STATE_FLAGS] & CLIP_FLAGS;
    bool paired = (flags & WEAPON_FLAG_PAIRED) != 0;
    bool special = (flags & WEAPON_FLAG_SPECIAL_AMMO) != 0;
    char specialName[CLIP_NAME_LENGTH];
    s32 view;

    played.flags = flags;
    snprintf(specialName, sizeof(specialName), "%s%s", animation, CLIP_SPECIAL_AMMO);
    for (view = 0; view < MODEL_VIEW_HELD_COUNT; view++)
    {
        const Model *model = replacements_get_weapon(weapon, view);

        played.models[view] = model;
        played.clips[view] = special ? find_clip(model, specialName, paired, hand, view) : -1;
        /* A plain Tripbomb clip would replace the Magnavolt mesh with the regular mine. */
        if ((played.clips[view] < 0) && !(special && (weapon == WEAPON_TRIPBOMB)))
            played.clips[view] = find_clip(model, animation, paired, hand, view);
        played.ticks = MAX(played.ticks, model_get_clip_ticks(model, played.clips[view]));
    }
    /* A static idle still tracks the models so a live switch can start an
       animated idle without waiting for the next action. */
    if ((played.ticks <= 0.0f) && (mode != PLAY_LOOPED))
        return false;
    sNext[player][hand] = played;
    return true;
}

static bool play_part(s16 player, Hand hand, s16 weapon, const char *animation, const char *part, PlaybackMode mode)
{
    char name[CLIP_NAME_LENGTH];

    snprintf(name, sizeof(name), "%s%s", animation, part);
    if (!play(player, hand, weapon, name, mode))
        return false;
    snprintf(sNext[player][hand].baseClipName, sizeof(sNext[player][hand].baseClipName), "%s", animation);
    return true;
}

static bool keeps_up(const Playback *playing, s16 weapon)
{
    return ((playing->mode == PLAY_STARTING) || (playing->mode == PLAY_KEPT_UP)) && (playing->weapon == weapon);
}

static void play_idle(s16 player, Hand hand, s16 weapon)
{
    play(player, hand, weapon, CLIP_IDLE, PLAY_LOOPED);
}

static bool needs_idle(s16 player, const Playback *playing)
{
    s32 view;

    /* Changing mine type changes the mesh, even in the middle of a throw. */
    if (playing->flags != (gWeaponState[player][playing->weapon][WEAPON_STATE_FLAGS] & CLIP_FLAGS))
        return (playing->mode == PLAY_LOOPED) || (playing->weapon == WEAPON_TRIPBOMB);
    if (playing->mode != PLAY_LOOPED)
        return false;
    for (view = 0; view < MODEL_VIEW_HELD_COUNT; view++)
        if (playing->models[view] != replacements_get_weapon(playing->weapon, view))
            return true;
    return false;
}

static bool finished(const Playback *playing, s16 reloadLeft)
{
    if (playing->mode == PLAY_THROUGH_RELOAD)
        return reloadLeft == 0;
    return (playing->mode == PLAY_ONCE) && (playing->ticks > 0.0f) && (playing->before >= playing->ticks);
}

static s32 clip_in(const Playback *playing, ModelView view, const Model *model)
{
    return ((model != NULL) && (model == playing->models[view])) ? playing->clips[view] : -1;
}

/* The other view can keep a loop playing while this one is static or absent. */
static f32 loop_length(const Playback *playing, const Model *model, s32 clip)
{
    if ((playing->mode == PLAY_LOOPED) || (playing->mode == PLAY_KEPT_UP))
        return model_get_clip_ticks(model, clip);
    return 0.0f;
}

static s32 clip_shown(s16 player, Hand hand, s16 weapon, ModelView view, const Model *model, f32 *ticks)
{
    const Playback *playing = &sPlaying[player][hand];
    s32 clip = ((playing->weapon == weapon) && (playing->now > 0.0f)) ? clip_in(playing, view, model) : -1;
    f32 length = loop_length(playing, model, clip);

    *ticks = playing->before + ((playing->now - playing->before) * pose_get_blend());
    if (length > 0.0f)
        *ticks = fmodf(*ticks, length);
    return clip;
}

static void eject_casings(s16 player, Hand hand, const Playback *playing)
{
    Model *model = replacements_get_weapon(playing->weapon, MODEL_VIEW_FIRST_PERSON);
    s32 clip = clip_in(playing, MODEL_VIEW_FIRST_PERSON, model);
    f32 length = loop_length(playing, model, clip);
    f32 from = (length > 0.0f) ? fmodf(playing->before, length) : playing->before;
    f32 to = from + (playing->now - playing->before);
    s32 i;

    if ((clip < 0) || !firstperson_shows_arms(player) ||
        ((hand == HAND_LEFT) && !weapon_is_paired(player, playing->weapon)))
        return;
    for (i = 0; i < model_count_cues(model, clip); i++)
    {
        const ModelCue *cue = model_get_cue(model, clip, i);
        f32 ticks = ((length > 0.0f) && (cue->ticks < from)) ? (cue->ticks + length) : cue->ticks;

        if ((ticks >= from) && (ticks < to))
            casings_eject(player, hand, model, clip, cue);
    }
}

static void to_arm_space(f32 at[3])
{
    f32 down = at[1];

    at[1] = at[2];
    at[2] = -down;
}

/* The Magnavolt has only a world model. Turn its face toward the viewer and
   keep its right edge at the same grip as the held Tripbomb. */
static bool draw_magnavolt(void)
{
    Mtx *placed = model_next_matrix();

    if (placed == NULL)
        return false;
    grPosition(placed, 90.0f, 0.0f, 0.0f, 0.65f, 24.5f, 16.0f, 1.5f);
    gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    if (!model_draw(replacements_get_prop(TILE_MAGNAVOLT), -1, 0.0f))
        drawModel(prop_model(TILE_MAGNAVOLT));
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    return true;
}

static bool draw_replacement(s16 player, s16 weapon, s16 limb)
{
    ModelView view = view_drawn();
    Model *model = replacements_get_weapon(weapon, view);
    f32 ticks = 0.0f;
    s32 clip = -1;

    if (player >= 0)
    {
        clip = clip_shown(player, weapon_hand_of_limb(limb), weapon, view, model, &ticks);
        if ((weapon == WEAPON_TRIPBOMB) && (clip < 0) &&
            (gWeaponState[player][weapon][WEAPON_STATE_FLAGS] & WEAPON_FLAG_SPECIAL_AMMO))
            return draw_magnavolt();
    }
    if (!model_draw(model, clip, ticks))
        return false;
    if ((player >= 0) && (view == MODEL_VIEW_FIRST_PERSON))
        casings_draw_ejected(player, weapon_hand_of_limb(limb), model);
    return true;
}

static bool push_flash(s16 weapon)
{
    const ModelInfo *flash = gWeaponFlashModels[weapon];
    f32 muzzle[3];
    Mtx *placed;

    if (!model_can_draw(1) || !model_find_marker(replacements_get_weapon(weapon, view_drawn()), MARKER_MUZZLE, muzzle))
        return false;
    placed = model_next_matrix();
    grTranslate(placed, muzzle[0] - ((flash->xmin + flash->xmax) * 0.5f),
                muzzle[1] - ((flash->ymin + flash->ymax) * 0.5f), muzzle[2] - flash->zmax);
    gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    return true;
}

static void draw_flash(s16 weapon, s16 limb)
{
    bool pushed;

    if ((gDrawMuzzleFlash == 0) || (gEnvMapOn != 0) || (gWeaponFlashModels[weapon] == NULL) ||
        firstperson_hides_flash(limb))
        return;
    pushed = push_flash(weapon);
    beginAlphaPalette(gWeaponFlashPalette[weapon]);
    drawModel(gWeaponFlashModels[weapon]);
    endAlphaPalette();
    if (pushed)
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
}

static const Matrix4f sUpright = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
static const Matrix4f sOnItsSide = { { 0, -1, 0, 0 }, { 0, 0, -1, 0 }, { 1, 0, 0, 0 }, { 0, 0, 0, 1 } };

static Model *centre_over(const ModelInfo *original, Model *model, const Matrix4f turn, Matrix4f placement)
{
    f32 low[3], high[3], x, y, z;

    if ((model == NULL) || (original == NULL))
        return NULL;

    model_get_bounds(model, low, high);
    memcpy(placement, turn, sizeof(Matrix4f));
    grMtxXFMF(placement, (low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f, (low[2] + high[2]) * 0.5f, &x, &y, &z);
    placement[3][0] = ((original->xmin + original->xmax) * 0.5f) - x;
    placement[3][1] = ((original->ymin + original->ymax) * 0.5f) - y;
    placement[3][2] = ((original->zmin + original->zmax) * 0.5f) - z;
    return model;
}

static Model *pickup_placement(s16 picnum, Matrix4f placement)
{
    s32 weapon = weapon_from_pickup(picnum);

    if (weapon < 0)
        return NULL;
    return centre_over(prop_model(picnum), replacements_get_weapon(weapon, MODEL_VIEW_WORLD), sOnItsSide, placement);
}

static Model *icon_placement(s16 weapon, Matrix4f placement)
{
    const ModelInfo *icon;
    Model *prop;

    if ((weapon < 0) || (weapon >= ARRAY_COUNT(gWeaponPickupPicnum)))
        return NULL;

    icon = gWeaponIconModels[weapon];
    prop = replacements_get_prop(gWeaponPickupPicnum[weapon]);
    if (prop != NULL)
        return centre_over(icon, prop, sUpright, placement);
    return centre_over(icon, replacements_get_weapon(weapon, MODEL_VIEW_WORLD), sOnItsSide, placement);
}

static bool draw_placed(Model *model, Matrix4f placement)
{
    Mtx *placed;
    bool drawn;

    if ((model == NULL) || !model_can_draw(1))
        return false;

    placed = model_next_matrix();
    grMtxF2L(placement, placed);
    gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    drawn = model_draw(model, -1, 0.0f);
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    return drawn;
}

static bool placed_bounds(const Model *model, Matrix4f placement, f32 low[3], f32 high[3])
{
    f32 modelLow[3], modelHigh[3], corner[3], placed[3];
    s32 i;

    if (model == NULL)
        return false;

    model_get_bounds(model, modelLow, modelHigh);
    for (i = 0; i < BOX_CORNERS; i++)
    {
        vec3_box_corner(modelLow, modelHigh, i, corner);
        grMtxXFMF(placement, corner[0], corner[1], corner[2], &placed[0], &placed[1], &placed[2]);
        vec3_grow_bounds(low, high, placed, i == 0);
    }
    return true;
}

void weaponmodel_play(s16 sprite, s16 weapon, const char *animation)
{
    s16 player = sprite_player(sprite);
    Hand hand;

    if ((player < 0) || kick_is_striking())
        return;
    for (hand = 0; hand < HAND_COUNT; hand++)
    {
        Playback *latest = sNext[player][hand].waits ? &sNext[player][hand] : &sPlaying[player][hand];
        bool fires = weapon_is_paired(player, weapon) ? firstperson_hand_has_fired(player, hand) : (hand == HAND_RIGHT);

        if (!fires)
            continue;
        if (keeps_up(latest, weapon) && (strcmp(latest->baseClipName, animation) == 0))
            latest->sinceShot = 0;
        else if (!play_part(player, hand, weapon, animation, CLIP_START, PLAY_STARTING) &&
                 !play_part(player, hand, weapon, animation, CLIP_LOOP, PLAY_KEPT_UP))
            play(player, hand, weapon, animation, PLAY_ONCE);
    }
}

void weaponmodel_mark_early_reload(s16 player)
{
    sReloadsEarly[player] = true;
}

void weaponmodel_load_map(void)
{
    memset(sPlaying, 0, sizeof(sPlaying));
    memset(sNext, 0, sizeof(sNext));
    memset(sReloadsEarly, 0, sizeof(sReloadsEarly));
    memset(sReloadLeft, 0, sizeof(sReloadLeft));
}

void weaponmodel_tick(s16 player)
{
    s16 weapon = player_weapon(player);
    s16 left = gWeaponState[player][weapon][WEAPON_STATE_RELOAD_TICKS];
    Hand hand;

    for (hand = 0; hand < HAND_COUNT; hand++)
    {
        Playback *playing = &sPlaying[player][hand];
        Playback *next = &sNext[player][hand];

        if (left > sReloadLeft[player])
            play(player, hand, weapon, sReloadsEarly[player] ? CLIP_RELOAD_EARLY : CLIP_RELOAD, PLAY_THROUGH_RELOAD);
        else if (((playing->weapon != weapon) && (!next->waits || (next->weapon != weapon))) ||
                 needs_idle(player, next->waits ? next : playing))
            play_idle(player, hand, weapon);

        if (next->waits)
        {
            *playing = *next;
            next->waits = false;
        }
        playing->before = playing->now;
        playing->now += (playing->ticks > 0.0f) ? 1.0f : 0.0f;
        if (player < VIEW_COUNT)
            eject_casings(player, hand, playing);
        if (keeps_up(playing, weapon) && (++playing->sinceShot >= SHOT_GAP_TICKS))
        {
            if (!play_part(player, hand, weapon, playing->baseClipName, CLIP_END, PLAY_ONCE))
                play_idle(player, hand, weapon);
        }
        else if ((playing->mode == PLAY_STARTING) && (playing->before >= playing->ticks) && !next->waits)
        {
            if (play_part(player, hand, weapon, playing->baseClipName, CLIP_LOOP, PLAY_KEPT_UP))
                next->sinceShot = playing->sinceShot;
            else
                play_idle(player, hand, weapon);
        }
        else if (finished(playing, left))
        {
            playing->before = playing->now = 0.0f;
            play_idle(player, hand, weapon);
        }
    }
    if (left > sReloadLeft[player])
        sReloadsEarly[player] = false;
    sReloadLeft[player] = left;
}

bool weaponmodel_draw_pickup(s16 picnum)
{
    Matrix4f placement;

    return draw_placed(pickup_placement(picnum, placement), placement);
}

bool weaponmodel_get_pickup_bounds(s16 picnum, f32 low[3], f32 high[3])
{
    Matrix4f placement;

    return placed_bounds(pickup_placement(picnum, placement), placement, low, high);
}

bool weaponmodel_draw_icon(s32 weapon)
{
    Matrix4f placement;

    return draw_placed(icon_placement(weapon, placement), placement);
}

bool weaponmodel_get_icon_bounds(s16 weapon, f32 low[3], f32 high[3])
{
    Matrix4f placement;

    return placed_bounds(icon_placement(weapon, placement), placement, low, high);
}

bool weaponmodel_find_marker(s16 weapon, Marker marker, f32 at[3])
{
    if (!model_find_marker(replacements_get_weapon(weapon, MODEL_VIEW_FIRST_PERSON), marker, at))
        return false;
    to_arm_space(at);
    return true;
}

bool weaponmodel_get_marker_motion(s16 player, s16 weapon, Marker marker, f32 moved[3], f32 *pitched)
{
    f32 ticks;
    Model *model = replacements_get_weapon(weapon, MODEL_VIEW_FIRST_PERSON);
    s32 clip = clip_shown(player, HAND_RIGHT, weapon, MODEL_VIEW_FIRST_PERSON, model, &ticks);

    if (!model_get_marker_motion(model, marker, clip, ticks, moved, pitched))
        return false;
    to_arm_space(moved);
    return true;
}

bool weaponmodel_leads_reload(s16 player, s16 weapon)
{
    const Playback *playing = &sPlaying[player][HAND_RIGHT];
    Model *model;

    if ((playing->mode != PLAY_THROUGH_RELOAD) || (playing->weapon != weapon) || (playing->now <= 0.0f))
        return false;
    model = replacements_get_weapon(weapon, MODEL_VIEW_FIRST_PERSON);
    return (clip_in(playing, MODEL_VIEW_FIRST_PERSON, model) >= 0) && model_has_marker(model, MARKER_ARMS);
}

void weaponmodel_draw_held(s16 sprite, s16 weapon, s16 limb, bool paired, s16 player)
{
    if (weapon == WEAPON_FISTS)
        return;
    firstperson_push_item(weapon, limb);
    if ((limb == LIMB_LEFT_HAND) && paired)
    {
        if (weapon == WEAPON_PIPEBOMB)
        {
            if (!model_draw(replacements_get_weapon(weapon, MODEL_VIEW_REMOTE), -1, 0.0f))
                drawModel(gWeaponModels[WEAPON_PIPEBOMB_REMOTE]);
        }
        else if (!draw_replacement(player, weapon, limb))
            drawModel(gWeaponModels[weapon]);
        if ((player == -1) || !player_is_underwater(&gPlayer[player]) || firstperson_is_drawing())
            draw_flash(weapon, limb);
    }
    if ((limb == LIMB_RIGHT_HAND) && !throw_empties_hand(sprite))
    {
        if (!draw_replacement(player, weapon, limb))
            drawModel(gWeaponModels[weapon]);
        draw_flash(weapon, limb);
    }
    firstperson_pop_item(weapon);
}

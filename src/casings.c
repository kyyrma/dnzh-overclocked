#include <math.h>
#include <SDL_stdinc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/graphics.h"

#include "file.h"
#include "firstperson.h"
#include "gamedefs.h"
#include "gfx_ext.h"
#include "mathutil.h"
#include "model.h"
#include "player_state.h"
#include "pose.h"
#include "samples.h"
#include "vec3.h"
#include "casings.h"

#define ROOT            "models/casings"
#define EJECT_PREFIX    "eject_"
#define LAND_CUE_PREFIX "land_"

#define PATH_LENGTH 1024
#define NAME_LENGTH 32
#define KIND_MAX    32
#define LAND_PREFIX "land"
#define LAND_MAX    8
#define CASING_MAX  48

/* lengths are in the gun model's units, a hundred to its metre */
#define THROW_SPEED      5.5f
#define THROW_SPREAD     0.3f
#define SPEED_SPREAD     0.3f
#define FALL_PER_TICK    0.9f
#define FALL_SPREAD      0.25f
#define TUMBLE_DEGREES   38.0f
#define ROLL_DEGREES     16.0f
#define SPIN_SPREAD      0.5f
#define SPIN_EASE_TICKS  4.0f
#define LIFE_TICKS       150.0f
#define SEEN_MARGIN      6.0f
#define ENTER_TICKS      10.0f

#define LAND_TICKS        6.0f
#define LAND_TICKS_SPREAD 0.4f
#define LAND_PITCH_SPREAD 0.08f
#define LAND_VOLUME       0.5f
#define LAND_QUIET_TICKS  10
#define LAND_NEAR         120.0f
#define LAND_HALF_FAR     900.0f
#define LANDING_MAX       16

#define RANDOM_MAX       0x7FFF
#define RANDOM_MULTIPLY  1103515245u
#define RANDOM_INCREMENT 12345u

/* the rows of a matrix that places a model. The game has a model's up pointing down its second axis */
enum { AXIS_ACROSS, AXIS_DOWN, AXIS_LENGTH };
#define VIEW_UP 1

typedef struct CasingKind {
    struct CasingKind *next;
    char name[NAME_LENGTH];
    const char *root;
    Model *model;
    Sample *lands[LAND_MAX];
    s32 landCount;
} Kind;

typedef struct {
    const Kind *kind;
    Model *gun;
    s16 player;
    Hand hand;
    s32 node, clip;
    f32 cueTicks, strength, spread, before, age, tumble, roll;
    f32 thrown[3], velocity[3], fall[3], thrownAt[3];
    /* The renderer records the chamber pose in world space. Until the first draw,
       from is zero. The next tick converts it to view space for flight. */
    Matrix4f from, viewing;
    bool inSight;
    bool used, flying, entered;
} Casing;

typedef struct {
    const Kind *kind;
    f32 ticks, at[3];
    s32 queuedTick;
} Landing;

/* Active names point into the packs. A casing already in flight keeps its
   original model and landing sounds across a change of priority. */
static const Kind *sKinds[KIND_MAX];
static s32 sKindCount;
static Casing sCasings[CASING_MAX];
static Landing sLandings[LANDING_MAX];
static s32 sQuietTicks, sTicks;
/* Keep casing flight and landing sounds out of the random sequence a demo checks. */
static u32 sSeed = 1;

static f32 random_spread(void)
{
    sSeed = (sSeed * RANDOM_MULTIPLY) + RANDOM_INCREMENT;
    return (((f32)((sSeed >> 16) & RANDOM_MAX) / RANDOM_MAX) * 2.0f) - 1.0f;
}

static const Kind *kind_of(const char *name)
{
    size_t length = strcspn(name, ".");
    s32 i;

    for (i = 0; i < sKindCount; i++)
        if ((strlen(sKinds[i]->name) == length) && (strncmp(sKinds[i]->name, name, length) == 0))
            return sKinds[i];
    return NULL;
}

static bool was_drawn(const Casing *casing)
{
    return casing->from[3][3] != 0.0f;
}

static void turn_by(const Matrix4f turning, f32 turned[3])
{
    f32 was[3];
    s32 axis;

    memcpy(was, turned, sizeof(was));
    for (axis = 0; axis < 3; axis++)
        turned[axis] = (was[0] * turning[0][axis]) + (was[1] * turning[1][axis]) + (was[2] * turning[2][axis]);
}

static void land_later(const Kind *kind, const f32 at[3])
{
    s32 i;

    if (kind->landCount == 0)
        return;
    for (i = 0; i < LANDING_MAX; i++)
        if ((sLandings[i].kind == kind) && (sLandings[i].queuedTick == sTicks))
            return;
    for (i = 0; i < LANDING_MAX; i++)
        if (sLandings[i].kind == NULL)
        {
            sLandings[i].kind = kind;
            sLandings[i].queuedTick = sTicks;
            memcpy(sLandings[i].at, at, sizeof(sLandings[i].at));
            sLandings[i].ticks = LAND_TICKS * (1.0f + (random_spread() * LAND_TICKS_SPREAD));
            return;
        }
}

static void land(const Kind *kind, const f32 at[3])
{
    Matrix4f viewing;
    f32 heard[3];
    f32 away, pitch;
    s32 axis, row;

    if (player_is_underwater(&gPlayer[gPlayerNum]))
        return;
    firstperson_get_view(viewing, NULL);
    for (axis = 0; axis < 3; axis++)
    {
        heard[axis] = viewing[3][axis];
        for (row = 0; row < 3; row++)
            heard[axis] += at[row] * viewing[row][axis];
    }
    away = vec3_length(heard);
    /* Pitch and sample share the same draw. */
    pitch = 1.0f + (random_spread() * LAND_PITCH_SPREAD);
    samples_play(kind->lands[(sSeed >> 8) % (u32)kind->landCount], pitch,
                 LAND_VOLUME / (1.0f + ((away * away) / (LAND_HALF_FAR * LAND_HALF_FAR))),
                 CLAMP(heard[0] / MAX(away, LAND_NEAR), -1.0f, 1.0f));
}

static void clear_away(Casing *casing)
{
    casing->used = false;
    if (casing->flying)
        land_later(casing->kind, casing->thrownAt);
}

static void land_due(void)
{
    s32 i;

    sQuietTicks++;
    sTicks++;
    for (i = 0; i < LANDING_MAX; i++)
    {
        const Kind *kind = sLandings[i].kind;

        if (kind == NULL)
            continue;
        sLandings[i].ticks -= 1.0f;
        if (sLandings[i].ticks > 0.0f)
            continue;
        sLandings[i].kind = NULL;
        if (sQuietTicks >= LAND_QUIET_TICKS)
            land(kind, sLandings[i].at);
    }
}

static void launch(Casing *casing)
{
    f32 size = vec3_length(casing->from[AXIS_DOWN]);
    f32 speed = THROW_SPEED * casing->strength * (1.0f + (random_spread() * SPEED_SPREAD * casing->spread));
    s32 axis, row;

    for (axis = 0; axis < 3; axis++)
    {
        casing->velocity[axis] = random_spread() * THROW_SPREAD * casing->spread * speed * size;
        for (row = 0; row < 3; row++)
            casing->velocity[axis] += casing->thrown[row] * casing->from[row][axis] * speed;
    }
    casing->fall[VIEW_UP] = -FALL_PER_TICK * size * (1.0f + (random_spread() * FALL_SPREAD * casing->spread));
    memcpy(casing->thrownAt, casing->from[3], sizeof(casing->thrownAt));
    grMtxCatF(casing->from, casing->viewing, casing->from);
    turn_by(casing->viewing, casing->velocity);
    casing->flying = true;
}

static void turn_rows(f32 a[4], f32 b[4], f32 degrees)
{
    f32 c = cosf(degrees / DEGREES_PER_RADIAN);
    f32 s = sinf(degrees / DEGREES_PER_RADIAN);
    s32 axis;

    for (axis = 0; axis < 3; axis++)
    {
        f32 first = a[axis];

        a[axis] = (c * first) + (s * b[axis]);
        b[axis] = (c * b[axis]) - (s * first);
    }
}

static f32 spun_for(f32 ticks)
{
    if (ticks < SPIN_EASE_TICKS)
        return (ticks * ticks) / (SPIN_EASE_TICKS * 2.0f);
    return ticks - (SPIN_EASE_TICKS * 0.5f);
}

static void fly(const Casing *casing, f32 ticks, Matrix4f flown)
{
    s32 axis;

    memcpy(flown, casing->from, sizeof(Matrix4f));
    turn_rows(flown[AXIS_DOWN], flown[AXIS_LENGTH], casing->tumble * spun_for(ticks));
    turn_rows(flown[AXIS_ACROSS], flown[AXIS_DOWN], casing->roll * spun_for(ticks));
    for (axis = 0; axis < 3; axis++)
        flown[3][axis] += (casing->velocity[axis] * ticks) + (casing->fall[axis] * ticks * ticks * 0.5f);
}

/* a casing lies as it did in the chamber, along whatever its marker is fixed to, and flies where the marker points */
static bool place_ejected(Casing *casing, Mtx *placed)
{
    Matrix4f marker, chamber;
    s32 row;

    if (!model_place_node(casing->gun, casing->node, casing->clip, casing->cueTicks, marker) ||
        !model_place_node(casing->gun, model_get_parent(casing->gun, casing->node), casing->clip, casing->cueTicks,
                          chamber))
        return false;
    for (row = 0; row < 3; row++)
    {
        casing->thrown[row] = -vec3_dot(marker[AXIS_DOWN], chamber[row]);
        chamber[3][row] = marker[3][row];
    }
    grMtxF2L(chamber, placed);
    return true;
}

static bool load_land(const char *name, void *context)
{
    Kind *kind = context;
    const char *ending = strrchr(name, '.');
    char path[PATH_LENGTH];

    if ((ending == NULL) || (SDL_strcasecmp(ending, ".wav") != 0) ||
        (strncmp(name, LAND_PREFIX, strlen(LAND_PREFIX)) != 0))
        return false;
    if (kind->landCount == LAND_MAX)
    {
        fprintf(stderr, "%s" ROOT "/%s: only the first %d usable landing sounds are used\n", kind->root, kind->name,
                LAND_MAX);
        return true;
    }
    if (!file_is_local_path(name) ||
        (snprintf(path, sizeof(path), "%s" ROOT "/%s%s%s", kind->root, kind->name, kind->name[0] ? "/" : "", name) >=
         PATH_LENGTH))
        return false;
    kind->lands[kind->landCount] = samples_load(path);
    if (kind->lands[kind->landCount] != NULL)
        kind->landCount++;
    return false;
}

typedef struct {
    const char *root;
    Kind **tail;
    s32 count;
} Scan;

static bool load_kind(const char *name, void *context)
{
    Scan *scan = context;
    Kind *kind;
    char path[PATH_LENGTH];

    if ((strchr(name, '.') != NULL) || !file_is_local_path(name) || (strlen(name) >= NAME_LENGTH))
        return false;
    snprintf(path, sizeof(path), "%s" ROOT "/%s", scan->root, name);
    if (scan->tail == NULL)
        return model_present(path);
    if (scan->count == KIND_MAX)
    {
        fprintf(stderr, "%s: at most %d casing types can be loaded\n", path, KIND_MAX);
        return false;
    }
    kind = calloc(1, sizeof(*kind));
    if (kind == NULL)
        return false;
    kind->model = model_load(path);
    if (kind->model == NULL)
    {
        fprintf(stderr, "%s: no usable casing model.glb or model.gltf\n", path);
        free(kind);
        return false;
    }
    kind->root = scan->root;
    strcpy(kind->name, name);
    file_find_sorted(path, load_land, kind);
    *scan->tail = kind;
    scan->tail = &kind->next;
    scan->count++;
    return false;
}

bool casings_scan_pack(const char *root, Kind **kinds)
{
    char path[PATH_LENGTH];
    Scan scan = { .root = root, .tail = kinds };
    Kind shared = { .root = root };
    Kind *kind;

    snprintf(path, sizeof(path), "%s" ROOT, root);
    if (file_find_sorted(path, load_kind, &scan))
        return true;
    if (scan.count == 0)
        return false;
    file_find_sorted(path, load_land, &shared);
    for (kind = *kinds; kind != NULL; kind = kind->next)
        if (kind->landCount == 0)
        {
            memcpy(kind->lands, shared.lands, sizeof(shared.lands));
            kind->landCount = shared.landCount;
        }
    return true;
}

void casings_clear_priority(void)
{
    sKindCount = 0;
}

void casings_add_pack(const Kind *kinds)
{
    for (; (kinds != NULL) && (sKindCount < KIND_MAX); kinds = kinds->next)
        if (kind_of(kinds->name) == NULL)
            sKinds[sKindCount++] = kinds;
}

void casings_load_map(void)
{
    memset(sCasings, 0, sizeof(sCasings));
    memset(sLandings, 0, sizeof(sLandings));
}

void casings_eject(s16 player, Hand hand, Model *gun, s32 clip, const ModelCue *cue)
{
    static const char *sMissing;
    Casing *casing = NULL;
    const Kind *kind;
    bool landingCue = strncmp(cue->name, LAND_CUE_PREFIX, strlen(LAND_CUE_PREFIX)) == 0;
    s32 i;

    if (!landingCue && (strncmp(cue->name, EJECT_PREFIX, strlen(EJECT_PREFIX)) != 0))
        return;
    kind = kind_of(cue->name + strlen(landingCue ? LAND_CUE_PREFIX : EJECT_PREFIX));
    if (kind == NULL)
    {
        if (sMissing != cue->name)
        {
            sMissing = cue->name;
            fprintf(stderr, "%s: there is no casing of that name in " ROOT "\n", cue->name);
        }
        return;
    }
    if (landingCue)
    {
        f32 eye[3];

        firstperson_get_eye(eye);
        if (kind->landCount > 0)
            land(kind, eye);
        return;
    }
    for (i = 0; (casing == NULL) && (i < CASING_MAX); i++)
        if (!sCasings[i].used)
            casing = &sCasings[i];
    if (casing == NULL)
        return;

    memset(casing, 0, sizeof(Casing));
    casing->used = true;
    sQuietTicks = 0;
    casing->kind = kind;
    casing->gun = gun;
    casing->player = player;
    casing->hand = hand;
    casing->node = cue->node;
    casing->clip = clip;
    casing->cueTicks = cue->ticks;
    casing->strength = cue->strength;
    casing->spread = cue->spread;
    casing->tumble = TUMBLE_DEGREES * cue->spin * (1.0f + (random_spread() * SPIN_SPREAD * cue->spread));
    casing->roll = ROLL_DEGREES * cue->spin * random_spread() * cue->spread;
}

void casings_tick(void)
{
    s32 i;

    land_due();
    for (i = 0; i < CASING_MAX; i++)
    {
        Casing *casing = &sCasings[i];

        if (!casing->used)
            continue;
        casing->before = casing->age;
        casing->age += 1.0f;
        if (casing->flying)
        {
            if (casing->inSight)
                casing->entered = true;
            else if (casing->entered || (casing->age > ENTER_TICKS))
                clear_away(casing);
        }
        else if (was_drawn(casing))
            launch(casing);
        if (casing->used && (casing->age > LIFE_TICKS))
            clear_away(casing);
    }
}

void casings_draw_ejected(s16 player, Hand hand, Model *gun)
{
    s32 i;

    for (i = 0; i < CASING_MAX; i++)
    {
        Casing *casing = &sCasings[i];
        Mtx *placed;

        if (!casing->used || casing->flying || (casing->player != player) || (casing->hand != hand) ||
            (casing->gun != gun) || !model_can_draw(1))
            continue;
        placed = model_next_matrix();
        if (!place_ejected(casing, placed))
            continue;
        gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
        gSPReadMatrix(gpDisplayList++, casing->from);
        firstperson_get_view(casing->viewing, NULL);
        model_draw(casing->kind->model, -1, 0.0f);
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    }
}

void casings_draw_flying(s16 player)
{
    Matrix4f seen;
    bool haveView = false;
    s32 i;

    for (i = 0; i < CASING_MAX; i++)
    {
        Casing *casing = &sCasings[i];
        f32 ticks;
        Matrix4f flown, placed;
        Mtx *drawn;

        if (!casing->used || !casing->flying || (casing->player != player))
            continue;
        if (!haveView)
        {
            firstperson_get_view(NULL, seen);
            haveView = true;
        }
        ticks = lerp(casing->before, casing->age, pose_get_blend());
        fly(casing, ticks, flown);
        grMtxCatF(flown, seen, placed);
        casing->inSight = firstperson_sees(flown[3], SEEN_MARGIN);
        if (!model_can_draw(1))
            continue;
        drawn = model_next_matrix();
        grMtxF2L(placed, drawn);
        gSPMatrix(gpDisplayList++, drawn, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        model_draw(casing->kind->model, -1, 0.0f);
        gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
    }
}

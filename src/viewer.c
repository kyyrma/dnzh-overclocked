#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "names.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/graphics.h"
#include "code0/pragmas.h"
#include "code0/FDE0.h"
#include "code0/code0.h"
#include "code0/16FF0.h"
#include "code0/37090.h"
#include "code0/data/modelinfo.h"
#include "static/11B300.h"

#include "anim.h"
#include "expansionpak.h"
#include "export.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "gibcap.h"
#include "input.h"
#include "limbs.h"
#include "mathutil.h"
#include "menukit.h"
#include "model.h"
#include "placed.h"
#include "pose.h"
#include "replacements.h"
#include "vec3.h"
#include "weapon_select.h"
#include "viewerkit.h"
#include "wounds.h"
#include "viewer.h"

#define ANIMS_MAX             256
#define LABEL_LENGTH          24
#define DETAIL_LINES          3
#define END_HOLD_TICKS        20
#define FIELD_OF_VIEW_DEGREES 30.0f
#define FLAT_SIDE_RATIO       0.5f
#define FIT_MARGIN            1.15f
#define NEAREST_SHARE         0.5f
#define NEAREST_MIN           1.0f
#define FARTHEST_SHARE        2.0f
#define TURN_SAMPLES          24
#define UPRIGHT_DEGREES       180.0f
#define DRAG_TURN_DEGREES     2.0f
#define STICK_TURN_DEGREES    4.0f
#define STICK_DEADZONE        0.2f
#define TILT_DEGREES_MAX      60.0f
#define VERTICES_MAX          0x20000

typedef struct {
    bool measured;
    f32 low[3], high[3];
    f32 turnRadius, maxFrameHeight;
    f32 layout[4][4];
} Extent;

typedef struct {
    char name[32];
    const char *actor;
    s16 id;
    Skeleton *body;
    Anim *idle;
    ModelInfo *prop;
    /* one more than its number in the replacements list, so an entry left at zero is no replacement */
    s32 replacement;
    bool preview, weapon, expansionPak;
    Extent extent;
} Entry;

typedef struct {
    s16 picnum;
    f32 scale;
} HeightToDuke;

typedef enum {
    PAGE_KINDS,
    PAGE_MODELS,
    PAGE_MODEL,
    PAGE_ANIMS,
} Page;

enum {
    KIND_CHARACTERS,
    KIND_WEAPONS,
    KIND_PROPS,
    KIND_COUNT,
};

enum { BUTTON_CONFIRM, BUTTON_STEP, BUTTON_EXPORT, BUTTON_BACK };
enum { PREVIEW_ORIGINAL, PREVIEW_REPLACEMENT };

typedef struct {
    f32 eye[3], at[3];
    f32 closest, farthest;
} View;

static const HeightToDuke sHeightsToDuke[] = {
    { CYBORGENFORCER, 1.2f },     { BOSSGIANTHOG, 2.5f }, { BROODMOTHER, 1.7f },
    { BOSSCYBORGSCORPION, 1.8f }, { BOSSZERO, 3.5f },     { BOSSBRAINSTORM, 6.5f },
};

static const f32 sOnItsSide[4][4] = { { 0, -1, 0, 0 }, { 0, 0, -1, 0 }, { 1, 0, 0, 0 }, { 0, 0, 0, 1 } };
static const f32 sStandUp[4][4] = { { 1, 0, 0, 0 }, { 0, 0, 1, 0 }, { 0, -1, 0, 0 }, { 0, 0, 0, 1 } };
static const f32 sQuarterTurn[4][4] = { { 0, 1, 0, 0 }, { -1, 0, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
static f32 sUpright[4][4];
static Lights2 sLights = gdSPDefLights2(70, 70, 70, 255, 255, 255, 40, -90, -70, 90, 90, 100, -90, 40, -20);

static u8 sCursor;
static MenuItem sRows[] = { MENU_TITLE_ITEM("MODEL VIEWER") };
Menu gMenuModelViewer = { ARRAY_COUNT(sRows), sRows, 0, 0, &sCursor };

static const struct {
    const char *name;
    ExportList list;
} sKinds[KIND_COUNT] = {
    [KIND_CHARACTERS] = { "CHARACTERS", EXPORT_CHARACTERS },
    [KIND_WEAPONS] = { "WEAPONS", EXPORT_WEAPONS },
    [KIND_PROPS] = { "PROPS", EXPORT_PROPS },
};
static const MenuButton sSelect = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "SELECT", BUTTON_CONFIRM };
static const MenuButton sAnimations = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "ANIMATIONS", BUTTON_CONFIRM };
static const MenuButton sPlay = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "PLAY", BUTTON_CONFIRM, .reserve = "PAUSE" };
static const MenuButton sPause = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "PAUSE", BUTTON_CONFIRM };
static const MenuButton sStep = { { ACT_MENU_LEFT, ACT_MENU_RIGHT }, "FRAME", BUTTON_STEP };
static const MenuButton sBack = { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", BUTTON_BACK };
static const MenuButton sExportButton = { { ACT_MENU_EXPORT, MENUKIT_NO_ACTION }, "HOLD TO EXPORT", BUTTON_EXPORT };

static Entry sModels[ARRAY_COUNT(gModelList)];
static const char *sPropLabels[ARRAY_COUNT(gModelList)];
static struct {
    Extent extent;
    s32 model;
    Anim *anim;
} sPlaying;
static s32 sModelCount, sModel, sKind, sDuke;
static Page sPage;
static s16 sAnims[ANIMS_MAX];
static char sLabels[ANIMS_MAX][LABEL_LENGTH];
static s32 sAnimCount, sAnim;
static s32 sTick;
static struct {
    char report[EXPORT_REPORT_LENGTH];
    s32 model;
    MenuHold hold;
} sExport;
static bool sPaused;
static f32 sYaw, sTilt;
static char sIdText[LABEL_LENGTH];
static char sDetail[LABEL_LENGTH];
static char sFrame[LABEL_LENGTH];
static char sLevels[PLACED_LEVELS_LENGTH];
/* the front end's menus allocate no vertex buffer of their own */
static Vtx sVertices[VERTICES_MAX];

static void show_model(s32 model)
{
    const Entry *entry = &sModels[model];
    s32 i;

    sModel = model;
    sExport.hold.holding = false;
    sAnimCount = 0;
    sAnim = 0;
    sTick = 0;
    if (model >= sModelCount)
        return;

    if (sKind == KIND_WEAPONS)
    {
        s32 weapon = entry->id;

        snprintf(sIdText, sizeof(sIdText), "WEAPON SLOT %d", weapon);
        sDetail[0] = 0;
        if ((weapon < ARRAY_COUNT(gWeaponPickupPicnum)) && (gWeaponPickupPicnum[weapon] >= 0))
            snprintf(sDetail, sizeof(sDetail), "PICKUP %d", gWeaponPickupPicnum[weapon]);
    }
    else if (sKind == KIND_CHARACTERS)
    {
        snprintf(sIdText, sizeof(sIdText), "CHARACTER %d", entry->id);
        if (!entry->idle)
        {
            strcpy(sDetail, "REST POSE");
            return;
        }
        s32 count = anim_count();

        for (i = 0; (i < count) && (sAnimCount < ANIMS_MAX); i++)
        {
            if (!anim_fits(anim_at(i), entry->body))
                continue;
            snprintf(sLabels[sAnimCount], LABEL_LENGTH, "ANIMATION %d", i);
            sAnims[sAnimCount++] = i;
        }
        snprintf(sDetail, sizeof(sDetail), "%d ANIMATION%s", sAnimCount, (sAnimCount == 1) ? "" : "S");
    }
}

static void add_character(s16 id, const char *name, const char *suffix)
{
    Entry *entry = &sModels[sModelCount++];
    Skeleton *body = getSkeleton(id);

    *entry = (Entry){ .id = id, .actor = name, .body = body, .idle = anim_idle(body) };
    snprintf(entry->name, sizeof(entry->name), "%s%s", name, suffix);
}

static void list_characters(void)
{
    static const char *const injuries[WOUNDED_VERSIONS] = { " HURT 1", " HURT 2", " HURT 3", " HURT 4" };
    static const struct {
        s16 id;
        const char *name;
    } others[] = {
        { CYBORGENFORCER, "CYBORG ENFORCER" },
        { ZOMBIE1, "ZOMBIE 1" },
        { 1305, "ZOMBIE 1 (ALIAS)" },
        { ZOMBIE2, "ZOMBIE 2" },
        { ZOMBIE3, "ZOMBIE 3" },
        { ZOMBIE4, "ZOMBIE 4" },
        { ZOMBIE5, "ZOMBIE 5" },
        { ZOMBIE6, "ZOMBIE 6" },
        { ZOMBIE7, "ZOMBIE 7" },
        { PARAPSYCHE, "PARAPSYCHE" },
        { CHIMERA, "CHIMERA" },
        { BROODLING, "BROODLING" },
        { BROODMOTHER, "BROOD MOTHER" },
        { BOSSGIANTHOG, "GIANT HOG" },
        { BOSSCYBORGSCORPION, "CYBORG SCORPION" },
        { BOSSZERO, "ZERO" },
        { BOSSBRAINSTORM, "BRAINSTORM" },
        { SHIP1, "SHIP 1" },
        { SHIP2, "SHIP 2" },
        { TANK, "TANK" },
        { HELICOPTER, "HELICOPTER" },
        { SENTRYGUNS1, "SENTRY GUNS 1" },
        { SENTRYGUNS2, "SENTRY GUNS 2" },
        { CERBERUSTURRETS, "CERBERUS TURRETS" },
        { GORGONTURRETS, "GORGON TURRETS" },
    };
    s32 i, j, k;

    for (i = 0; i < ARRAY_COUNT(gCharacterList); i++)
    {
        s16 id = gCharacterList[i].picnum;
        const char *name = gCharacterList[i].actor;

        if (id == DUKENUKEM)
            sDuke = sModelCount;
        add_character(id, name, "");
        for (j = 0; j < WOUNDED_CHARACTERS; j++)
        {
            if (gWoundedCharacters[j].living != id)
                continue;
            for (k = 0; k < WOUNDED_VERSIONS; k++)
                add_character(gWoundedCharacters[j].wounded[k], name, injuries[k]);
            break;
        }
        if (id == BATTLEENFORCER)
            add_character(2468, name, " (ALIAS)");
    }
    for (i = 0; i < ARRAY_COUNT(others); i++)
        add_character(others[i].id, others[i].name, "");
}

static void list_models(void)
{
    s32 i;

    sModelCount = 0;
    sExport.model = -1;
    switch (sKind)
    {
    case KIND_CHARACTERS:
        list_characters();
        break;
    case KIND_WEAPONS:
        for (i = 0; i < ARRAY_COUNT(gWeaponModels); i++)
        {
            const char *name = weapon_select_get_name(i);
            Entry *entry;
            char *line;

            if (!gWeaponModels[i] || !name)
                continue;
            entry = &sModels[sModelCount++];
            *entry = (Entry){ .id = i, .prop = gWeaponModels[i], .weapon = true };
            snprintf(entry->name, sizeof(entry->name), "%s", name);
            line = strchr(entry->name, '\n');
            if (line)
                *line = ' ';
        }
        break;
    case KIND_PROPS:
        for (i = 0; i < ARRAY_COUNT(gModelList); i++)
        {
            Entry *entry;

            /* Shared geometry still has a separate replacement for each number. */
            if ((gModelList[i] == NULL) || (gModelList[i]->vertex_info == NULL) || (getSkeleton(MODELLIST + i) != NULL))
                continue;
            entry = &sModels[sModelCount];
            *entry = (Entry){ .id = MODELLIST + i, .prop = gModelList[i] };
            snprintf(entry->name, sizeof(entry->name), "%d", entry->id);
            sPropLabels[sModelCount++] = entry->name;
        }
        break;
    }
    sPlaying.model = -1;
    show_model(0);
}

static Anim *shown_anim(void)
{
    if (sPage != PAGE_ANIMS)
        return sModels[sModel].idle;
    return (sAnimCount > 0) ? anim_at(sAnims[sAnim]) : NULL;
}

static s16 shown_frame(const Anim *anim)
{
    s32 count = anim_frames(anim);

    return MIN(sTick % (count + (anim_plays_once(anim) ? END_HOLD_TICKS : 0)), count - 1);
}

static void draw_limb(const Entry *entry, Anim *anim, s16 frame, s16 index)
{
    const Skeleton *skeleton = entry->body;
    Mtx *placed = model_next_matrix();
    f32 matrix[4][4];
    s16 i;

    if (placed == NULL)
        return;

    pose_frame_matrix(skeleton, anim, frame, index, matrix);
    guMtxF2L(matrix, placed);
    gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    if (skeleton->model_list[index] != NULL)
    {
        if (entry->replacement != 0)
            replacements_draw_limb(entry->id, index, skeleton->model_list[index], entry->replacement - 1, -1);
        else
            drawModel(skeleton->model_list[index]);
    }
    for (i = 0; i < SKELETON_JOINT_COUNT(skeleton); i++)
        if (JOINT_PARENT(&SKELETON_JOINTS(skeleton)[i]) == index)
            draw_limb(entry, anim, frame, i);
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);
}

static void extend_point(Extent *extent, f32 x, f32 y, f32 z, f32 matrix[4][4])
{
    f32 placed[3];

    grMtxXFMF(matrix, x, y, z, &placed[0], &placed[1], &placed[2]);
    vec3_grow_bounds(extent->low, extent->high, placed, !extent->measured);
    extent->turnRadius = MAX(extent->turnRadius, sqrtf((placed[0] * placed[0]) + (placed[1] * placed[1])));
    extent->measured = true;
}

static void extend_box(Extent *extent, const f32 low[3], const f32 high[3], f32 matrix[4][4])
{
    f32 point[3];
    s16 corner;

    for (corner = 0; corner < BOX_CORNERS; corner++)
    {
        vec3_box_corner(low, high, corner, point);
        extend_point(extent, point[0], point[1], point[2], matrix);
    }
}

static void extend_model(Extent *extent, ModelInfo *model, f32 matrix[4][4])
{
    const ModelVertex *vertex;
    s32 i, count;

    if ((model == NULL) || (model->vertex_info == NULL))
        return;

    loadModel(model);
    vertex = (const ModelVertex *)model->vertex_info->ramaddr;
    count = model->vertex_size / (s32)sizeof(*vertex);
    for (i = 0; i < count; i++)
        extend_point(extent, vertex[i].x, vertex[i].y, vertex[i].z, matrix);
    if (count == 0)
    {
        f32 low[3] = { model->xmin, model->ymin, model->zmin };
        f32 high[3] = { model->xmax, model->ymax, model->zmax };

        extend_box(extent, low, high, matrix);
    }
}

static void extend_replacement(Extent *extent, const Model *model, f32 matrix[4][4])
{
    f32 low[3], high[3];

    if (model == NULL)
        return;
    model_get_bounds(model, low, high);
    extend_box(extent, low, high, matrix);
}

static void extend_limb(Extent *extent, const Skeleton *skeleton, Anim *anim, s16 frame, s16 index, f32 parent[4][4],
                        s32 preview)
{
    f32 matrix[4][4];
    s16 i;

    pose_frame_matrix(skeleton, anim, frame, index, matrix);
    guMtxCatF(matrix, parent, matrix);
    /* A rotated limb box can extend beyond the actual mesh. Fit both versions together
       so even a texture-only replacement cannot move the preview camera. */
    extend_model(extent, skeleton->model_list[index], matrix);
    if (preview >= 0)
    {
        extend_replacement(extent, replacements_preview_part(preview, index), matrix);
        if ((index == LIMB_HEAD) && (SKELETON_KIND(skeleton) == SKELETON_HUMAN))
            extend_replacement(extent, replacements_preview_part(preview, -1), matrix);
    }
    for (i = 0; i < SKELETON_JOINT_COUNT(skeleton); i++)
        if (JOINT_PARENT(&SKELETON_JOINTS(skeleton)[i]) == index)
            extend_limb(extent, skeleton, anim, frame, i, matrix, preview);
}

static void extend_unposed(Extent *extent, s32 model, f32 matrix[4][4])
{
    if (sModels[model].expansionPak)
    {
        f32 low[3], high[3];

        expansionpak_get_bounds(low, high);
        extend_box(extent, low, high, matrix);
    }
    else
        extend_model(extent, sModels[model].prop, matrix);
    if (sModels[model].replacement != 0)
        extend_replacement(extent, replacements_get_shown_model(sModels[model].replacement - 1), matrix);
}

static void layout_size(s32 model, f32 matrix[4][4], Extent *box, f32 size[3])
{
    s16 axis;

    memset(box, 0, sizeof(*box));
    extend_unposed(box, model, matrix);
    for (axis = 0; axis < 3; axis++)
        size[axis] = box->high[axis] - box->low[axis];
}

static void lay_out(s32 model, f32 layout[4][4])
{
    Extent box;
    f32 turn[4][4];
    f32 size[3];

    guMtxIdentF(layout);
    if (sModels[model].weapon)
        memcpy(layout, sOnItsSide, sizeof(sOnItsSide));

    layout_size(model, layout, &box, size);
    if (size[2] < MIN(size[0], size[1]) * FLAT_SIDE_RATIO)
    {
        memcpy(turn, sStandUp, sizeof(turn));
        guMtxCatF(layout, turn, layout);
        layout_size(model, layout, &box, size);
    }
    if (size[0] < size[1] * FLAT_SIDE_RATIO)
    {
        memcpy(turn, sQuarterTurn, sizeof(turn));
        guMtxCatF(layout, turn, layout);
        layout_size(model, layout, &box, size);
    }
    layout[3][0] -= (box.low[0] + box.high[0]) / 2;
    layout[3][1] -= (box.low[1] + box.high[1]) / 2;
}

static void measure(Extent *extent, s32 model, Anim *anim)
{
    Skeleton *skeleton = sModels[model].body;
    s32 frames = (anim != NULL) ? anim_frames(anim) : 1;
    s32 frame;

    memset(extent, 0, sizeof(*extent));
    if (skeleton == NULL)
    {
        lay_out(model, extent->layout);
        extend_unposed(extent, model, extent->layout);
        extent->maxFrameHeight = extent->high[2] - extent->low[2];
        return;
    }
    guMtxIdentF(extent->layout);
    for (frame = 0; frame < frames; frame++)
    {
        Extent shown;

        memset(&shown, 0, sizeof(shown));
        extend_limb(&shown, skeleton, anim, frame, 0, extent->layout, sModels[model].replacement - 1);
        if (shown.measured)
        {
            vec3_grow_bounds(extent->low, extent->high, shown.low, !extent->measured);
            vec3_grow_bounds(extent->low, extent->high, shown.high, false);
        }
        extent->turnRadius = MAX(extent->turnRadius, shown.turnRadius);
        extent->maxFrameHeight = MAX(extent->maxFrameHeight, shown.high[2] - shown.low[2]);
        extent->measured = extent->measured || shown.measured;
    }
}

static const Extent *extent_of(s32 model, Anim *anim)
{
    /* Share the pair's layout and camera. Keep the original-only fit separate until
       a pack that started disabled loads its models for the first time. */
    if (sModels[model].preview && (model == PREVIEW_ORIGINAL) &&
        (replacements_get_shown_model(sModels[PREVIEW_REPLACEMENT].replacement - 1) != NULL))
        model = PREVIEW_REPLACEMENT;

    if (anim == sModels[model].idle)
    {
        Extent *extent = &sModels[model].extent;

        if (!extent->measured)
            measure(extent, model, anim);
        return extent;
    }
    if ((model != sPlaying.model) || (anim != sPlaying.anim))
    {
        measure(&sPlaying.extent, model, anim);
        sPlaying.model = model;
        sPlaying.anim = anim;
    }
    return &sPlaying.extent;
}

/* how far the eye must be from the centre for a point at this offset to fall inside the frame */
static f32 distance_for(const f32 offset[3], f32 tiltCos, f32 tiltSin, f32 wide, f32 high)
{
    f32 deeper = (offset[1] * tiltCos) + (offset[2] * tiltSin);
    f32 rise = (offset[2] * tiltCos) - (offset[1] * tiltSin);

    return MAX(fabsf(offset[0]) / wide, fabsf(rise) / high) - deeper;
}

static void to_upright(f32 x, f32 y, f32 z, f32 point[3])
{
    s16 axis;

    for (axis = 0; axis < 3; axis++)
        point[axis] = (x * sUpright[0][axis]) + (y * sUpright[1][axis]) + (z * sUpright[2][axis]);
}

static f32 frame_slope(void)
{
    return tanf((FIELD_OF_VIEW_DEGREES / 2) * RADIANS_PER_DEGREE) / FIT_MARGIN;
}

static void set_view(const f32 centre[3], f32 away, f32 radius, f32 tilt, View *view)
{
    s16 axis;

    for (axis = 0; axis < 3; axis++)
        view->at[axis] = centre[axis];
    view->eye[0] = centre[0];
    view->eye[1] = centre[1] - (away * cosf(tilt * RADIANS_PER_DEGREE));
    view->eye[2] = centre[2] - (away * sinf(tilt * RADIANS_PER_DEGREE));
    view->closest = MAX((away - radius) * NEAREST_SHARE, NEAREST_MIN);
    view->farthest = MAX((away + radius) * FARTHEST_SHARE, view->closest * FARTHEST_SHARE);
}

/* a model that turns is fitted as the cylinder it sweeps, so it stays in the frame at every angle */
static void frame_fitted(const Extent *extent, f32 aspect, bool turning, f32 tilt, View *view)
{
    f32 points[TURN_SAMPLES * 2][3];
    f32 high = frame_slope();
    f32 tiltCos = cosf(tilt * RADIANS_PER_DEGREE);
    f32 tiltSin = sinf(tilt * RADIANS_PER_DEGREE);
    f32 low[3], top[3], centre[3], offset[3], point[3];
    f32 away = 0.0f;
    f32 radius = 0.0f;
    s32 count = turning ? TURN_SAMPLES * 2 : BOX_CORNERS;
    s32 corner, axis;

    for (corner = 0; corner < count; corner++)
    {
        f32 around = ((corner / 2) * 2 * (f32)PI) / TURN_SAMPLES;
        f32 z = (corner & 1) ? extent->high[2] : extent->low[2];

        if (turning)
            to_upright(extent->turnRadius * cosf(around), extent->turnRadius * sinf(around), z, points[corner]);
        else
        {
            vec3_box_corner(extent->low, extent->high, corner, point);
            to_upright(point[0], point[1], point[2], points[corner]);
        }
        vec3_grow_bounds(low, top, points[corner], corner == 0);
    }
    for (axis = 0; axis < 3; axis++)
        centre[axis] = (low[axis] + top[axis]) / 2;

    for (corner = 0; corner < count; corner++)
    {
        for (axis = 0; axis < 3; axis++)
            offset[axis] = points[corner][axis] - centre[axis];
        radius = MAX(radius, sqrtf((offset[0] * offset[0]) + (offset[1] * offset[1]) + (offset[2] * offset[2])));
        away = MAX(away, distance_for(offset, tiltCos, tiltSin, high * aspect, high));
    }
    set_view(centre, away, radius, tilt, view);
}

static f32 height_to_duke(s32 model)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sHeightsToDuke); i++)
        if (sHeightsToDuke[i].picnum == sModels[model].id)
            return sHeightsToDuke[i].scale;
    return 1.0f;
}

static void frame_standing(s32 model, const Extent *extent, f32 tilt, View *view)
{
    f32 height = extent_of(sDuke, sModels[sDuke].idle)->maxFrameHeight * height_to_duke(model);
    f32 ground = extent->low[2];
    f32 centre[3];

    to_upright(0.0f, 0.0f, ground + (height / 2), centre);
    set_view(centre, (height / 2) / frame_slope(), MAX(height / 2, extent->turnRadius), tilt, view);
}

static void draw_entry(s32 model, Anim *anim, Mtx *window, f32 aspect, f32 yaw, f32 tilt, bool turning)
{
    const Extent *extent = extent_of(model, anim);
    Skeleton *skeleton = sModels[model].body;
    Mtx *projection, *viewing, *placed;
    View view;
    u16 norm;

    if (!extent->measured)
        return;
    if (turning && (skeleton != NULL) && !sModels[model].preview && (sModels[model].idle != NULL))
        frame_standing(model, extent, tilt, &view);
    else
        frame_fitted(extent, aspect, turning, tilt, &view);

    projection = model_next_matrix();
    viewing = model_next_matrix();
    placed = model_next_matrix();
    if (placed == NULL)
        return;

    guPerspective(projection, &norm, FIELD_OF_VIEW_DEGREES, aspect, view.closest, view.farthest, 1.0f);
    guLookAt(viewing, view.eye[0], view.eye[1], view.eye[2], view.at[0], view.at[1], view.at[2], 0.0f, 0.0f, -1.0f);
    gSPMatrix(gpDisplayList++, window, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gpDisplayList++, projection, G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);
    gSPMatrix(gpDisplayList++, viewing, G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);
    gSPPerspNormalize(gpDisplayList++, norm);

    setModelDrawMode();
    gDPSetCycleType(gpDisplayList++, G_CYC_2CYCLE);
    gDPSetRenderMode(gpDisplayList++, G_RM_PASS, G_RM_AA_ZB_TEX_EDGE2);
    gSPClearGeometryMode(gpDisplayList++, G_FOG | G_CULL_BACK);
    gDPSetEnvColor(gpDisplayList++, 0xFF, 0xFF, 0xFF, 0xFF);
    gSPSetLights2(gpDisplayList++, sLights);

    grPosition(placed, 0.0f, UPRIGHT_DEGREES, -yaw, 1.0f, 0.0f, 0.0f, 0.0f);
    gSPMatrix(gpDisplayList++, placed, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    if (skeleton != NULL)
        draw_limb(&sModels[model], anim, (anim != NULL) ? shown_frame(anim) : 0, 0);
    else
    {
        Mtx *laid = model_next_matrix();
        f32 layout[4][4];

        if (laid != NULL)
        {
            memcpy(layout, extent->layout, sizeof(layout));
            guMtxF2L(layout, laid);
            gSPMatrix(gpDisplayList++, laid, G_MTX_NOPUSH | G_MTX_MUL | G_MTX_MODELVIEW);
            if (sModels[model].replacement != 0)
                model_draw(replacements_get_shown_model(sModels[model].replacement - 1), -1, 0.0f);
            else if (sModels[model].expansionPak)
                expansionpak_draw_original();
            else
            {
                gibcap_draw(sModels[model].id);
                drawModel(sModels[model].prop);
            }
        }
    }
    gSPPopMatrix(gpDisplayList++, G_MTX_MODELVIEW);

    gSPMatrix(gpDisplayList++, &gpDynamic->projection, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gpDisplayList++, &gpDynamic->viewing, G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);
    gSPPerspNormalize(gpDisplayList++, gPerspNorm);
    gSPClearGeometryMode(gpDisplayList++, G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gpDisplayList++, G_CULL_BACK);
}

static void draw_stage(s32 shown, Mtx *window, f32 aspect)
{
    draw_entry(sModel, shown_anim(), window, aspect, sYaw, sTilt, true);
}

static void draw_tile(s32 shown, Mtx *window, f32 aspect)
{
    draw_entry(shown, sModels[shown].idle, window, aspect, 0.0f, 0.0f, false);
}

static bool has_stage(void)
{
    return (sModelCount > 0) && ((sPage >= PAGE_MODEL) || ((sPage == PAGE_MODELS) && (sKind != KIND_PROPS)));
}

static void draw_details(void)
{
    const char *lines[DETAIL_LINES];
    Anim *anim = (sPage == PAGE_ANIMS) ? shown_anim() : NULL;
    s32 count = 0;

    if (!has_stage())
        return;
    if (sPage == PAGE_MODELS)
    {
        lines[count++] = sIdText;
        if (sDetail[0])
            lines[count++] = sDetail;
    }
    if (anim != NULL)
    {
        snprintf(sFrame, sizeof(sFrame), "FRAME %d OF %d", shown_frame(anim) + 1, anim_frames(anim));
        lines[count++] = anim_original(sAnims[sAnim]) ? "ORIGINAL" : "OVERCLOCKED";
        lines[count++] = sFrame;
        lines[count++] = anim_plays_once(anim) ? "PLAYS ONCE" : "LOOPS";
    }
    if (sPage == PAGE_MODEL)
    {
        lines[count++] = sLevels;
        menukit_show_scene(draw_stage, lines, count);
    }
    else
        menukit_show_stage(draw_stage, lines, count);
}

static bool can_open(void)
{
    if (sPage == PAGE_KINDS)
        return true;
    return (sPage == PAGE_MODELS) && (sKind == KIND_PROPS ? (sModelCount > 0) : (sAnimCount > 0));
}

static bool can_play(void)
{
    return (sPage == PAGE_ANIMS) && (shown_anim() != NULL);
}

static s32 chosen_index(void)
{
    return (sPage == PAGE_KINDS) ? sKind : (sPage == PAGE_ANIMS) ? sAnim : sModel;
}

static void draw_rows(void)
{
    s32 i;

    switch (sPage)
    {
    case PAGE_KINDS:
        for (i = 0; i < KIND_COUNT; i++)
            menukit_add_action(sKinds[i].name, false);
        break;
    case PAGE_MODELS:
        if (sKind == KIND_PROPS)
            menukit_add_tiles(draw_tile, sPropLabels, sModelCount, sModel);
        else if (sKind == KIND_CHARACTERS)
        {
            for (i = 0; i < sModelCount; i++)
                menukit_add_numbered_item(sModels[i].id, sModels[i].name);
        }
        else
        {
            for (i = 0; i < sModelCount; i++)
                menukit_add_item(sModels[i].name, false);
        }
        if (sModelCount == 0)
            menukit_add_line("NOTHING TO SHOW");
        break;
    case PAGE_ANIMS:
        for (i = 0; i < sAnimCount; i++)
            menukit_add_item(sLabels[i], false);
        if (sAnimCount == 0)
            menukit_add_item("NO ANIMATIONS", true);
        break;
    default:
        break;
    }
}

static bool can_export(void)
{
    return has_stage() && (sPage != PAGE_ANIMS);
}

static f32 stick_turn(s32 forward, s32 backward)
{
    f32 push = input_action_value(forward) - input_action_value(backward);

    return (fabsf(push) > STICK_DEADZONE) ? push * STICK_TURN_DEGREES : 0.0f;
}

static void turn_stage(const MenuPointer *pointer)
{
    sYaw += (pointer->dragX * DRAG_TURN_DEGREES) + stick_turn(ACT_MENU_TURN_RIGHT, ACT_MENU_TURN_LEFT);
    sTilt += (pointer->dragY * DRAG_TURN_DEGREES) + stick_turn(ACT_MENU_TILT_DOWN, ACT_MENU_TILT_UP);
    sTilt = CLAMP(sTilt, -TILT_DEGREES_MAX, TILT_DEGREES_MAX);
}

static void reset_spin(bool vehicle)
{
    sYaw = vehicle ? 65.0f : 0.0f;
    sTilt = vehicle ? 18.0f : 0.0f;
}

static void select_row(s32 row)
{
    if (row == chosen_index())
        return;

    playSfx(SOUND_MENU_MOVE);
    sTick = 0;
    if (sPage == PAGE_KINDS)
        sKind = row;
    else if (sPage == PAGE_MODELS)
        show_model(row);
    else
        sAnim = row;
    reset_spin((sPage == PAGE_MODELS) && sModels[sModel].body && !sModels[sModel].idle);
}

static void turn_page(Page page)
{
    playSfx((page > sPage) ? SOUND_MENU_ACCEPT : SOUND_MENU_REFUSE);
    if ((sPage == PAGE_KINDS) && (page == PAGE_MODELS))
        list_models();
    if (page == PAGE_MODEL)
        placed_describe_levels(sModels[sModel].id, false, sLevels, sizeof(sLevels));
    reset_spin(false);
    sPage = page;
    if (sKind == KIND_PROPS)
        viewerkit_grid_typing(page == PAGE_MODELS);
    sAnim = 0;
    sTick = 0;
    sPaused = false;
    menukit_reset_scroll();
}

static void step_frame(s32 by)
{
    const Anim *anim = shown_anim();

    playSfx(SOUND_MENU_MOVE);
    sTick = menukit_wrap(shown_frame(anim), anim_frames(anim), by);
}

static void browse_kinds(const MenuPointer *pointer, MenuPresses pressed, bool confirmed)
{
    s32 hovered = pointer->row - MENUKIT_TITLE_ROWS;
    s32 step;

    if ((hovered >= 0) && (hovered < KIND_COUNT))
    {
        select_row(hovered);
        confirmed = confirmed || pointer->pressed;
    }
    else if ((step = menukit_vertical_step(pressed)) != 0)
        select_row(menukit_wrap(sKind, KIND_COUNT, step));
    if (confirmed)
        turn_page(PAGE_MODELS);
}

static void browse_list(const MenuPointer *pointer, MenuPresses pressed, bool confirmed)
{
    s32 hovered = pointer->row - MENUKIT_TITLE_ROWS;
    s32 step;

    if (pointer->pressed && (hovered >= 0) && (hovered < sModelCount))
    {
        confirmed = (hovered == sModel);
        select_row(hovered);
    }
    else if ((sModelCount > 0) && ((step = menukit_vertical_step(pressed)) != 0))
        select_row(menukit_wrap(sModel, sModelCount, step));
    if (confirmed && can_open())
        turn_page(PAGE_ANIMS);
}

static void browse_anims(const MenuPointer *pointer, MenuPresses pressed, bool confirmed, s32 clicked)
{
    s32 hovered = pointer->row - MENUKIT_TITLE_ROWS;
    s32 step;

    if (pointer->pressed && (hovered >= 0) && (hovered < sAnimCount))
        select_row(hovered);
    else if ((sAnimCount > 0) && ((step = menukit_vertical_step(pressed)) != 0))
        select_row(menukit_wrap(sAnim, sAnimCount, step));
    else if (can_play() && confirmed)
    {
        playSfx(SOUND_MENU_ACCEPT);
        sPaused = !sPaused;
    }
    else if (can_play() && sPaused && (pressed & MENU_PRESS_LEFT))
        step_frame(-1);
    else if (can_play() && sPaused && ((pressed & MENU_PRESS_RIGHT) || (clicked == BUTTON_STEP)))
        step_frame(1);
}

void viewer_open(const Menu *menu)
{
    sPage = PAGE_KINDS;
    sKind = KIND_CHARACTERS;
    sExport.hold = (MenuHold){ 0 };
    reset_spin(false);
    grPositionF(sUpright, 0.0f, UPRIGHT_DEGREES, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
}

bool viewer_is_menu(const Menu *menu)
{
    return menu == &gMenuModelViewer;
}

void viewer_draw(const char *title, f32 flip, u8 glow)
{
    MenuButton buttons[MENUKIT_BUTTONS_MAX];
    char heading[LABEL_LENGTH + 8];
    s32 count = 0;

    gpVertexN64 = sVertices;
    if ((sPage == PAGE_MODELS) && (sKind == KIND_CHARACTERS))
    {
        buttons[count] = sAnimations;
        if (!can_open())
            buttons[count].id = MENUKIT_NO_BUTTON;
        count++;
    }
    else if (can_open())
        buttons[count++] = sSelect;
    if ((sPage == PAGE_MODELS) && (sKind == KIND_PROPS) && (sModelCount > 0))
        buttons[count++] = gViewerPage;
    if (can_play())
    {
        buttons[count++] = sPaused ? sPlay : sPause;
        buttons[count] = sStep;
        if (!sPaused)
            buttons[count].id = MENUKIT_NO_BUTTON;
        count++;
    }
    if (can_export())
    {
        buttons[count] = sExportButton;
        buttons[count++].filled = menukit_get_held(&sExport.hold);
    }
    buttons[count++] = sBack;

    menukit_begin(chosen_index() + MENUKIT_TITLE_ROWS, flip, glow);
    if ((sPage != PAGE_KINDS) && (sKind == KIND_CHARACTERS))
        menukit_use_compact_text();
    if (sPage == PAGE_ANIMS)
    {
        snprintf(heading, sizeof(heading), "%d  %s", sModels[sModel].id, sModels[sModel].actor);
        menukit_add_header(heading);
    }
    else if (sPage == PAGE_MODEL)
        menukit_add_header(sModels[sModel].name);
    else
        menukit_add_header((sPage == PAGE_KINDS) ? title : sKinds[sKind].name);
    draw_details();
    menukit_list_begin();
    draw_rows();
    menukit_list_end();
    if ((sKind == KIND_PROPS) && (sPage == PAGE_MODELS))
        menukit_set_status(viewerkit_grid_hint());
    if (can_export() && (sExport.model == sModel))
        menukit_set_status(sExport.report);
    menukit_add_buttons(buttons, count);
    menukit_end();
}

bool viewer_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    const MenuPointer *pointer = input.pointer;
    s32 clicked = input.clicked;

    input.declined |= clicked == BUTTON_BACK;
    input.confirmed |= clicked == BUTTON_CONFIRM;
    if (!can_play() || !sPaused)
        sTick++;
    if (has_stage())
        turn_stage(pointer);
    if (menukit_hold(&sExport.hold, pointer, ACT_MENU_EXPORT, BUTTON_EXPORT, can_export()))
    {
        bool wrote = export_item(sKinds[sKind].list, sModels[sModel].id, sExport.report, sizeof(sExport.report));

        sExport.model = sModel;
        viewerkit_report_export(wrote, sExport.report);
    }
    if ((sPage == PAGE_MODELS) && (sKind == KIND_PROPS))
    {
        if (sModelCount > 0)
            select_row(viewerkit_step_grid(&input, pressed, sModel, sPropLabels, sModelCount));
        if (input.declined)
            turn_page(PAGE_KINDS);
        else if (input.confirmed && (sModelCount > 0))
            turn_page(PAGE_MODEL);
    }
    else if (input.declined)
    {
        if (sPage == PAGE_KINDS)
            return true;
        turn_page((sPage == PAGE_ANIMS) ? PAGE_MODELS : sPage - 1);
    }
    else if (sPage == PAGE_KINDS)
        browse_kinds(pointer, pressed, input.confirmed);
    else if (sPage == PAGE_MODELS)
        browse_list(pointer, pressed, input.confirmed);
    else if (sPage == PAGE_ANIMS)
        browse_anims(pointer, pressed, input.confirmed, clicked);
    return false;
}

/* Keep both versions for the selected row. Switching keeps the angle and animation time.
   Extras rebuilds its own list on entry and uses Duke's height for comparison there only. */
void viewer_select_preview(s32 replacement)
{
    ReplacementTarget target = replacements_target(replacement);
    Skeleton *body = getSkeleton(target.picnum);

    sModels[PREVIEW_ORIGINAL] = (Entry){ .id = target.picnum, .body = body, .idle = anim_idle(body),
                                         .prop = target.model, .preview = true, .weapon = target.weapon,
                                         .expansionPak = target.expansionPak };
    sModels[PREVIEW_REPLACEMENT] = sModels[PREVIEW_ORIGINAL];
    sModels[PREVIEW_REPLACEMENT].replacement = replacement + 1;
    sTick = 0;
    reset_spin(body && !sModels[PREVIEW_ORIGINAL].idle);
    if (target.expansionPak)
    {
        sYaw = 25.0f;
        sTilt = 30.0f;
    }
    grPositionF(sUpright, 0.0f, UPRIGHT_DEGREES, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
}

void viewer_turn_preview(const MenuPointer *pointer)
{
    sTick++;
    turn_stage(pointer);
}

static void draw_preview(s32 shown, Mtx *window, f32 aspect)
{
    gpVertexN64 = sVertices;
    draw_entry(sModel, sModels[sModel].idle, window, aspect, sYaw, sTilt, true);
}

MenuStage viewer_preview(bool replacement)
{
    const Entry *original = &sModels[PREVIEW_ORIGINAL];

    sModel = replacement ? PREVIEW_REPLACEMENT : PREVIEW_ORIGINAL;
    if (replacement && (replacements_get_shown_model(sModels[sModel].replacement - 1) == NULL))
        return NULL;
    if (!replacement && !original->expansionPak && (sModels[sModel].body == NULL) &&
        ((original->prop == NULL) || (original->prop->vertex_info == NULL)))
        return NULL;
    return extent_of(sModel, sModels[sModel].idle)->measured ? draw_preview : NULL;
}

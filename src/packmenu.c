#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/audio.h"
#include "static/tileinfo.h"

#include "configfile.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "menukit.h"
#include "packs.h"
#include "replacements.h"
#include "textures.h"
#include "viewer.h"
#include "packmenu.h"

enum { TOGGLE, EXPAND, COLLAPSE, HIGHER, LOWER, BACK };

typedef struct {
    char name[PACK_NAME_LENGTH];
    s32 listed;
    bool expanded, open[PACK_SKYBOX_FIRST];
} Group;

typedef struct {
    s32 pack;
    s32 model, picture; /* -1 when the row has no corresponding preview */
    MenuBranch branch;
    s32 depth;
} Row;

static u8 sCursor;
static MenuItem sTitle[] = { MENU_TITLE_ITEM("REPLACEMENTS") };
Menu gMenuReplacements = { ARRAY_COUNT(sTitle), sTitle, 0, 0, &sCursor };

/* Groups hold only presentation state, indexed by launch ID. Row.pack follows editable priority. */
static Group *sGroups;
static Row *sRows;
static s32 sCount, sSelected;
static char sSummary[32];

static Group *group_of(s32 pack)
{
    return &sGroups[packs_content(pack)->id];
}

static void name_groups(void)
{
    s32 i, j;

    for (i = 0; i < packs_count(); i++)
    {
        Group *group = group_of(i);
        const PackContent *content = packs_content(i);
        char *letter;

        strcpy(group->name, packs_name(i));
        font_to_capitals(group->name);
        for (letter = group->name; *letter; letter++)
            if (*letter == '_')
                *letter = ' ';
        for (j = content->first; j < content->first + content->count; j++)
            if (replacements_is_listed(j))
            {
                replacements_distinguish_label(i, j);
                group->listed++;
            }
    }

    /* Keep underscores wherever replacing them would hide the difference between two folders. */
    for (i = 0; i < packs_count(); i++)
    {
        Group *group = group_of(i);
        bool duplicate = false;

        for (j = i + 1; j < packs_count(); j++)
            if (strcmp(group->name, group_of(j)->name) == 0)
            {
                duplicate = true;
                strcpy(group_of(j)->name, packs_name(j));
                font_to_capitals(group_of(j)->name);
            }
        if (duplicate || (group->name[strspn(group->name, " ")] == 0))
        {
            strcpy(group->name, packs_name(i));
            font_to_capitals(group->name);
        }
    }
}

static void select_row(s32 index)
{
    const Row *row = &sRows[index];

    sSelected = index;
    if (row->model >= 0)
        viewer_select_preview(row->model);
}

static void list_rows(s32 selectPack, s32 selectHeading)
{
    s32 i, j;

    sCount = 0;
    for (i = 0; i < packs_count(); i++)
    {
        const PackContent *content = packs_content(i);
        const Group *group = group_of(i);
        bool expand = content->mixed && (group->listed || content->pictureCount);
        MenuBranch branch = !expand ? MENU_SINGLE : group->expanded ? MENU_EXPANDED : MENU_COLLAPSED;

        if (i == selectPack)
            sSelected = sCount;
        sRows[sCount++] = (Row){ i, (!expand && group->listed) ? content->first : -1, -1, branch, 0 };
        for (j = 0; j < PACK_PICTURES; j++)
        {
            int parent = packs_picture_parent(j);

            if (!packs_has_picture(content, j))
                continue;
            if (branch == MENU_SINGLE)
                sRows[sCount - 1].picture = j;
            else if (branch == MENU_EXPANDED)
            {
                if (j == PACK_CHAPTERS || j == PACK_SKYBOXES)
                {
                    if ((i == selectPack) && (j == selectHeading))
                        sSelected = sCount;
                    sRows[sCount++] = (Row){ i, -1, j, group->open[j] ? MENU_EXPANDED : MENU_COLLAPSED, 1 };
                }
                else if (parent >= 0 && packs_has_picture(content, parent))
                {
                    if (group->open[parent])
                        sRows[sCount++] = (Row){ i, -1, j, MENU_SINGLE, 2 };
                }
                else
                    sRows[sCount++] = (Row){ i, -1, j, MENU_SINGLE, 1 };
            }
        }
        if (branch != MENU_EXPANDED)
            continue;
        for (j = content->first; j < content->first + content->count; j++)
            if (replacements_is_listed(j))
                sRows[sCount++] = (Row){ i, j, -1, MENU_SINGLE, 1 };
    }
}

bool packmenu_is_menu(const Menu *menu)
{
    return menu == &gMenuReplacements;
}

void packmenu_open(const Menu *menu)
{
    if (packs_count() == 0)
        return;
    if (sGroups == NULL)
    {
        sGroups = calloc(packs_count(), sizeof(*sGroups));
        sRows = calloc((1 + PACK_PICTURES) * (size_t)packs_count() + replacements_count(), sizeof(*sRows));
        if ((sRows == NULL) || (sGroups == NULL))
        {
            free(sGroups);
            free(sRows);
            sGroups = NULL;
            sRows = NULL;
            return;
        }
        name_groups();
        list_rows(0, -1);
    }
    select_row(sSelected);
}

static bool checked(const Row *row)
{
    if (!row->depth)
        return packs_enabled(row->pack) && ((row->model < 0) || replacements_is_on(row->model));
    return (row->model >= 0) ? replacements_is_on(row->model)
                             : packs_content(row->pack)->pictures[row->picture].enabled;
}

static bool inactive(const Row *row)
{
    return (row->depth && !packs_enabled(row->pack)) ||
           ((row->depth == 2) && !packs_content(row->pack)->pictures[packs_picture_parent(row->picture)].enabled);
}

static bool toggle(const Row *row)
{
    if (row->depth)
        return (row->model >= 0) ? replacements_toggle(row->model) : packs_toggle_picture(row->pack, row->picture);
    return (row->model >= 0) ? packs_toggle_single(row->pack, row->model) : packs_toggle(row->pack);
}

static void draw_summary(const Row *row)
{
    const PackContent *content = packs_content(row->pack);
    const Group *group = group_of(row->pack);
    bool preview = (row->model >= 0) || ((row->picture >= 0) && (row->branch == MENU_SINGLE));
    bool replacement = checked(row) && !inactive(row);
    const Picture *picture = NULL;
    MenuStage stage = NULL;
    const char *lines[5];
    s32 count = 0;

    if (preview)
    {
        if (row->picture >= 0)
        {
            const PackPicture *source = &content->pictures[row->picture];

            picture = textures_preview(source, replacement);
            if (source->tileIndex >= 0)
                snprintf(sSummary, sizeof(sSummary), "TILE %d", gTileInfo[source->tileIndex].tile);
            else if ((row->picture == PACK_LEVELS) || packs_is_skybox(row->picture))
                snprintf(sSummary, sizeof(sSummary), "MAP %d", source->map);
            else
                strcpy(sSummary, packs_picture_label(row->picture));
        }
        else
        {
            stage = viewer_preview(replacement);
            replacements_describe_target(row->model, sSummary, sizeof(sSummary));
        }
        if (stage || picture)
            lines[count++] = replacement ? "REPLACEMENT" : "ORIGINAL";
        else
            lines[count++] = replacement ? "UNAVAILABLE" : "NO ORIGINAL";
        lines[count++] = sSummary;
        if (packs_is_skybox(row->picture))
            lines[count++] = content->pictures[row->picture].is3d ? "3D SKYBOX" : "2D SKYBOX";
    }
    else if (row->picture == PACK_CHAPTERS)
    {
        snprintf(sSummary, sizeof(sSummary), "%d PICTURE%s", content->chapterCount,
                 (content->chapterCount == 1) ? "" : "S");
        lines[count++] = sSummary;
    }
    else if (row->picture == PACK_SKYBOXES ||
             (!row->depth && !group->listed && content->skyboxCount && content->skyboxCount == content->pictureCount))
    {
        snprintf(sSummary, sizeof(sSummary), "%d SKYBOX%s", content->skyboxCount,
                 (content->skyboxCount == 1) ? "" : "ES");
        lines[count++] = sSummary;
    }
    else if (!row->depth)
    {
        bool tiles = content->pictures[PACK_TILES].path[0] != 0;

        if (group->listed)
        {
            snprintf(sSummary, sizeof(sSummary), "%d MODEL%s", group->listed, (group->listed == 1) ? "" : "S");
            lines[count++] = sSummary;
        }
        if (tiles)
            lines[count++] = "TEXTURES";
        if (content->pictureCount > tiles + content->skyboxCount)
            lines[count++] = "INTERFACE";
        if (content->skyboxCount)
            lines[count++] = "SKYBOXES";
    }

    if (!configUseReplacements)
        lines[count++] = "REPLACEMENTS DISABLED";
    else if (!packs_enabled(row->pack) && (row->depth || (row->model >= 0)))
        lines[count++] = "PACK DISABLED";
    else if (inactive(row))
        lines[count++] = packs_is_skybox(row->picture) ? "SKYBOXES DISABLED" : "CHAPTER ART DISABLED";
    else if (stage && replacement)
    {
        s32 packId = replacements_overridden_by(row->model);

        if ((packId >= 0) || (packId == REPLACEMENT_MULTIPLE_PACKS))
        {
            lines[count++] = "OVERRIDDEN BY";
            lines[count++] = (packId == REPLACEMENT_MULTIPLE_PACKS) ? "MULTIPLE PACKS" : sGroups[packId].name;
        }
    }
    if (preview)
        menukit_show_preview(stage, picture, lines, count);
    else
        menukit_show_side(NULL, false, lines, count);
}

static void add_hints(const Row *row)
{
    bool pack = row && !row->depth;
    bool open = row && (row->branch == MENU_COLLAPSED);
    bool close = row && ((row->branch == MENU_EXPANDED) || row->depth);
    const MenuButton alternate = { { open ? ACT_MENU_LEFT : ACT_MENU_RIGHT, MENUKIT_NO_ACTION },
                                   open ? "CLOSE" : "OPEN" };
    MenuButton buttons[] = {
        { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "TOGGLE", (row && !inactive(row)) ? TOGGLE : MENUKIT_NO_BUTTON },
        { { open ? ACT_MENU_RIGHT : ACT_MENU_LEFT, MENUKIT_NO_ACTION },
          open ? "OPEN" : "CLOSE",
          open    ? EXPAND
          : close ? COLLAPSE
                  : MENUKIT_NO_BUTTON,
          .alternate = &alternate },
        { { ACT_MENU_HIGHER, MENUKIT_NO_ACTION }, "RAISE", (pack && row->pack > 0) ? HIGHER : MENUKIT_NO_BUTTON },
        { { ACT_MENU_LOWER, MENUKIT_NO_ACTION },
          "LOWER",
          (pack && row->pack + 1 < packs_count()) ? LOWER : MENUKIT_NO_BUTTON },
        { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", BACK },
    };

    if (row == NULL)
        menukit_add_buttons(&buttons[ARRAY_COUNT(buttons) - 1], 1);
    else
        menukit_add_buttons(buttons, ARRAY_COUNT(buttons));
}

void packmenu_draw(const char *title, f32 flip, u8 glow)
{
    const Row *selected = sCount ? &sRows[sSelected] : NULL;
    s32 i;

    menukit_begin(selected ? sSelected + MENUKIT_TITLE_ROWS : MENUKIT_NO_ROW, flip, glow);
    menukit_use_compact_text();
    menukit_add_header(title);
    if (selected)
        draw_summary(selected);
    else
        menukit_show_preview(NULL, NULL, NULL, 0);
    menukit_list_begin();
    if (selected == NULL)
        menukit_add_line(packs_count() ? "OUT OF MEMORY" : "NO PACKS INSTALLED");
    for (i = 0; i < sCount; i++)
    {
        const Row *row = &sRows[i];
        const char *name = !row->depth         ? group_of(row->pack)->name
                           : (row->model >= 0) ? replacements_get_label(row->model)
                                               : packs_picture_label(row->picture);

        menukit_add_ticked(name, checked(row), row->branch, row->depth, inactive(row));
    }
    menukit_list_end();
    if (packs_save_failed())
        menukit_set_status("CHANGE NOT SAVED");
    add_hints(selected);
    menukit_end();
}

bool packmenu_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    const MenuPointer *pointer = input.pointer;
    s32 clicked = input.clicked;
    s32 hovered = pointer->row - MENUKIT_TITLE_ROWS;
    s32 step = menukit_vertical_step(pressed);
    bool higher = (input.pageStep < 0) || (clicked == HIGHER);
    bool lower = (input.pageStep > 0) || (clicked == LOWER);
    bool confirm = input.confirmed || (clicked == TOGGLE);
    const Row *row;
    bool expand, collapse;
    s32 pack;

    if (input.declined || (clicked == BACK))
        return true;
    if (sCount == 0)
        return false;
    if (pointer->pressed && (hovered >= 0) && (hovered < sCount))
    {
        confirm = (hovered == sSelected) || (pointer->cell == MENU_BRANCH_SWITCH);
        if (hovered != sSelected)
        {
            select_row(hovered);
            if (pointer->cell < 0)
                playSfx(SOUND_MENU_MOVE);
        }
        if (pointer->cell == MENU_BRANCH_ARROW)
        {
            clicked = (sRows[sSelected].branch == MENU_EXPANDED) ? COLLAPSE : EXPAND;
            confirm = false;
        }
    }
    else if (step)
    {
        select_row(menukit_wrap(sSelected, sCount, step));
        playSfx(SOUND_MENU_MOVE);
        return false;
    }
    else if ((higher || lower || menukit_horizontal_step(pressed)) && menukit_reveal_cursor())
        return false;
    row = &sRows[sSelected];
    pack = row->pack;
    expand = (row->branch == MENU_COLLAPSED) && ((pressed & MENU_PRESS_RIGHT) || (clicked == EXPAND));
    collapse = (row->depth || (row->branch == MENU_EXPANDED)) && ((pressed & MENU_PRESS_LEFT) || (clicked == COLLAPSE));
    if (row->model >= 0)
        viewer_turn_preview(pointer);
    if (confirm)
    {
        bool saved = !inactive(row) && toggle(row);

        playSfx(saved ? SOUND_MENU_ACCEPT : SOUND_MENU_REFUSE);
    }
    else if (expand || collapse)
    {
        s32 heading = -1;

        if (row->depth == 2)
            heading = packs_picture_parent(row->picture);
        else if (row->depth && (expand || row->branch == MENU_EXPANDED))
            heading = row->picture;
        if (heading >= 0)
            group_of(pack)->open[heading] = expand;
        else
            group_of(pack)->expanded = expand;
        list_rows(pack, heading);
        playSfx(SOUND_MENU_MOVE);
    }
    else if (!row->depth && (higher != lower))
    {
        s32 delta = higher ? -1 : 1;

        if ((pack + delta >= 0) && (pack + delta < packs_count()))
        {
            bool saved = packs_move(pack, delta);

            list_rows(pack + delta, -1);
            playSfx(saved ? SOUND_MENU_MOVE : SOUND_MENU_REFUSE);
        }
    }
    return false;
}

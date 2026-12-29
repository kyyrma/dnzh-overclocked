#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>

#include "imgui.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_opengl3.h"

#include "campaign.h"
#include "cheats.h"
#include "configfile.h"
#include "demo.h"
#include "devtool.h"
#include "fast3d/gfx_sdl.h"
#include "fast3d/gl_api.h"
#include "levels.h"
#include "options.h"
#include "debugmenu.h"

static bool sOpen;
static bool sConfirmUnlock;

static void heading(const char *label)
{
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(147, 221, 161, 255));
    ImGui::SeparatorText(label);
    ImGui::PopStyleColor();
}

static void draw_option(int page, int entry)
{
    OptionRow row;

    if (!options_get_row(page, entry, &row))
        return;
    if (row.kind == OPTION_SECTION)
    {
        heading(row.label);
        return;
    }

    ImGui::PushID(entry);
    ImGui::BeginDisabled(row.disabled);
    if (row.kind == OPTION_SWITCH)
    {
        bool on = row.value != 0;

        if (ImGui::Checkbox(row.label, &on))
            options_set_value(page, entry, on);
    }
    else
    {
        float width = ImGui::GetContentRegionAvail().x;
        float labelWidth = width * .50f;

        ImGui::AlignTextToFramePadding();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + labelWidth);
        if (row.kind == OPTION_SLIDER)
            ImGui::Text("%s  %s", row.label, options_slider_amount(page, entry));
        else
            ImGui::TextUnformatted(row.label);
        ImGui::PopTextWrapPos();
        ImGui::SameLine(labelWidth + ImGui::GetStyle().ItemSpacing.x);
        ImGui::SetNextItemWidth(-1);
        if (row.kind == OPTION_SLIDER)
        {
            if (ImGui::SliderInt("##value", &row.value, 0, row.count - 1, ""))
                options_set_value(page, entry, row.value);
        }
        else if (ImGui::BeginCombo("##value", row.choices[row.value]))
        {
            for (int choice = 0; choice < row.count; choice++)
            {
                if (ImGui::Selectable(row.choices[choice], choice == row.value))
                {
                    options_set_value(page, entry, choice);
                    break;
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

static void draw_options(void)
{
    if (ImGui::IsWindowAppearing())
        options_open();
    else
        options_tick();

    for (int page = 0; page < options_page_count(); page++)
    {
        int count;
        const char *title = options_get_page(page, &count);

        if ((title == NULL) || !ImGui::CollapsingHeader(title))
            continue;

        ImGui::PushID(page);
        for (int entry = 0; entry < count; entry++)
            draw_option(page, entry);
        ImGui::PopID();
    }
}

static void draw_inspector(void)
{
    char place[DEVTOOL_PLACE_LENGTH], target[160];
    static char report[256];
    static int previous = -1;
    static bool wasModel;
    bool model;
    int picnum = devtool_inspect(target, sizeof(target), &model);

    SDL_strupr(target);
    heading("TARGET");
    if (previous != picnum || wasModel != model)
        report[0] = 0;
    previous = picnum;
    wasModel = model;
    if (target[0])
    {
        ImGui::TextWrapped("%s", target);
        if (picnum >= 0 && ImGui::Button(model ? "EXPORT ORIGINAL MODEL" : "EXPORT ORIGINAL TEXTURE"))
        {
            devtool_export_original(picnum, model, report, sizeof(report));
            SDL_strupr(report);
        }
        if (report[0])
            ImGui::TextWrapped("%s", report);
    }
    else
        ImGui::TextWrapped("AIM AT A MODEL OR SURFACE IN 1ST PERSON, THEN PRESS F2.");

    devtool_describe_place(place, sizeof(place));
    if (place[0])
    {
        heading("PLAYER POSITION");
        ImGui::TextWrapped("%s", place);
        if (ImGui::Button("COPY POSITION"))
            ImGui::SetClipboardText(place);
    }
}

static void draw_levels(void)
{
    static int chosen = -1;
    int playing = levels_get_playing();
    bool canLoad = levels_can_load() && !demo_holds_settings();

    if (ImGui::IsWindowAppearing() || chosen < 0)
        chosen = playing >= 0 ? playing : 0;
    if (playing >= 0)
        ImGui::TextWrapped("PLAYING MAP %d  %s", playing, levels_get_name(playing));

    if (ImGui::BeginListBox("##levels", ImVec2(-1, 10 * ImGui::GetTextLineHeightWithSpacing())))
    {
        for (int level = 0; level < levels_get_count(); level++)
        {
            char label[64];

            snprintf(label, sizeof(label), "MAP %2d   %s", level, levels_get_name(level));
            if (ImGui::Selectable(label, level == chosen, ImGuiSelectableFlags_AllowDoubleClick))
            {
                chosen = level;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && canLoad)
                    levels_request_load(chosen);
            }
            if (level == chosen)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndListBox();
    }
    ImGui::BeginDisabled(!canLoad);
    if (ImGui::Button("LOAD MAP"))
        levels_request_load(chosen);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Text("MAP %d", chosen);
}

static void draw_cheats(void)
{
    for (int i = 0; i < cheats_get_count(); i++)
    {
        bool on = cheats_is_on(i);

        if (ImGui::Checkbox(cheats_get_name(i), &on))
            cheats_set_on(i, on);
    }

    heading("EQUIPMENT");
    ImGui::BeginDisabled(!cheats_can_give());
    for (int i = 0; i < cheats_get_give_count(); i++)
    {
        if (ImGui::Button(cheats_get_give_name(i), ImVec2(-1, 0)))
            cheats_give(i);
    }
    ImGui::EndDisabled();
    if (!cheats_can_give())
        ImGui::TextWrapped("START A SINGLE-PLAYER GAME TO USE THESE CHEATS.");

    heading("CAMPAIGN");
    static bool failed;

    if (campaign_is_complete())
        ImGui::TextUnformatted("ALL LEVELS COMPLETED");
    else if (demo_protects_progress() || demo_holds_settings())
        ImGui::TextUnformatted("UNAVAILABLE DURING DEMOS");
    else if (sConfirmUnlock)
    {
        ImGui::TextWrapped("PERMANENTLY UNLOCK ALL LEVELS?");
        if (ImGui::Button("CANCEL"))
            sConfirmUnlock = false;
        ImGui::SameLine();
        if (ImGui::Button("UNLOCK ALL LEVELS"))
        {
            failed = !campaign_unlock();
            sConfirmUnlock = false;
        }
    }
    else
    {
        if (ImGui::Button("UNLOCK ALL LEVELS"))
            sConfirmUnlock = true;
        if (failed)
            ImGui::TextWrapped("COULD NOT SAVE CAMPAIGN PROGRESS");
    }
}

void debugmenu_shutdown(void)
{
    if (!ImGui::GetCurrentContext())
        return;
    if (ImGui::GetIO().BackendRendererUserData)
        ImGui_ImplOpenGL3_Shutdown();
    if (ImGui::GetIO().BackendPlatformUserData)
        ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
}

void debugmenu_init(void)
{
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(12, 10);
    style.FramePadding = ImVec2(7, 5);
    style.ItemSpacing = ImVec2(8, 6);
    style.FrameRounding = style.WindowRounding = 3;
    ImVec4 *color = style.Colors;
    color[ImGuiCol_WindowBg] = ImColor(27, 30, 32, 247);
    color[ImGuiCol_Border] = ImColor(74, 80, 83);
    color[ImGuiCol_TitleBgActive] = ImColor(41, 58, 51);
    color[ImGuiCol_FrameBg] = ImColor(50, 55, 59);
    color[ImGuiCol_Tab] = color[ImGuiCol_Header] = ImColor(44, 49, 52);
    color[ImGuiCol_TabSelected] = color[ImGuiCol_Button] = ImColor(33, 85, 92);
    color[ImGuiCol_TabHovered] = color[ImGuiCol_ButtonHovered] = color[ImGuiCol_HeaderHovered] =
        color[ImGuiCol_FrameBgHovered] = ImColor(44, 101, 109);
    color[ImGuiCol_ButtonActive] = color[ImGuiCol_HeaderActive] = color[ImGuiCol_FrameBgActive] = ImColor(34, 123, 136);
    color[ImGuiCol_CheckMark] = color[ImGuiCol_SliderGrab] = ImColor(105, 227, 236);
    if (!ImGui_ImplSDL2_InitForOpenGL(SDL_GL_GetCurrentWindow(), SDL_GL_GetCurrentContext()) ||
        !ImGui_ImplOpenGL3_Init(GLSL_VERSION) || !ImGui_ImplOpenGL3_CreateDeviceObjects())
    {
        fprintf(stderr, "Could not initialize the menu renderer.\n");
        debugmenu_shutdown();
        exit(EXIT_FAILURE);
    }
}

bool debugmenu_process_event(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN && event->key.keysym.sym == SDLK_F2)
    {
        if (!event->key.repeat)
        {
            if (!sOpen && demo_holds_settings())
                return true;
            sOpen = !sOpen;
            if (!sOpen)
                configfile_save();
            sConfirmUnlock = false;
            ImGui::GetIO().ClearEventsQueue();
            ImGui::GetIO().ClearInputKeys();
            ImGui::GetIO().ClearInputMouse();
            gfx_apply_menu_open();
        }
        return true;
    }

    if (!sOpen)
        return false;

    ImGui_ImplSDL2_ProcessEvent(event);

    return event->type == SDL_KEYDOWN || event->type == SDL_TEXTINPUT || event->type == SDL_MOUSEMOTION ||
           event->type == SDL_MOUSEWHEEL || event->type == SDL_MOUSEBUTTONDOWN || event->type == SDL_MOUSEBUTTONUP;
}

bool debugmenu_is_open(void)
{
    return sOpen;
}

void debugmenu_draw(void)
{
    if (!sOpen)
        return;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    ImVec2 area = ImGui::GetIO().DisplaySize;
    float font = area.y >= 1800 ? 24 : area.y >= 1080 ? 18 : area.y >= 720 ? 15 : 13;
    ImGui::PushFont(nullptr, font);
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(27 * font, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(area.x - 24, area.y - 24));
    if (ImGui::Begin("DEVELOPER TOOLS", nullptr, ImGuiWindowFlags_NoResize) && ImGui::BeginTabBar("tools"))
    {
        static const struct {
            const char *title;
            void (*draw)();
        } tabs[] = {
            { "SETTINGS", draw_options },
            { "INSPECTOR", draw_inspector },
            { "LEVELS", draw_levels },
            { "CHEATS", draw_cheats },
        };

        for (const auto &tab : tabs)
        {
            if (ImGui::BeginTabItem(tab.title))
            {
                if (tab.draw != draw_cheats)
                    sConfirmUnlock = false;
                ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(area.x, area.y - 8 * font));
                if (ImGui::BeginChild(tab.title, ImVec2(0, 0), ImGuiChildFlags_AutoResizeY))
                    tab.draw();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    ImGui::PopFont();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

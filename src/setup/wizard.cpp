#include "setup.h"
#include "oc_version.h"
#include "classic.h"
#include "debugmenu.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl2.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <vector>

namespace setup {
#ifdef OC_SETUP_MEDIA
static const string Game = "Duke Nukem: Zero Hour™";
#else
static const string Game = "Duke Nukem: Zero Hour (TM)";
#endif
static const string Title = Game + " Overclocked";
static const string Caption = Title + " Setup " OC_VERSION;
static const string Prompt = "Select your original US Nintendo 64 ROM.";
static const string Browse = "&Browse...";
static const string Next = "&Next >";

static string size_text(uintmax_t bytes)
{
    char buffer[48];
    if (!bytes)
        return "0 MB";
    snprintf(buffer, sizeof(buffer), "%.1f MB", double(bytes) / (1024 * 1024));
    return buffer;
}

enum class Page { Rom, Packs, Progress, Done };
enum class Action { None, Next, Back, Browse, Archive, Folder, Install, Cancel, Dismiss, Exit, Finish, Lock };
struct Button {
    string label;
    Action action;
};
struct Dialog {
    string title, message, detail;
    std::vector<Button> buttons;
    const char *icon = "warn32";
    int width = 344;
    bool open() const
    {
        return !buttons.empty();
    }
};
static const Button Cancel{ "Cancel", Action::Dismiss }, Retry{ "Retry", Action::Install },
    Pick{ "Browse...", Action::Browse }, Close{ "Close", Action::Exit };

struct Wizard : Classic {
    SDL_Window *window;
    bool (*load)();
    Plan plan;
    Page page = plan.configured ? Page::Packs : Page::Rom;
    Action action = Action::None;
    Dialog dialog;
    char rom[ROM_PATH_LENGTH]{};
    bool play = true, fatal = false;
    int result = 2, row = 0;
    Progress progress;
    std::future<Plan> scan;
    std::future<Archives> check;
    std::future<Error> job;
    Path dropped;

    Wizard(float scale, SDL_Window *window, bool (*load)()) : Classic(scale), window(window), load(load)
    {
        begin();
    }

    void begin()
    {
        if (!lock_folder(true))
        {
            dialog = { "Setup",
                       Title + " is running.",
                       "Close the game, then click Retry.",
                       { { "Retry", Action::Lock }, { "Cancel", Action::Exit } },
                       "info32" };
            return;
        }
        scan = std::async(std::launch::async, discover, plan, std::cref(progress.stop));
    }

    bool busy() const
    {
        return scan.valid() || check.valid();
    }
    bool cancel_locked() const
    {
        return job.valid() && (progress.stop || progress.gate == Gate::CancelLocked);
    }

    void select_rom(const Path &path)
    {
        string text = utf8(path);
        if (text.size() < sizeof(rom))
            SDL_strlcpy(rom, text.c_str(), sizeof(rom));
    }

    void validate()
    {
        string path = rom;
        if (path.size() >= 2 && path.front() == '"' && path.back() == '"')
            path = path.substr(1, path.size() - 2);
        switch (rom_import(path.c_str()))
        {
        case ROM_OK:
            plan.rom = from_utf8(path);
            page = Page::Packs;
            break;
        case ROM_WRONG:
            dialog = { "ROM",
                       "This ROM is for a different game or region.",
                       "Select the US ROM for " + Game + ".",
                       { Pick, Cancel } };
            break;
        case ROM_INCOMPLETE:
            dialog = { "ROM", "The ROM is incomplete.", "The US ROM should be 32 MB.", { Pick, Cancel } };
            break;
        case ROM_INVALID:
            dialog = { "ROM",
                       "Setup could not verify " + shorten(utf8(from_utf8(path).filename()), 163) + ".",
                       "Select an unmodified US ROM.",
                       { Pick, Cancel } };
            break;
        default:
            dialog = { "ROM Location",
                       "Setup cannot open " + shorten(path, 181) + ".",
                       "The ROM may have moved. Click Retry, or click Browse to select another ROM.",
                       { { "Retry", Action::Next }, Pick, Cancel },
                       "warn32",
                       374 };
        }
    }

    void inspect_selection(const Path &path)
    {
        check = std::async(std::launch::async, inspect, path, std::cref(progress.stop));
    }

    void start()
    {
        page = Page::Progress;
        progress.done = 0;
        progress.percent = 0;
        progress.pack = -1;
        progress.gate = Gate::Open;
        progress.task = plan.configured ? Task::Open : Task::Copy;
        job = std::async(std::launch::async, install, std::cref(plan), std::ref(progress), load);
    }

    void report(Error error)
    {
        int i = progress.pack;
        if (progress.stop)
            error = Error::Cancelled;
        else if (error != Error::None)
        {
            discard_selection();
            page = Page::Packs;
        }
        switch (error)
        {
        case Error::None:
            page = Page::Done;
            break;
        case Error::Cancelled:
            result = 0;
            break;
        case Error::Load:
            fatal = true;
            dialog = {
                "Game files", "Setup could not load the game files.", "Run Setup again with -setup.", { Close }, "bad32"
            };
            break;
        case Error::Invalid:
            dialog = { "Install Packs",
                       "Setup could not install " + shorten(utf8(plan.packs[i].archive.path.filename()), 160) + ".",
                       "Choose another ZIP or uncheck " + string(catalog[i].name) + ".",
                       { Pick, Cancel } };
            break;
        case Error::Space:
        {
            std::error_code ec;
            auto space = fs::space(plan.folder, ec);
            dialog = { "Disk Space",
                       "There is not enough space in the game folder.",
                       "Space available: " + (ec ? "Unavailable" : size_text(space.available)) +
                           "\n\nFree some space or select fewer packs.",
                       { Retry, Cancel },
                       "warn32",
                       365 };
            break;
        }
        case Error::Write:
            dialog = { "Game folder",
                       "Setup cannot write to the game folder:\n" + shorten(utf8(plan.folder), 292),
                       "Move the game folder to a writable location and run Setup there, or change its permissions and "
                       "click Retry.",
                       { Retry, Cancel },
                       "bad32",
                       384 };
            break;
        }
    }

    void update()
    {
        using namespace std::chrono_literals;
        if (dialog.open())
            return;
        try
        {
            if (scan.valid() && scan.wait_for(0s) == std::future_status::ready)
            {
                plan = scan.get();
                if (!rom[0])
                    select_rom(plan.rom);
                for (int i = 0; i < Count; i++)
                    if (!plan.packs[i].installed)
                    {
                        row = i;
                        break;
                    }
                if (plan.interrupted)
                    dialog = { "Resume Setup",
                               "Setup was interrupted before it could finish.",
                               "Review your packs. Browse again for any ZIPs you added separately.",
                               { { "Resume", Action::Dismiss }, { "Exit Setup", Action::Exit } },
                               "ask32" };
            }
            if (check.valid() && check.wait_for(0s) == std::future_status::ready)
            {
                auto archives = check.get();
                bool found = false;
                for (int i = 0; i < Count; ++i)
                {
                    if (archives[i].path.empty())
                        continue;
                    auto &p = plan.packs[i];
                    if (!p.installed && p.archive.path.empty())
                        p.checked = catalog[i].standard;
                    p.archive = std::move(archives[i]);
                    if (!found)
                        row = i;
                    found = true;
                }
                if (!found)
                    dialog = { "Open Packs",
                               "Setup could not open any packs.",
                               "Select a pack ZIP or a folder of ZIPs.",
                               { Pick, Cancel } };
            }
            if (job.valid() && job.wait_for(0s) == std::future_status::ready)
                report(job.get());
            if (!busy() && !dropped.empty() && !dialog.open())
            {
                if (page == Page::Rom)
                    select_rom(dropped);
                else if (page == Page::Packs)
                    inspect_selection(dropped);
                dropped.clear();
            }
        } catch (const std::exception &e)
        {
            SDL_Log("Setup: %s", e.what());
            if (page == Page::Progress)
                report(Error::Write);
            else
                dialog = { "Open Packs",
                           "Setup could not read the selected files.",
                           "Click Browse to select another pack.",
                           { Pick, Cancel } };
        }
    }

    void act()
    {
        if (action == Action::None)
            return;
        Action event = action;
        if (dialog.open() && event != Action::Exit && progress.gate == Gate::Paused)
            progress.gate = Gate::Open;
        action = Action::None;
        dialog = {};
        switch (event)
        {
        case Action::Lock:
            begin();
            break;
        case Action::Next:
            validate();
            break;
        case Action::Back:
            page = Page::Rom;
            break;
        case Action::Browse:
            if (page == Page::Rom)
            {
                auto path = browse(window, Picker::Rom);
                if (!path.empty())
                    select_rom(path);
            }
            else
                dialog = { "Open Packs",
                           "Select a pack ZIP or a folder of ZIPs.",
                           "Keep each pack in its original ZIP.",
                           { { "Folder...", Action::Folder }, { "ZIP...", Action::Archive }, Cancel },
                           "info32" };
            break;
        case Action::Folder:
        case Action::Archive:
        {
            Path path = browse(window, event == Action::Folder ? Picker::Folder : Picker::Archive);
            if (!path.empty())
                inspect_selection(path);
            break;
        }
        case Action::Install:
            start();
            break;
        case Action::Cancel:
            if (page == Page::Done)
                result = 0;
            else if (!cancel_locked())
            {
                bool copying = page == Page::Progress;
                Gate expected = Gate::Open;
                if (copying && !progress.gate.compare_exchange_strong(expected, Gate::Paused))
                    break;
                dialog = { "Exit Setup",
                           copying           ? "Exit Setup now? You can resume later."
                           : plan.configured ? "Discard your changes and exit Setup?"
                                             : "Exit Setup before it finishes?",
                           copying           ? ""
                           : plan.configured ? "Your current game files and settings will be kept."
                                             : "Setup will open again the next time you start the game.",
                           { { "Continue Setup", Action::Dismiss }, { "Exit Setup", Action::Exit } },
                           "ask32" };
            }
            break;
        case Action::Exit:
            if (plan.interrupted && !job.valid())
                discard_selection();
            progress.stop = true;
            if (!job.valid())
                result = fatal ? -1 : 0;
            break;
        case Action::Finish:
            result = page == Page::Done && play ? 1 : 0;
            break;
        default:
            break;
        }
    }

    bool shortcut(ImGuiKey key) const
    {
        return enabled && ImGui::GetIO().KeyAlt && ImGui::IsKeyPressed(key, false);
    }

    void footer(Action go, const string &caption, bool ready, bool back, bool cancel = true)
    {
        if (back && button(304, 365, 77, "< &Back", false, page != Page::Packs || busy()))
            action = Action::Back;
        if (button(cancel ? 381 : 466, 365, 77, caption, true, !ready) ||
            (enabled && ready &&
             ((ImGui::IsKeyPressed(ImGuiKey_Enter, false) &&
               (!ImGui::GetIO().NavVisible || ImGui::GetIO().WantTextInput)) ||
              shortcut(go == Action::Next      ? ImGuiKey_N
                       : go == Action::Install ? ImGuiKey_I
                                               : ImGuiKey_F))))
            action = go;
        if (cancel && button(466, 365, 77, "Cancel", false, cancel_locked()))
            action = Action::Cancel;
    }

    void welcome()
    {
        int y = plan.lost ? 123 : 189;
        if (plan.lost)
        {
            sidebar("chapter_1_night", .47f, .47f);
            label(186, 38, "ROM Location", Heading);
            label(186, 74, Prompt);
        }
        else
        {
            sidebar("chapter_1", .51f, .49f);
            label(186, 37, "Welcome to", Welcome);
            label(186, 57, Game, Welcome);
            label(186, 77, "Overclocked Setup", Welcome);
            label(186, 114, "Setup will install the game and any packs you select.");
            label(186, 140, Prompt);
        }
        group(186, y - 20, 353, 74, "ROM");
        inset(198, y - 2, 249, 21);
        box(200, y, 245, 17, White);
        ImGui::SetCursorScreenPos(point(202, y + 2));
        ImGui::SetNextItemWidth(241 * scale);
        ImGui::BeginDisabled(!enabled);
        ImGui::InputText("##ROM", rom, sizeof(rom), ImGuiInputTextFlags_AutoSelectAll);
        ImGui::EndDisabled();
        if (enabled && !ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V))
        {
            if (char *text = SDL_GetClipboardText())
            {
                SDL_strlcpy(rom, text, sizeof(rom));
                SDL_free(text);
            }
        }
        if (button(452, y - 3, 76, Browse) || shortcut(ImGuiKey_B))
            action = Action::Browse;
        label(198, y + 26, "ROM formats: .z64, .v64, .n64 and .rom");
        picture("folder32", 186, y + 69, 32);
        label(225, y + 69, "Game folder", Bold);
        label(225, y + 86, shorten(utf8(plan.folder), 314));
        label(186, 328, plan.lost ? "Click Next to review your packs." : "Setup will copy your ROM here.");
        footer(Action::Next, Next, rom[0] && !busy(), true);
    }

    void packs()
    {
        if (plan.configured)
            sidebar("chapter_3", .46f, .52f);
        else
            sidebar("chapter_2", .46f, .52f);
        label(186, 38, "Select Packs", Heading);
        bool installed = false, available = false, selected = false, missing = false;
        uintmax_t space = 0;
        for (auto &p : plan.packs)
        {
            installed |= p.installed;
            available |= !p.installed && !p.archive.path.empty();
            missing |= p.archive.path.empty();
            if (p.checked)
            {
                selected = true;
                space += p.archive.space;
            }
        }
        label(186, 63,
              installed ? "Check a pack to reinstall it."
                        : "Choose packs to install.",
              Regular, Black, 353);
        if (busy())
            label(186, 78, "Checking packs...");
        else if (missing)
            label(186, 78, "Browse for a ZIP if a box is unavailable.");
        inset(186, 97, 353, 150);
        box(188, 99, 349, 146, White);
        int start = 188;
        for (int end : { 385, 463, 537 })
        {
            box(start, 99, end - start, 16, Face);
            edge(start, 99, end - start, 16, White, Gray);
            start = end;
        }
        label(193, 101, "Pack");
        right(458, 101, "Status");
        right(532, 101, "Size");
        for (int i = 0; i < Count; i++)
        {
            auto &p = plan.packs[i];
            int y = 116 + i * 16;
            ImGui::PushID(i);
            bool toggle = item("Check", 193, y + 2, 13, 13, busy(), false);
            bool clicked = item("Pack", 206, y, 330, 16, busy());
            bool focused = enabled && !busy() && ImGui::IsItemFocused();
            toggle |= focused && ImGui::IsKeyPressed(ImGuiKey_Space, false);
            if (clicked || toggle || (focused && ImGui::GetIO().NavVisible))
                row = i;
            bool locked = p.archive.path.empty();
            if (toggle && !locked)
                p.checked = !p.checked;
            ImGui::PopID();
            ImU32 color = locked ? Gray : Black;
            checkbox(193, y + 2, p.checked, locked);
            bool focus = row == i;
            if (focus)
                box(212, y + 1, width(catalog[i].name) + 6, 14, Navy);
            label(215, y + 2, catalog[i].name, Regular, focus ? White : color);
            string state = p.installed ? (p.checked ? "Reinstall" : "Installed")
                           : locked    ? (busy() ? "" : "Unavailable")
                           : p.checked ? "Install"
                                       : "";
            right(458, y + 2, state, Regular, p.checked ? color : Gray);
            if (!locked)
                right(532, y + 2, size_text(p.archive.space), Regular, color);
        }
        if (selected)
            label(186, 257, "Space for packs: " + size_text(space));
        group(186, 285, 353, 41, catalog[row].name);
        label(196, 297, catalog[row].description, Regular, Black, 333);
        if (button(397, 252, 68, selected ? "&Clear All" : "&Select All", false, (!selected && !available) || busy()) ||
            (!busy() && shortcut(selected ? ImGuiKey_C : ImGuiKey_S)))
            for (auto &p : plan.packs)
                p.checked = !selected && !p.installed && !p.archive.path.empty();
        if (button(471, 252, 68, Browse, false, busy()) || (!busy() && shortcut(ImGuiKey_B)))
            action = Action::Browse;
        const auto &path = plan.packs[row].archive.path;
        if (!path.empty())
            label(186, 332, shorten(utf8(path), 353));
        if (plan.configured && !selected && !plan.interrupted)
            footer(Action::Finish, "&Finish", !busy(), false, false);
        else
            footer(Action::Install, "&Install", !busy(), !plan.configured);
    }

    void installing()
    {
        Task task = progress.task;
        int i = progress.pack, percent = progress.percent;
        if (task == Task::Copy)
            sidebar("chapter_3", .46f, .52f);
        else
            sidebar("chapter_4", .84f, .50f);
        label(186, 38, "Setup Progress", Heading);
        label(186, 69, "Setup is installing the selected files in your game folder.");
        const char *names[] = { "Copying ROM", "Opening pack", "Installing pack", "Saving changes",
                                "Loading game files" };
        label(186, 104, names[int(task)], Bold);
        string file;
        if (task == Task::Copy)
            file = utf8(plan.rom.filename());
        else if (i >= 0 && task < Task::Save)
            file = utf8(plan.packs[i].archive.path.filename());
        label(186, 121, shorten(file, 353));
        int count = plan.configured ? 2 : 3;
        for (auto &p : plan.packs)
            count += p.checked;
        int total = std::min(100, (100 * progress.done + percent) / count);
        bar(186, "Overall progress", total);
        if (i >= 0 && task == Task::Install)
            bar(253, catalog[i].name, percent);
        picture("folder16", 186, 296, 16);
        label(210, 298, shorten(utf8(plan.folder), 328));
        if (task == Task::Save)
            label(186, 328, "Please wait while Setup finishes saving your changes.");
        footer(Action::Next, Next, false, true);
    }

    void done()
    {
        sidebar("chapter_5", .94f, .53f);
        picture("ok32", 186, 40, 32);
        label(227, 46, plan.configured ? "Changes Saved" : "Setup Complete", Heading);
        label(186, 87, plan.configured ? "Setup has installed the selected packs." : "The game is ready to play.");
        int installed = 0;
        for (auto &p : plan.packs)
            installed += p.installed || p.checked;
        group(186, 126, 353, 74, "Game folder");
        picture("folder16", 199, 145, 16);
        label(223, 146, shorten(utf8(plan.folder), 302));
        label(199, 172, "Packs");
        right(525, 172,
              installed ? std::to_string(installed) + " of " + std::to_string(Count) + " installed" : "None installed",
              Bold);
        if (item("Play", 186, 219, 340, 16) || shortcut(ImGuiKey_P))
            play = !play;
        checkbox(186, 220, play);
        label(205, 220, "Play " + Title + " now");
        box(205, 231, width("P"), 1, Black);
        if (installed != Count)
            label(186, 328, "To install additional packs, run Overclocked with -setup.");
        footer(Action::Finish, "&Finish", true, false, false);
    }

    void modal(bool esc)
    {
        ImGui::PushID("Dialog");
        int w = dialog.width;
        auto height = [&](const string &s) {
            return int(std::ceil(ImGui::CalcTextSize(s.c_str(), nullptr, false, (w - 76) * scale).y / scale));
        };
        int lines = height(dialog.message);
        int h = std::max(124, 107 + lines + (dialog.detail.empty() ? 0 : height(dialog.detail)));
        int x = (556 - w) / 2, y = (400 - h) / 2;
        box(x + 3, y + 3, w, h, IM_COL32(0, 0, 0, 65));
        if (frame(x, y, w, h, dialog.title, true, true) || esc)
            action = fatal || dialog.buttons.front().action == Action::Lock ? Action::Exit : Action::Dismiss;
        picture(dialog.icon, x + 16, y + 38, 32);
        label(x + 62, y + 38, dialog.message, Regular, Black, w - 76);
        label(x + 62, y + 50 + lines, dialog.detail, Regular, Black, w - 76);
        int total = -6;
        for (auto &b : dialog.buttons)
            total += std::max(72, width(b.label) + 16) + 6;
        int bx = x + (w - total) / 2;
        for (auto &b : dialog.buttons)
        {
            int bw = std::max(72, width(b.label) + 16);
            bool primary = &b == &dialog.buttons.front();
            if (button(bx, y + h - 35, bw, b.label, primary) ||
                (primary && ImGui::IsKeyPressed(ImGuiKey_Enter, false) && !ImGui::GetIO().NavVisible))
                action = b.action;
            bx += bw + 6;
        }
        ImGui::PopID();
    }

    void paint(bool close)
    {
        draw = ImGui::GetWindowDrawList();
        origin = ImGui::GetWindowPos();
        bool esc = close || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        enabled = !dialog.open();
        if (frame(0, 0, 556, 400, Caption, enabled, !cancel_locked()) || (esc && enabled && !cancel_locked()))
            action = Action::Cancel;
        edge(13, 354, 530, 2, Gray, White);
        switch (page)
        {
        case Page::Rom:
            welcome();
            break;
        case Page::Packs:
            packs();
            break;
        case Page::Progress:
            installing();
            break;
        case Page::Done:
            done();
            break;
        }
        if (dialog.open())
        {
            enabled = true;
            modal(esc);
        }
    }
};

struct Desktop {
    SDL_Window *window;
    SDL_Rect work{}, panel{};
    SDL_Point grab{};
    bool backdrop = true, dragging = false;
    float scale = 1.f;

    void place()
    {
        int display = SDL_GetWindowDisplayIndex(window);
        if (SDL_GetDisplayUsableBounds(display, &work) != 0 && SDL_GetDisplayBounds(display, &work) != 0)
            work = { 0, 0, 800, 600 };

        // Favor half steps to keep bitmap lettering sharp.
        float factor = std::min(work.w / 800.f, work.h / 600.f);
        scale = std::clamp(std::floor(factor * 2.f) / 2.f, 1.f, 3.f);
#ifdef _WIN32
        float dpi;
        if (SDL_GetDisplayDPI(display, nullptr, &dpi, nullptr) == 0)
            scale = std::max(scale, std::round(dpi / 24.f) / 4.f);
#endif
        scale = std::min({ scale, work.w / 556.f, work.h / 400.f });
        panel.w = int(std::round(556 * scale));
        panel.h = int(std::round(400 * scale));
        int x = (work.w - panel.w) / 2, y = (work.h - panel.h) / 2;
        panel.x = backdrop ? x : 0;
        panel.y = backdrop ? y : 0;
        dragging = false;
        SDL_SetWindowSize(window, backdrop ? work.w : panel.w, backdrop ? work.h : panel.h);
        SDL_SetWindowPosition(window, work.x + x - panel.x, work.y + y - panel.y);
    }

    void input(const SDL_Event &event, Wizard &ui)
    {
        if (event.type == SDL_MOUSEBUTTONUP ||
            (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST))
            dragging = false;
        if (ui.dialog.open())
            return;
        bool toggle = event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_F11;
        if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT)
        {
            grab = { event.button.x - panel.x, event.button.y - panel.y };
            dragging = grab.x >= 0 && grab.x < 531 * scale && grab.y >= 0 && grab.y < 23 * scale;
            toggle = dragging && event.button.clicks == 2;
        }
        if (toggle)
        {
            backdrop = !backdrop;
            place();
            ui.scale = scale;
        }
        else if (dragging && event.type == SDL_MOUSEMOTION && (event.motion.state & SDL_BUTTON_LMASK))
        {
            if (backdrop)
            {
                panel.x = std::clamp(event.motion.x - grab.x, 0, work.w - panel.w);
                panel.y = std::clamp(event.motion.y - grab.y, 0, work.h - panel.h);
            }
            else
            {
                int x, y;
                SDL_GetGlobalMouseState(&x, &y);
                SDL_SetWindowPosition(window, x - grab.x, y - grab.y);
            }
        }
    }

    void paint(const Classic &ui) const
    {
        if (backdrop)
        {
            ui.background();
            auto *draw = ImGui::GetBackgroundDrawList();
            float x = panel.x + 3 * scale, y = panel.y + 3 * scale;
            draw->AddRectFilled({ x, y }, { x + panel.w, y + panel.h }, IM_COL32(0, 0, 0, 72));
        }
        ImGui::SetNextWindowPos({ float(panel.x), float(panel.y) });
        ImGui::SetNextWindowSize({ float(panel.w), float(panel.h) });
    }
};

static int run(SDL_Window *window, bool (*load)())
{
    Desktop desktop{ window };
    desktop.place();
    Wizard ui(desktop.scale, window, load);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    bool shown = false;
    while (ui.result == 2)
    {
        ui.update();
        if (ui.result != 2)
            break;
        SDL_Event event;
        bool close = false;
        while (SDL_PollEvent(&event))
        {
            desktop.input(event, ui);
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT ||
                (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
                close = true;
            if (event.type == SDL_DROPFILE || event.type == SDL_DROPTEXT)
            {
                if (!ui.dialog.open() && event.drop.file)
                    ui.dropped = from_utf8(event.drop.file);
                SDL_free(event.drop.file);
            }
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        desktop.paint(ui);
        ImGui::Begin("##Setup", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoBackground);
        ImGui::PushFont(ui.fonts[Regular], ui.sizes[Regular] * ui.scale);
        ui.paint(close);
        ImGui::PopFont();
        ImGui::End();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
        if (!shown)
        {
            SDL_ShowWindow(window);
            shown = true;
        }
        ui.act();
        SDL_Delay(10);
    }
    SDL_EventState(SDL_DROPFILE, SDL_DISABLE);
    return ui.result;
}
} // namespace setup

int setup_run(bool (*load)())
{
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    std::string title = SDL_GetWindowTitle(window);
    SDL_SetWindowTitle(window, setup::Caption.c_str());
    SDL_SetWindowBordered(window, SDL_FALSE);
    int result = setup::run(window, load);
    if (result == 1)
    {
        // Release Setup's fonts, navigation state and style before F2 is available.
        debugmenu_shutdown();
        debugmenu_init();
        SDL_SetWindowTitle(window, title.c_str());
        SDL_SetWindowBordered(window, SDL_TRUE);
    }
    else
        rom_free();
    return result;
}

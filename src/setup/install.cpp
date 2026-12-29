#include "setup.h"
#include "install.h"
#include "file.h"
#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

namespace setup {
static bool active, romReady;
static constexpr const char *Pending = ".setup-pending";

Plan::Plan() : folder(fs::current_path()), configured(romReady), lost(!configured && file_exists(ROM_PATH_FILE))
{
}

static void search(Plan &plan, const std::atomic<bool> &stop)
{
    Path bundle;
    char *base = SDL_GetBasePath();
    if (base && file_is_mac_app(base))
        bundle = from_utf8(base) / "archives";
    SDL_free(base);

    for (const auto &folder : { plan.folder / "archives", bundle })
    {
        std::error_code ec;
        if (folder.empty() || !fs::is_directory(folder, ec))
            continue;
        auto archives = inspect(folder, stop);
        for (int i = 0; i < Count; ++i)
            if (plan.packs[i].archive.path.empty())
                plan.packs[i].archive = std::move(archives[i]);
    }

    if (plan.configured)
        return;

    // Find the ROM breadth first, with stable ordering within each directory.
    std::vector<Path> queue{ plan.folder };
    if (!bundle.empty())
        queue.push_back(bundle);
    for (size_t next = 0; next < queue.size() && !stop; ++next)
    {
        std::error_code ec;
        std::vector<Path> entries;
        for (fs::directory_iterator it(queue[next], ec), end; !ec && it != end; it.increment(ec))
            entries.push_back(it->path());
        std::sort(entries.begin(), entries.end());
        for (auto &p : entries)
        {
            if (stop)
                return;
            try
            {
                if (linked(p))
                    continue;
                if (fs::is_directory(p))
                {
                    string name = utf8(p.filename());
                    if (!name.starts_with(".setup-") && !name.starts_with("Pack Backup ") &&
                        !(next == 0 && !SDL_strcasecmp(name.c_str(), "packs")))
                        queue.push_back(p);
                    continue;
                }
                if (rom_extension(utf8(p.extension()).c_str()) && fs::is_regular_file(p) &&
                    rom_import(utf8(p).c_str()) == ROM_OK)
                {
                    plan.rom = p.lexically_relative(plan.folder);
                    return;
                }
            } catch (const fs::filesystem_error &)
            {
            } // An inaccessible candidate is not an error on first run.
        }
    }
}

Plan discover(Plan plan, const std::atomic<bool> &stop)
{
    bool local = !linked("packs");
    for (int i = 0; i < Count; i++)
    {
        Choice &choice = plan.packs[i];
        std::error_code ec;
        if (i == Music)
        {
            // Players can have their own music. Setup installs the pack README last.
            choice.destination = catalog[i].folder;
            Path marker = choice.destination / "README.txt";
            choice.installed = !linked(choice.destination) && !linked(marker) && fs::is_regular_file(marker, ec);
            continue;
        }
        choice.destination = Path("packs") / catalog[i].folder;
        choice.installed =
            local && fs::is_directory(fs::symlink_status(choice.destination, ec)) && !linked(choice.destination);
    }
    search(plan, stop);
    std::ifstream pending(Pending);
    char flags[Count + 1]{};
    plan.interrupted = pending.getline(flags, sizeof(flags)) && strspn(flags, "012") == Count;
    if (pending.is_open() && !plan.interrupted)
    {
        pending.close();
        discard_selection();
    }
    for (int i = 0; i < Count; i++)
    {
        auto &p = plan.packs[i];
        // A new directory proves publication. An interrupted reinstall may
        // still have its old directory, so let the player retry it explicitly.
        p.recovered = plan.interrupted && flags[i] == '1' && p.installed;
        bool select = plan.interrupted ? flags[i] != '0' && !p.recovered
                                       : !plan.configured && !p.installed && catalog[i].standard;
        p.checked = select && !p.archive.path.empty();
    }
    return plan;
}

void discard_selection()
{
    std::error_code ec;
    fs::remove(Pending, ec);
}

static bool save_selection(const Plan &plan)
{
    char temp[128];
    FILE *f = file_open_preferences(Pending, temp, sizeof(temp));
    if (!f)
        return false;
    for (auto &p : plan.packs)
    {
        char flag = '0';
        if (p.added())
            flag = '1';
        else if (p.checked)
            flag = '2';
        fputc(flag, f);
    }
    fputc('\n', f);
    return file_commit_preferences(f, temp, Pending);
}

static string preferences(const Plan &plan)
{
    bool missing;
    size_t size;
    auto *data = static_cast<char *>(file_read_limited("packs.txt", &size, &missing, 1024 * 1024));
    if (!data && !missing)
        return {};
    string original = data ? string(data, size) : "";
    free(data);
    if (original.find('\0') != string::npos)
        return {};
    string result;
    if (original.starts_with("\xef\xbb\xbf"))
    {
        result = original.substr(0, 3);
        original.erase(0, 3);
    }
    if (original.empty())
        result += "# Replacement Packs, highest priority first\n";
    // Append new packs in catalog order. Reinstalls keep their priority.
    std::array<bool, Count> listed{};
    std::istringstream input(original);
    string line;
    while (std::getline(input, line))
    {
        std::istringstream row(line);
        string key, value;
        row >> key >> std::ws;
        std::getline(row, value);
        value.erase(value.find_last_not_of(" \t\r") + 1);
        int i = 0;
        while (i < Count && SDL_strcasecmp(value.c_str(), catalog[i].id))
            i++;
        if (i < Count && (key == "disabled" || key == "pack"))
            listed[i] = true;
        result += line + "\n";
    }
    for (int i = 0; i < Count; ++i)
    {
        const auto &p = plan.packs[i];
        if (i == Music || listed[i] || !p.added())
            continue;
        result += string(catalog[i].standard ? "pack " : "disabled ") + catalog[i].id + "\n";
    }
    return result.size() <= 1024 * 1024 ? result : string{};
}

// Rename on the same volume so we can undo the moves in reverse order.
// Keep replaced packs outside packs/ so the game won't load the backups.
struct Transaction {
    Path stage, backup;
    std::vector<std::pair<Path, Path>> moves;
    bool committed = false;
    ~Transaction()
    {
        std::error_code ec;
        if (!committed)
        {
            for (auto it = moves.rbegin(); it != moves.rend(); ++it)
            {
                fs::rename(it->second, it->first, ec);
                if (ec)
                    return; // Leave both copies available for recovery.
            }
            if (!backup.empty())
            {
                fs::remove(backup / catalog[Music].folder, ec);
                fs::remove(backup, ec);
            }
        }
        if (!stage.empty())
            fs::remove_all(stage, ec);
    }

    void move(const Path &from, const Path &to)
    {
        if (linked(to) || fs::exists(to))
            throw fs::filesystem_error("Destination exists", to, std::make_error_code(std::errc::file_exists));
        fs::rename(from, to);
        moves.emplace_back(from, to);
    }

    void publish(const char *file, const string &text)
    {
        Path path = stage / file;
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(path, std::ios::binary);
        out << text;
        out.close();
        if (fs::exists(file))
        {
            if (linked(file) || !fs::is_regular_file(file))
                throw std::ios::failure(file);
            move(file, stage / (string(file) + ".old"));
        }
        move(path, file);
    }
};

static Path make_private_directory(const Path &folder, const string &name)
{
    for (int n = 1;; n++)
    {
        Path path = folder / (name + std::to_string(n));
        if (fs::create_directory(path))
            return path;
    }
}

// A first install leaves any level that already has music alone. A reinstall
// restores our files and backs up the ones it replaces.
static void publish_music(Transaction &tx, const Plan &plan)
{
    const Choice &music = plan.packs[Music];
    const Path staged = tx.stage / catalog[Music].folder;
    fs::create_directory(music.destination);
    std::set<Path> names; // sorted, which puts README.txt after the tracks
    for (auto &entry : fs::directory_iterator(staged))
        names.insert(entry.path().filename());
    for (const Path &name : names)
    {
        const Path to = music.destination / name;
        bool exists = fs::exists(fs::symlink_status(to));
        if (exists && (linked(to) || !fs::is_regular_file(to)))
            throw std::ios::failure("Invalid music file");
        if (music.installed && exists)
        {
            if (tx.backup.empty())
                tx.backup = make_private_directory(plan.folder, "Pack Backup ");
            fs::create_directory(tx.backup / catalog[Music].folder);
            tx.move(to, tx.backup / catalog[Music].folder / name);
        }
        else if (name != "README.txt")
        {
            Path alternate = to;
            alternate.replace_extension(name.extension() == ".ogg" ? ".txt" : ".ogg");
            if (exists || fs::exists(fs::symlink_status(alternate)))
                continue;
        }
        tx.move(staged / name, to);
    }
}

Error install(const Plan &plan, Progress &progress, bool (*load)())
{
    try
    {
        std::error_code ec;
        uintmax_t required = plan.configured ? 0 : ROM_SIZE;
        for (auto &p : plan.packs)
            if (p.checked)
                required += p.archive.space;
        if (fs::space(plan.folder, ec).available < required && !ec)
            return Error::Space;
        Transaction tx;
        tx.stage = make_private_directory(plan.folder, ".setup-");
        if (!save_selection(plan))
            return Error::Write;
        if (!plan.configured)
        {
            if (!rom_write(utf8(tx.stage / "game.z64").c_str()))
                return Error::Write;
            ++progress.done;
        }
        bool updatePreferences = false;
        for (int i = 0; i < Count; i++)
        {
            const auto &p = plan.packs[i];
            updatePreferences |= i != Music && p.added();
            if (!p.checked)
                continue;
            if (progress.stop)
                return Error::Cancelled;
            progress.pack = i;
            Error error = prepare_pack(i, p.archive.path, tx.stage, progress);
            if (error != Error::None)
                return error;
            progress.percent = 0;
            ++progress.done;
        }
        // A visible Exit Setup question must not race publication.
        Gate expected = Gate::Open;
        while (!progress.gate.compare_exchange_strong(expected, Gate::CancelLocked))
        {
            if (progress.stop)
                return Error::Cancelled;
            SDL_Delay(20);
            expected = Gate::Open;
        }
        progress.task = Task::Save;
        progress.pack = -1;
        if (progress.stop)
            return Error::Cancelled;
        for (int i = 0; i < Count; ++i)
        {
            const auto &choice = plan.packs[i];
            if (!choice.checked)
                continue;
            if ((i != Music && linked("packs")) || linked(choice.destination))
                return Error::Write;
            if (i == Music)
            {
                publish_music(tx, plan);
                continue;
            }
            fs::create_directory("packs");
            if (choice.installed)
            {
                if (!fs::is_directory(choice.destination))
                    return Error::Write;
                if (tx.backup.empty())
                    tx.backup = make_private_directory(plan.folder, "Pack Backup ");
                tx.move(choice.destination, tx.backup / choice.destination.filename());
            }
            tx.move(tx.stage / choice.destination.filename(), choice.destination);
        }
        if (!plan.configured)
        {
            if (linked("rom"))
                return Error::Write;
            fs::create_directory("rom");
            Path target = "rom/game.z64";
            for (int n = 2; fs::exists(target); n++)
                target = "rom/game-" + std::to_string(n) + ".z64";
            tx.move(tx.stage / "game.z64", target);
            if (!fs::exists("portable.txt"))
                tx.publish("portable.txt", "");
            tx.publish(ROM_PATH_FILE, target.generic_string() + "\n");
        }
        // Publish preferences last, without a gap where a crash could leave
        // the player's previous list stranded in a staging directory.
        if (updatePreferences)
        {
            if (linked("packs.txt") || (fs::exists("packs.txt") && !fs::is_regular_file("packs.txt")))
                return Error::Write;
            string prefs = preferences(plan);
            if (prefs.empty())
                return Error::Write;
            string path = utf8(tx.stage / "packs.txt");
            FILE *out = file_open(path.c_str(), "wbx");
            if (!out)
                return Error::Write;
            fputs(prefs.c_str(), out);
            if (!file_commit_preferences(out, path.c_str(), "packs.txt"))
                return Error::Write;
        }
        tx.committed = true;
        discard_selection();
        ++progress.done;
        progress.task = Task::Load;
        if (!load())
            return Error::Load;
        ++progress.done;
        return Error::None;
    } catch (const fs::filesystem_error &e)
    {
        return e.code() == std::errc::no_space_on_device ? Error::Space : Error::Write;
    } catch (const std::ios::failure &)
    {
        return Error::Write;
    }
}
} // namespace setup

bool setup_prepare(int argc, char **argv)
{
    using namespace setup;
    bool requested = false;
    for (int i = 1; i < argc; ++i)
        requested |= !strcmp(argv[i], "-setup");
    romReady = !requested && rom_configured();
    if (!romReady)
    {
        char *base = SDL_GetBasePath();
        if (!base)
            return false;
        std::error_code ec;
        if (!file_is_mac_app(base))
            fs::current_path(from_utf8(base), ec);
        SDL_free(base);
        if (ec)
            return false;
        romReady = rom_configured();
    }
    active = requested || !romReady || file_exists(Pending);
    if (!active && !lock_folder(false))
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Setup", "Close Setup before starting the game.", nullptr);
        return false;
    }
    return true;
}

bool setup_active(void)
{
    return setup::active;
}

#pragma once

#include <array>
#include <atomic>
#include <filesystem>
#include <string>
#include <SDL.h>
#include "rom.h"

namespace setup {
namespace fs = std::filesystem;
using Path = fs::path;
using std::string;

inline Path from_utf8(const string &name)
{
    return Path(std::u8string(name.begin(), name.end()));
}

inline string utf8(const Path &path)
{
    auto bytes = path.u8string();
    return string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

constexpr int Count = 8;
constexpr int Music = 7; // Installs beside packs/ and shares its folder with the player's own tracks.

struct Pack {
    const char *id;
    const char *name, *description;
    bool standard = true;
    const char *folder = id; // in the archive and once installed
};
extern const Pack catalog[Count];

struct Archive {
    Path path;
    uintmax_t space = 0;
};
using Archives = std::array<Archive, Count>;

struct Choice {
    Archive archive;
    Path destination;
    bool installed = false, checked = false, recovered = false;
    bool added() const
    {
        return recovered || (checked && !installed);
    }
};
struct Plan {
    Plan();
    Path folder, rom;
    bool configured, lost, interrupted = false;
    std::array<Choice, Count> packs;
};

enum class Task { Copy, Open, Install, Save, Load };
enum class Gate { Open, Paused, CancelLocked };
enum class Error { None, Invalid, Write, Space, Cancelled, Load };
struct Progress {
    std::atomic<Task> task{ Task::Copy };
    std::atomic<int> pack{ -1 }, done{ 0 }, percent{ 0 };
    std::atomic<bool> stop{ false };
    std::atomic<Gate> gate{ Gate::Open };
};

enum class Picker { Rom, Archive, Folder };
Path browse(SDL_Window *window, Picker kind);

bool linked(const Path &path);
bool lock_folder(bool exclusive);
Error prepare_pack(int index, const Path &source, const Path &stage, Progress &progress);
Plan discover(Plan plan, const std::atomic<bool> &stop);
Archives inspect(const Path &selection, const std::atomic<bool> &stop);
Error install(const Plan &plan, Progress &progress, bool (*load)());
void discard_selection();
} // namespace setup

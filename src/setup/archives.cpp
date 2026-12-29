#include "install.h"
#include "file.h"
#include "levels.h"
#include <algorithm>
#include <charconv>
#include <map>
#include <memory>
#include <string_view>
#include <vector>

namespace setup {

// Highest replacement priority first.
const Pack catalog[Count] = {
    { "OC_Santa", "Santa Duke", "Christmas outfit for present-day Duke.", false },
    { "OC_Weapons", "Weapon models", "New weapon models, animations and ejecting shell casings." },
    { "OC_Props", "3D props", "More detailed objects, furniture and pickups." },
    { "OC_Interface", "Interface artwork", "New title and menu artwork." },
    { "OC_Characters", "Characters and creatures", "Enhanced character textures and visible damage." },
    { "OC_Skyboxes", "Skyboxes", "Adds Duke3D-style skyboxes to the city levels." },
    { "OC_Textures", "World textures", "Faithfully upscaled textures for walls, signs and various surfaces." },
    { "OC_Music", "Additional music", "Adds music to levels that originally had none.", true, "music" }
};

constexpr size_t MaxArchive = 64 * 1024 * 1024;
constexpr size_t MaxFile = 8 * 1024 * 1024;
constexpr size_t MaxEntries = 16384;

static unsigned u16(const unsigned char *p)
{
    return p[0] | p[1] << 8;
}

static unsigned u32(const unsigned char *p)
{
    return u16(p) | u16(p + 2) << 16;
}

// Ignore ordinary timestamps and other metadata. We use neither ZIP64 nor alternate path names.
static bool valid_extra(const unsigned char *p, size_t length)
{
    while (length)
    {
        if (length < 4 || u16(p) == 1 || u16(p) == 0x7075)
            return false;
        size_t field = 4 + u16(p + 2);
        if (field > length)
            return false;
        p += field;
        length -= field;
    }
    return true;
}

// Keep one spelling for every file and directory, including implicit parents.
static bool add_path(std::map<string, string> &paths, const string &name, bool directory)
{
    if (!file_is_local_path(name.c_str()) || std::count(name.begin(), name.end(), '/') > 12 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_- ./") != string::npos)
        return false;
    string lower = name;
    SDL_strlwr(lower.data());
    for (size_t start = 0;;)
    {
        size_t end = lower.find('/', start);
        string part = lower.substr(start, end - start);
        if (part.size() > 255 || part.front() == '.' || part.front() == ' ')
            return false;
        string stem = part.substr(0, part.find('.'));
        stem.erase(stem.find_last_not_of(' ') + 1);
        if (stem == "con" || stem == "nul" || stem == "aux" || stem == "prn" ||
            (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && SDL_isdigit(stem[3])))
            return false;
        bool folder = directory || end != string::npos;
        string spelling = name.substr(0, end);
        if (folder)
            spelling += '/';
        auto [it, added] = paths.emplace(lower.substr(0, end), spelling);
        if (paths.size() > MaxEntries || (!added && (!folder || it->second != spelling)))
            return false;
        if (end == string::npos)
            return true;
        start = end + 1;
    }
}

struct Member {
    string name;
    unsigned char *data;
    unsigned packed, size, method, crc;
};

struct Zip {
    std::unique_ptr<unsigned char, decltype(&free)> bytes{ nullptr, free };
    std::vector<Member> members;
    uintmax_t space = 0;

    int open(const Path &path);
    bool valid_contents(int index, size_t prefix) const;
};

bool Zip::valid_contents(int index, size_t prefix) const
{
    bool assets = false, readme = false;
    std::vector<bool> tracks(index == Music ? levels_get_count() : 0);
    for (const auto &file : members)
    {
        auto path = std::string_view(file.name).substr(prefix);
        if (path == "README.txt")
        {
            readme = true;
            continue;
        }
        if (index == Music)
        {
            if (!path.ends_with(".ogg") && !path.ends_with(".txt"))
                return false;
            path.remove_suffix(4);
            unsigned map;
            const char *end = path.data() + path.size();
            auto [next, error] = std::from_chars(path.data(), end, map);
            if (error != std::errc{} || next != end || (path.size() > 1 && path.front() == '0') ||
                map >= tracks.size() || tracks[map])
                return false;
            tracks[map] = true;
        }
        else
        {
            if (!path.starts_with("models/") && !path.starts_with("textures/") && !path.starts_with("interface/") &&
                !path.starts_with("skyboxes/"))
                return false;
            constexpr std::string_view extensions[] = {
                ".png", ".webp", ".jpg", ".jpeg", ".glb", ".gltf", ".bin", ".json", ".txt"
            };
            const char *ext = strrchr(file.name.c_str(), '.');
            if (!ext || (SDL_strcasecmp(ext, ".wav") && std::ranges::find(extensions, ext) == std::end(extensions)))
                return false;
        }
        assets = true;
    }
    return assets && (index != Music || readme);
}

int Zip::open(const Path &path)
{
    std::error_code ec;
    if (linked(path) || !fs::is_regular_file(path, ec))
        return -1;
    size_t size;
    bool missing;
    bytes.reset(static_cast<unsigned char *>(file_read_limited(utf8(path).c_str(), &size, &missing, MaxArchive)));
    auto *data = bytes.get();
    if (size < 22)
        return -1;
    size_t end = size - 22;
    while (u32(data + end) != 0x06054b50 || u16(data + end + 20) != size - end - 22)
    {
        if (!end || size - end - 22 == 65535)
            return -1;
        --end;
    }

    const auto *footer = data + end;
    size_t directory = u32(footer + 16);
    unsigned count = u16(footer + 10);
    if (!count || count > MaxEntries || u32(footer + 4) || u16(footer + 8) != count ||
        directory + u32(footer + 12) != end)
        return -1;

    std::map<string, string> paths;
    size_t pos = directory, offset = 0, total = 0;
    int index = 0;
    string prefix;
    for (unsigned j = 0; j < count; ++j)
    {
        if (pos + 46 > end)
            return -1;
        auto *h = data + pos;
        size_t length = u16(h + 28), extra = u16(h + 30);
        unsigned flags = u16(h + 8), method = u16(h + 10), crc = u32(h + 16);
        unsigned packed = u32(h + 20), unpacked = u32(h + 24);
        pos += 46 + length + extra + u16(h + 32);
        total += unpacked;
        if (pos > end || u32(h) != 0x02014b50 || u16(h + 34) || !length || length > 512 ||
            !valid_extra(h + 46 + length, extra) || total > MaxArchive || unpacked > MaxFile)
            return -1;
        // Accept UTF-8, data descriptors and the two DEFLATE option bits.
        if ((flags & ~0x080e) || (method != 0 && method != 8) || (!method && (packed != unpacked || (flags & 6))))
            return -1;

        // Walk local records in directory order so no member can overlap or reuse another's bytes.
        if (u32(h + 42) != offset || offset + 30 > directory)
            return -1;
        auto *local = data + offset;
        size_t start = offset + 30 + length + u16(local + 28);
        offset = start + packed;
        if (offset > directory || u32(local) != 0x04034b50 || memcmp(local + 4, h + 6, 6) ||
            u16(local + 26) != length || memcmp(local + 30, h + 46, length) ||
            !valid_extra(local + 30 + length, u16(local + 28)))
            return -1;
        if (flags & 8)
        {
            // Streaming writers put the CRC and sizes after the data, with an optional four-byte marker.
            if (u32(local + 14) || u32(local + 18) || u32(local + 22))
                return -1;
            if (offset + 4 <= directory && u32(data + offset) == 0x08074b50)
                offset += 4;
            if (offset + 12 > directory || memcmp(data + offset, h + 16, 12))
                return -1;
            offset += 12;
        }
        else if (memcmp(local + 14, h + 16, 12))
            return -1;

        string name(reinterpret_cast<char *>(h + 46), length);
        if (!j)
        {
            string root = name.substr(0, name.find('/'));
            while (index < Count && root != catalog[index].folder)
                ++index;
            if (index == Count)
                return -1;
            prefix = root + '/';
        }
        if (!name.starts_with(prefix))
            return -1;
        bool folder = name.back() == '/';
        if (folder)
            name.pop_back();
        unsigned type = u16(h + 40) & 0170000;
        unsigned attributes = u16(h + 38);
        // DOS volume labels, devices and Windows reparse points are never pack files.
        if ((type && type != (folder ? 0040000 : 0100000)) || (attributes & 0x448) ||
            (!folder && (attributes & 0x10)) || !add_path(paths, name, folder))
            return -1;
        if (folder)
        {
            unsigned char empty;
            if (unpacked || crc || (method == 8 && !file_inflate(data + start, packed, &empty, 0)))
                return -1;
            continue;
        }
        if (!unpacked || !packed)
            return -1;
        members.push_back({ name, data + start, packed, unpacked, method, crc });
        space += (unpacked + 4095) / 4096 * 4096;
    }
    if (pos != end || offset != directory || !valid_contents(index, prefix.size()))
        return -1;
    return index;
}

Archives inspect(const Path &selection, const std::atomic<bool> &stop)
{
    std::vector<Path> files;
    if (!linked(selection) && fs::is_directory(selection))
    {
        std::error_code ec;
        for (fs::directory_iterator it(selection, ec), end; !ec && it != end && !stop; it.increment(ec))
            if (!SDL_strcasecmp(utf8(it->path().extension()).c_str(), ".zip"))
                files.push_back(it->path());
        std::sort(files.begin(), files.end());
    }
    else
        files.push_back(selection);

    Archives archives;
    for (const auto &path : files)
    {
        if (stop)
            break;
        Zip zip;
        int i = zip.open(path);
        if (i >= 0 && archives[i].path.empty())
            archives[i] = { path, zip.space };
    }
    return archives;
}

Error prepare_pack(int i, const Path &source, const Path &stage, Progress &progress)
{
    progress.task = Task::Open;
    Zip zip;
    if (zip.open(source) != i)
        return Error::Invalid;
    std::error_code ec;
    if (fs::space(stage, ec).available < zip.space && !ec)
        return Error::Space;
    progress.task = Task::Install;
    std::vector<unsigned char> buffer;
    int n = 0;
    for (auto &file : zip.members)
    {
        if (progress.stop)
            return Error::Cancelled;
        auto *data = file.data;
        if (file.method == 8)
        {
            buffer.resize(file.size);
            if (!file_inflate(data, file.packed, buffer.data(), file.size))
                return Error::Invalid;
            data = buffer.data();
        }
        if (!file_matches_crc32(data, file.size, file.crc))
            return Error::Invalid;
        Path path = from_utf8(file.name);
        Path output = stage;
        for (const auto &part : path.parent_path())
        {
            output /= part;
            if (!fs::create_directory(output) && !file_is_folder(utf8(output).c_str()))
                return Error::Write;
        }
        output /= path.filename();
        FILE *out = file_open(utf8(output).c_str(), "wbx");
        if (!out)
            return Error::Write;
        bool written = fwrite(data, 1, file.size, out) == file.size;
        if (fclose(out) != 0 || !written)
            return Error::Write;
        progress.percent = int(++n * 100 / zip.members.size());
    }
    return Error::None;
}
} // namespace setup

#pragma once

#include "install.h"
#include "imgui.h"
#include <map>

namespace setup {
constexpr ImU32 Black = IM_COL32(0, 0, 0, 255), White = IM_COL32_WHITE, Gray = IM_COL32(128, 128, 128, 255),
                Face = IM_COL32(192, 192, 192, 255), Navy = IM_COL32(0, 0, 128, 255),
                Light = IM_COL32(223, 223, 223, 255);
enum Font { Regular, Bold, Heading, Welcome };

struct Classic {
    struct Picture {
        unsigned id;
        int w, h;
    };
    std::map<string, Picture> pictures;
    ImFont *fonts[4]{};
    float sizes[4]{ 12, 12, 18, 20 };
    ImDrawList *draw = nullptr;
    ImVec2 origin{};
    float scale;
    bool enabled = true;

    Classic(float scale);
    ~Classic();
    ImVec2 point(float x, float y) const;
    void box(int x, int y, int w, int h, ImU32 color);
    void edge(int x, int y, int w, int h, ImU32 top, ImU32 bottom);
    void inset(int x, int y, int w, int h);
    void group(int x, int y, int w, int h, const string &label);
    void label(int x, int y, const string &s, Font font = Regular, ImU32 color = Black, int wrap = 0);
    int width(const string &s, Font font = Regular);
    void right(int end, int y, const string &s, Font font = Regular, ImU32 color = Black);
    string shorten(string s, int limit);
    void picture(const char *id, int x, int y, int size);
    void background() const;
    void sidebar(const char *id, float x, float y);
    bool item(const char *id, int x, int y, int w, int h, bool disabled = false, bool nav = true);
    bool frame(int x, int y, int w, int h, const string &title, bool active, bool closable);
    bool button(int x, int y, int w, const string &text, bool primary = false, bool disabled = false);
    void checkbox(int x, int y, bool checked, bool disabled = false);
    void bar(int y, const string &s, int percent);
};
} // namespace setup

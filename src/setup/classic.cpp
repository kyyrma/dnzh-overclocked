#include "classic.h"
#include "fast3d/gl_api.h"
#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" unsigned char *imagefile_decode(const unsigned char *, size_t, int *, int *);

namespace setup {
#ifdef OC_SETUP_MEDIA
struct Resource {
    const char *name;
    const unsigned char *data;
    size_t size;
};
#include "setup_media.inc"
#endif

Classic::Classic(float factor) : scale(factor)
{
    auto &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto &style = ImGui::GetStyle();
    style.WindowPadding = style.FramePadding = style.ItemSpacing = ImVec2(0, 0);
    style.WindowBorderSize = 0;
    style.Colors[ImGuiCol_NavCursor].w = 0;
    style.Colors[ImGuiCol_Text] = ImVec4(0, 0, 0, 1);
    style.Colors[ImGuiCol_FrameBg] = style.Colors[ImGuiCol_FrameBgHovered] = style.Colors[ImGuiCol_FrameBgActive] =
        ImVec4(1, 1, 1, 1);
#ifdef OC_SETUP_MEDIA
    for (auto &r : resources)
    {
        if (r.data == asset_regular || r.data == asset_bold || r.data == asset_heading)
        {
            int index = r.data == asset_regular ? Regular : r.data == asset_bold ? Bold : Heading;
            ImFontConfig config;
            config.FontDataOwnedByAtlas = false;
            config.PixelSnapH = index != Heading;
            config.OversampleH = index == Heading ? 2 : 1;
            config.OversampleV = 1;
            config.GlyphExtraAdvanceX = (index == Regular ? .38f : -.32f) * scale;
            fonts[index] = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(r.data), int(r.size),
                                                          sizes[index] * scale, &config);
            // The pixel fonts lack the angle brackets, trademark and many
            // characters that can occur in real file names.
            if (index != Heading)
            {
                config.MergeMode = true;
                config.GlyphExtraAdvanceX = 0;
                config.OversampleH = 2;
                io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(asset_heading), sizeof(asset_heading),
                                               sizes[index] * scale, &config);
            }
            continue;
        }
        int w, h;
        auto *rgba = imagefile_decode(r.data, r.size, &w, &h);
        if (!rgba)
            continue;
        GLuint texture;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        bool backdrop = std::strcmp(r.name, "menu_emblem") == 0;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, backdrop ? GL_LINEAR : GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        free(rgba);
        pictures.emplace(r.name, Picture{ texture, w, h });
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    fonts[Welcome] = fonts[Heading];
#else
    std::fill(std::begin(fonts), std::end(fonts), io.Fonts->AddFontDefault());
    sizes[Regular] = sizes[Bold] = 11;
    sizes[Heading] = 16;
    sizes[Welcome] = 17;
#endif
}

Classic::~Classic()
{
    for (auto &[key, p] : pictures)
        glDeleteTextures(1, &p.id);
}

ImVec2 Classic::point(float x, float y) const
{
    return { origin.x + std::round(x * scale), origin.y + std::round(y * scale) };
}
void Classic::box(int x, int y, int w, int h, ImU32 color)
{
    draw->AddRectFilled(point(x, y), point(x + w, y + h), color);
}
void Classic::edge(int x, int y, int w, int h, ImU32 top, ImU32 bottom)
{
    box(x, y, w - 1, 1, top);
    box(x, y, 1, h - 1, top);
    box(x + w - 1, y, 1, h, bottom);
    box(x, y + h - 1, w, 1, bottom);
}
void Classic::inset(int x, int y, int w, int h)
{
    edge(x, y, w, h, Gray, White);
    edge(x + 1, y + 1, w - 2, h - 2, Black, Light);
}
void Classic::group(int x, int y, int w, int h, const string &s)
{
    edge(x + 1, y + 1, w - 1, h - 1, White, White);
    edge(x, y, w - 1, h - 1, Gray, Gray);
    box(x + 11, y - 5, width(s) + 6, 12, Face);
    label(x + 14, y - 6, s);
}

void Classic::label(int x, int y, const string &s, Font font, ImU32 color, int wrap)
{
    draw->AddText(fonts[font], sizes[font] * scale, point(x, y), color, s.c_str(), nullptr, wrap * scale);
}
int Classic::width(const string &s, Font font)
{
    return int(std::ceil(fonts[font]->CalcTextSizeA(sizes[font] * scale, FLT_MAX, 0, s.c_str()).x / scale));
}
void Classic::right(int end, int y, const string &s, Font font, ImU32 color)
{
    label(end - width(s, font), y, s, font, color);
}

string Classic::shorten(string s, int limit)
{
    if (width(s) <= limit)
        return s;
    const char *first = s.c_str(), *tail = first + s.size();
    float used = width("...", Regular);
    while (tail > first)
    {
        auto *p = tail - 1;
        while (p > first && (*p & 0xc0) == 0x80)
            --p;
        used += width(string(p, tail));
        if (used > limit)
            break;
        tail = p;
    }
    return "..." + string(tail);
}

void Classic::picture(const char *id, int x, int y, int size)
{
    auto it = pictures.find(id);
    if (it != pictures.end())
        draw->AddImage((ImTextureID)it->second.id, point(x, y), point(x + size, y + size));
    else
    {
        box(x + 2, y + 2, size - 4, size - 4, Navy);
        label(x + size / 2 - 2, y + size / 2 - 6, "!", Bold, White);
    }
}

void Classic::background() const
{
    auto *canvas = ImGui::GetBackgroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;
    auto it = pictures.find("menu_emblem");
    if (it == pictures.end())
    {
        constexpr ImU32 top = IM_COL32(0, 0, 44, 255), bottom = IM_COL32(0, 0, 201, 255);
        canvas->AddRectFilledMultiColor({ 0, 0 }, size, top, top, bottom, bottom);
        return;
    }

    // The dial is centred at row 304 of the 660-row plate. Keep its 600-row
    // framing and crop the excess uniformly on wider desktops.
    const auto &image = it->second;
    float zoom = std::max(size.x / image.w, size.y / (image.h * (600.f / 660.f)));
    float w = image.w * zoom, h = image.h * zoom;
    float x = (size.x - w) / 2, y = size.y / 2 - h * (304.f / 660.f);
    canvas->AddImage((ImTextureID)image.id, { x, y }, { x + w, y + h }, { 0, 0 }, { 1, 1 },
                     IM_COL32(212, 212, 212, 255));
}

void Classic::sidebar(const char *id, float x, float y)
{
    edge(13, 33, 159, 311, Gray, White);
    auto it = pictures.find(id);
    if (it == pictures.end())
    {
        draw->AddRectFilledMultiColor(point(14, 34), point(171, 343), Black, Navy, Navy, IM_COL32(16, 132, 208, 255));
        return;
    }
    auto &image = it->second;
    float ratio = (157.f * image.h) / (309.f * image.w);
    float du = std::min(1.f, ratio), dv = std::min(1.f, 1.f / ratio);
    float u = (1 - du) * x, v = (1 - dv) * y;
    draw->AddImage((ImTextureID)image.id, point(14, 34), point(171, 343), { u, v }, { u + du, v + dv });
}

bool Classic::item(const char *id, int x, int y, int w, int h, bool disabled, bool nav)
{
    ImVec2 start = point(x, y), end = point(x + w, y + h);
    ImGui::SetCursorScreenPos(start);
    ImGui::BeginDisabled(!enabled || disabled);
    bool pressed =
        ImGui::InvisibleButton(id, { end.x - start.x, end.y - start.y }, nav ? ImGuiButtonFlags_EnableNav : 0);
    ImGui::EndDisabled();
    return pressed;
}

bool Classic::frame(int x, int y, int w, int h, const string &title, bool active, bool closable)
{
    box(x, y, w, h, Face);
    edge(x, y, w, h, Light, Black);
    edge(x + 1, y + 1, w - 2, h - 2, White, Gray);
    ImU32 left = active ? Navy : Gray, right = active ? IM_COL32(16, 132, 208, 255) : Face;
    draw->AddRectFilledMultiColor(point(x + 3, y + 3), point(x + w - 3, y + 23), left, right, right, left);
    picture("setup32", x + 5, y + 5, 16);
    label(x + 25, y + 7, title, Bold, White);
    int bx = x + w - 21, by = y + 6;
    bool close = item("Close", bx, by, 16, 14, !closable, false);
    bool down = ImGui::IsItemActive();
    box(bx, by, 16, 14, Face);
    edge(bx, by, 16, 14, down ? Black : White, down ? White : Black);
    edge(bx + 1, by + 1, 14, 12, down ? Gray : Light, down ? Light : Gray);
    for (int i = 0; i < 7; i++)
    {
        box(bx + 4 + i + down, by + 3 + i + down, 2, 1, closable ? Black : Gray);
        box(bx + 10 - i + down, by + 3 + i + down, 2, 1, closable ? Black : Gray);
    }
    return close;
}

bool Classic::button(int x, int y, int w, const string &text, bool primary, bool disabled)
{
    constexpr int h = 23;
    string s = text;
    size_t mnemonic = s.find('&');
    if (mnemonic != string::npos)
        s.erase(mnemonic, 1);
    bool pressed = item(s.c_str(), x, y, w, h, disabled);
    bool down = ImGui::IsItemActive();
    bool focus = enabled && !disabled && ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    box(x, y, w, h, Face);
    edge(x, y, w, h, White, Black);
    edge(x + 1, y + 1, w - 2, h - 2, Light, Gray);
    if ((primary || focus) && !disabled)
    {
        edge(x, y, w, h, Black, Black);
        edge(x + 1, y + 1, w - 2, h - 2, White, Black);
        edge(x + 2, y + 2, w - 4, h - 4, Light, Gray);
    }
    if (down)
    {
        edge(x, y, w, h, Black, Black);
        edge(x + 1, y + 1, w - 2, h - 2, Gray, Gray);
    }
    int tx = x + (w - width(s)) / 2 + down, ty = y + 5 + down;
    if (disabled)
        label(tx + 1, ty + 1, s, Regular, White);
    label(tx, ty, s, Regular, disabled ? Gray : Black);
    if (mnemonic != string::npos)
        box(tx + width(s.substr(0, mnemonic)), ty + 11, width(s.substr(mnemonic, 1)), 1, disabled ? Gray : Black);
    if (focus)
    {
        for (int i = 4; i < w - 4; i += 2)
        {
            box(x + i, y + 4, 1, 1, Black);
            box(x + i, y + h - 5, 1, 1, Black);
        }
        for (int i = 4; i < h - 4; i += 2)
        {
            box(x + 4, y + i, 1, 1, Black);
            box(x + w - 5, y + i, 1, 1, Black);
        }
    }
    return pressed;
}

void Classic::checkbox(int x, int y, bool checked, bool disabled)
{
    box(x, y, 13, 13, disabled ? Face : White);
    inset(x, y, 13, 13);
    if (checked)
    {
        for (int i = 0; i < 7; i++)
            box(x + 3 + i, y + 3 + (i < 2 ? 2 + i : 6 - i), 1, 3, disabled ? Gray : Black);
    }
}
void Classic::bar(int y, const string &s, int percent)
{
    label(186, y - 19, s);
    right(539, y - 19, std::to_string(percent) + "%", Bold);
    inset(186, y, 353, 18);
    for (int x = 0; x < 347 * percent / 100; x += 9)
        box(189 + x, y + 3, std::min(7, 347 * percent / 100 - x), 12, Navy);
}
} // namespace setup

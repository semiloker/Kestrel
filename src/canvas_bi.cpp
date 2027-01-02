#include "canvas_bi.h"

extern "C"
{
#include "ar_text.h"
#include "ar_internal.h"
}

#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <unordered_map>

namespace
{
    int px(float n) { return (int)std::lround(n); }
    std::string utf8(const std::wstring &s)
    {
        int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
        std::string result(n, '\0');
        if (n)
            WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), result.data(), n, nullptr, nullptr);
        return result;
    }

    // Keep the mapping alive for the lifetime of its ar_face. Windows owns
    // the font files. Only glyphs actually used by the UI enter the atlas.
    struct mapped_face
    {
        const void *bytes = nullptr;
        ar_face face{};
        ~mapped_face() { if (bytes) UnmapViewOfFile(bytes); }

        bool open(const std::wstring &name)
        {
            HANDLE file = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                return false;
            DWORD length = GetFileSize(file, nullptr);
            HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
            CloseHandle(file);
            if (!mapping)
                return false;
            bytes = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
            CloseHandle(mapping);
            if (bytes && length != INVALID_FILE_SIZE && ar_face_init(&face, bytes, length))
                return true;
            if (bytes)
                UnmapViewOfFile(bytes);
            bytes = nullptr;
            return false;
        }
    };

    struct type_cache
    {
        mapped_face files[7];
        ar_font_chain chains[3]{};
        ar_glyph_cache cache{};
        ar_glyph_scratch scratch{};
        ar_glyph_slot slots[8192];
        ar_u8 atlas[2 * 1024 * 1024];
        ar_i32 points[8192]{}, xs[1024]{}, ys[1024]{}, acc[256 * 256]{};
        ar_u8 on[1024]{};

        type_cache()
        {
            wchar_t root[MAX_PATH]{};
            auto length = GetWindowsDirectoryW(root, MAX_PATH);
            if (length && length < MAX_PATH)
            {
                std::wstring dir = std::wstring(root) + L"\\Fonts\\";
                if (!files[0].open(dir + L"segoeui.ttf"))
                    files[0].open(dir + L"arial.ttf");
                if (!files[1].open(dir + L"seguisb.ttf"))
                    files[1].open(dir + L"segoeuib.ttf");
                if (!files[2].open(dir + L"consola.ttf"))
                    files[2].open(dir + L"cour.ttf");
                files[3].open(dir + L"seguisym.ttf");
                if (!files[4].open(dir + L"msyh.ttc"))
                    files[4].open(dir + L"simsun.ttc");
                if (!files[5].open(dir + L"YuGothR.ttc"))
                    files[5].open(dir + L"meiryo.ttc");
                files[6].open(dir + L"malgun.ttf");
            }
            for (int style = 0; style < 3; ++style)
            {
                auto &chain = chains[style];
                for (int index : {style, style == 0 ? 1 : 0, 3, 4, 5, 6})
                {
                    if (!files[index].bytes)
                        continue;
                    chain.id[chain.count] = (ar_u8)index;
                    chain.face[chain.count++] = &files[index].face;
                }
            }
            ar_glyph_cache_init(&cache, slots, (int)std::size(slots), atlas, (int)sizeof(atlas));
            ar_glyph_cache_set_darken(&cache, 64);
            scratch.path_pts = points;
            scratch.path_cap = (int)std::size(points) / 2;
            scratch.outline = {xs, ys, on, (int)std::size(xs)};
            scratch.acc = acc;
            scratch.acc_cap = (int)std::size(acc);
        }

        // Per-size cache for recurring captions. Never retain long or unbounded input.
        std::unordered_map<std::string, int> widths;

        int width(const char *s, typeface_bi face, int em)
        {
            auto &chain = chains[(int)face];
            if (!chain.count)
                return ar_text_width(s, (std::max)(1, em / 9));
            std::string key;
            if (strlen(s) <= 160)
            {
                key.assign(reinterpret_cast<const char *>(&em), sizeof(em));
                key += (char)face;
                key += s;
                auto found = widths.find(key);
                if (found != widths.end())
                    return found->second;
            }
            int result = (ar_text_measure_chain(s, &chain, em, &cache, &scratch) + 32) / 64;
            if (!key.empty())
            {
                if (widths.size() >= 2048)
                    widths.clear();
                widths.emplace(std::move(key), result);
            }
            return result;
        }

        void draw(ar_surface &target, ar_rect rect, int x, int baseline, const char *s,
                  typeface_bi face, int em, ink_bi ink)
        {
            auto &chain = chains[(int)face];
            if (chain.count)
                ar_text_draw_chain(&target, rect, x, baseline, s, &chain, em, ink.packed(), &cache, &scratch);
            else
                ar_draw_text(&target, rect, x, baseline - em, s, (std::max)(1, em / 9), ink.packed());
        }
    };

    type_cache &fonts()
    {
        // The settings window and HUD paint on the same UI thread.
        static type_cache data;
        return data;
    }
}

ar_color ink_bi::packed() const
{
    return AR_RGBA(px(r * 255), px(g * 255), px(b * 255), px(a * 255));
}

canvas_bi::canvas_bi(ar_surface buffer, float factor)
    : surface(buffer), clip{0, 0, buffer.w, buffer.h}, scale(factor) {}

size_bi canvas_bi::size() const
{
    return {surface.w / scale, surface.h / scale};
}

ar_rect canvas_bi::pixels(rect_bi r) const
{
    int x = px(left + r.left * scale), y = px(top + r.top * scale);
    return {x, y, px(left + r.right * scale) - x, px(top + r.bottom * scale) - y};
}

canvas_bi canvas_bi::view(rect_bi area, float zoom) const
{
    canvas_bi result = *this;
    result.clip = ar_rect_intersect(clip, pixels(area));
    result.left += area.left * scale;
    result.top += area.top * scale;
    result.scale *= zoom;
    return result;
}

void canvas_bi::clear(ink_bi ink)
{
    ar_fill_rect(&surface, clip, clip, ink.packed());
}

void canvas_bi::fill(rect_bi area, float radius, ink_bi ink, float stroke)
{
    auto rect = pixels(area);
    if (ar_rect_is_empty(ar_rect_intersect(rect, clip)))
        return;
    if (stroke > 0)
        ar_stroke_round_rect(&surface, rect, px(radius * scale), (std::max)(1, px(stroke * scale)), clip, ink.packed());
    else
        ar_fill_round_rect(&surface, rect, px(radius * scale), clip, ink.packed());
}

void canvas_bi::line(float x, float y, float x2, float y2, float width, ink_bi ink)
{
    float a = left + x * scale, b = top + y * scale;
    float c = left + x2 * scale, d = top + y2 * scale;
    auto color = ink.packed();
    int thickness = (std::max)(1, px(width * scale));
    if (b == d || a == c)
    {
        int dx = std::abs(px(c) - px(a)), dy = std::abs(px(d) - px(b));
        ar_rect r{px((std::min)(a, c)) - (dx ? 0 : thickness / 2),
                  px((std::min)(b, d)) - (dy ? 0 : thickness / 2),
                  dx ? dx : thickness, dy ? dy : thickness};
        ar_fill_rect(&surface, r, clip, color);
        return;
    }
    // Walk the longest axis. Fractional coverage on the two edges keeps
    // narrow graph lines legible at fractional display scales.
    bool steep = std::abs(d - b) > std::abs(c - a);
    if (steep)
    {
        std::swap(a, b);
        std::swap(c, d);
    }
    if (a > c)
    {
        std::swap(a, c);
        std::swap(b, d);
    }
    float step = (d - b) / (c - a);
    int first = steep ? clip.y : clip.x;
    int last = first + (steep ? clip.h : clip.w) - 1;
    int end = (std::min)(last, px(c));
    for (int i = (std::max)(first, px(a)); i <= end; ++i)
    {
        float edge = b + (i - a) * step - (thickness - 1) * 0.5f;
        int base = (int)std::floor(edge);
        int partial = px((edge - base) * 255);
        for (int j = 0; j <= thickness; ++j)
        {
            int u = steep ? base + j : i, v = steep ? i : base + j;
            if (!ar_rect_contains(clip, u, v))
                continue;
            auto &dest = surface.pixels[(size_t)v * surface.stride + u];
            int alpha = j == 0 ? 255 - partial : j == thickness ? partial : 255;
            dest = ar__blend(dest, color, alpha * AR_ALPHA_OF(color) / 255);
        }
    }
}

void canvas_bi::mark(float x, float y, float side, ink_bi ink)
{
    int n = std::clamp(px(side * scale), 1, 256);
    int x0 = px(left + x * scale), y0 = px(top + y * scale);
    ar_path shape;
    ar_i32 points[512];
    ar_path_init(&shape, points, 256);
    auto p = [n](int value) { return value * n / 4; };
    for (int sign : {-1, 1})
    {
        ar_path_move_to(&shape, p(128), p(64));
        ar_path_quad_to(&shape, p(128 + sign * 70), p(92), p(128 + sign * 116), p(192));
        ar_path_quad_to(&shape, p(128 + sign * 44), p(136), p(128), p(118));
        ar_path_close(&shape);
    }
    std::vector<ar_u8> mask(n * n);
    std::vector<ar_i32> work((n + 2) * n);
    ar_path_rasterize(&shape, mask.data(), n, n, n, 0, 0, AR_FILL_NONZERO, work.data());
    auto color = ink.packed();
    for (int v = 0; v < n; ++v)
        for (int u = 0; u < n; ++u)
            if (ar_rect_contains(clip, x0 + u, y0 + v))
            {
                auto &pixel = surface.pixels[(size_t)(v + y0) * surface.stride + x0 + u];
                pixel = ar__blend(pixel, color, mask[v * n + u]);
            }
}

float canvas_bi::measure(const std::wstring &label, font_bi font) const
{
    return fonts().width(utf8(label).c_str(), font.face, px(font.size * scale)) / scale;
}

void canvas_bi::text(rect_bi area, const std::wstring &label, font_bi font, ink_bi ink,
                     align_bi align, bool ellipsis)
{
    auto r = pixels(area);
    if (label.empty() || ar_rect_is_empty(ar_rect_intersect(r, clip)))
        return;
    int em = (std::max)(6, px(font.size * scale));
    auto &type = fonts();
    auto s = utf8(label);
    int width = type.width(s.c_str(), font.face, em);
    if (!ellipsis && width > r.w)
    {
        em = (std::max)(px(10 * scale), (int)((double)em * r.w / width));
        width = type.width(s.c_str(), font.face, em);
    }
    if (width > r.w)
    {
        // Trim at a UTF-8 character boundary. The full string may contain a
        // file name or a translated label several times as wide as its cell.
        int limit = r.w - type.width("…", font.face, em);
        size_t low = 0, high = s.size();
        while (low < high)
        {
            size_t mid = (low + high + 1) / 2;
            while (mid < s.size() && ((unsigned char)s[mid] & 0xc0) == 0x80)
                ++mid;
            if (type.width(s.substr(0, mid).c_str(), font.face, em) <= limit)
                low = mid;
            else
            {
                high = mid - 1;
                while (high && ((unsigned char)s[high] & 0xc0) == 0x80)
                    --high;
            }
        }
        s.resize(low);
        s += "…";
        width = type.width(s.c_str(), font.face, em);
    }
    int x = r.x;
    if (align == align_bi::right)
        x += r.w - width;
    if (align == align_bi::center)
        x += (r.w - width) / 2;
    auto bounds = ar_rect_intersect(clip, {r.x, r.y - em / 4, r.w, r.h + em / 2});
    type.draw(surface, bounds, x, r.y + px(r.h * 0.5f + em * 0.34f), s.c_str(), font.face, em, ink);
}

void canvas_bi::hudText(float x, float y, float height, float advance, const std::string &s, ink_bi ink)
{
    if (s.empty())
        return;
    int em = (std::max)(4, px(advance * scale / 0.55f));
    auto &type = fonts();
    int base = px(top + (y + height * 0.5f) * scale + em * 0.32f);
    const char *p = s.c_str();
    int index = 0;
    while (*p)
    {
        const char *start = p;
        ar_utf8_next(&p);
        char glyph[5]{};
        std::copy(start, p, glyph);
        int pen = px(left + (x + index++ * advance) * scale);
        if (pen >= clip.x + clip.w)
            break;
        if (glyph[0] != ' ')
            type.draw(surface, clip, pen, base, glyph, typeface_bi::mono, em, ink);
    }
}

bool window_buffer_bi::resize(HWND hwnd)
{
    RECT client{};
    if (!GetClientRect(hwnd, &client) || client.right <= 0 || client.bottom <= 0)
        return false;
    if (client.right == w && client.bottom == h)
        return true;
    try
    {
        buffer.resize((size_t)client.right * client.bottom);
    }
    catch (const std::bad_alloc &)
    {
        return false;
    }
    previous.clear();
    w = client.right;
    h = client.bottom;
    return true;
}

canvas_bi window_buffer_bi::canvas(float factor)
{
    return canvas_bi({buffer.data(), w, h, w}, factor);
}

bool window_buffer_bi::startTransition()
{
    BOOL enabled = FALSE;
    if (buffer.empty() || buffer.size() > 3000000 ||
        !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) || !enabled)
        return false;
    try { previous = buffer; }
    catch (const std::bad_alloc &) { return false; }
    start = GetTickCount64();
    return true;
}

bool window_buffer_bi::blendTransition()
{
    if (previous.empty()) return false;
    auto elapsed = GetTickCount64() - start;
    if (elapsed >= 140)
    {
        std::vector<ar_u32>().swap(previous);
        return false;
    }
    unsigned a = (unsigned)((140 - elapsed) * (140 - elapsed) * 256 / (140 * 140));
    for (size_t i = 0; i < buffer.size(); ++i)
    {
        auto mix = [&](unsigned mask) {
            return (((previous[i] & mask) * a + (buffer[i] & mask) * (256 - a)) >> 8) & mask;
        };
        buffer[i] = 0xff000000u | mix(0xff00ff) | mix(0xff00);
    }
    return true;
}

void window_buffer_bi::present(HDC dc) const
{
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, buffer.data(), &info, DIB_RGB_COLORS);
}

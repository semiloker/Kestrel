#ifndef CANVAS_BI_H
#define CANVAS_BI_H

#include <windows.h>
#include <string>
#include <vector>
#include <areole.h>

struct rect_bi
{
    float left, top, right, bottom;
};

struct size_bi
{
    float width, height;
};

struct ink_bi
{
    float r, g, b, a;
    constexpr ink_bi(float red = 0, float green = 0, float blue = 0, float alpha = 1)
        : r(red), g(green), b(blue), a(alpha) {}
    explicit constexpr ink_bi(int rgb)
        : r(((rgb >> 16) & 255) / 255.f), g(((rgb >> 8) & 255) / 255.f), b((rgb & 255) / 255.f), a(1) {}
    ar_color packed() const;
};

enum class align_bi { left, center, right };
enum class typeface_bi { regular, strong, mono };

struct font_bi
{
    float size;
    typeface_bi face = typeface_bi::regular;
};

struct typography_bi
{
    font_bi display{36, typeface_bi::strong}, title{26, typeface_bi::strong};
    font_bi header{20, typeface_bi::strong}, strong{15, typeface_bi::strong};
    font_bi value{14}, small{13}, label{12}, micro{11, typeface_bi::strong};
    font_bi mono{12, typeface_bi::mono};
};

// All coordinates are logical pixels. Views share a buffer and carry their
// own clip and transform, including the scaled preview in the overlay editor.
class canvas_bi
{
public:
    canvas_bi(ar_surface buffer, float scale);
    size_bi size() const;
    canvas_bi view(rect_bi area, float zoom) const;
    void clear(ink_bi color);
    void fill(rect_bi area, float radius, ink_bi color, float stroke = 0);
    void line(float x, float y, float x2, float y2, float width, ink_bi color);
    void mark(float x, float y, float side, ink_bi color);
    float measure(const std::wstring &text, font_bi font) const;
    void text(rect_bi area, const std::wstring &label, font_bi font, ink_bi color,
              align_bi align = align_bi::left, bool ellipsis = false);
    void hudText(float x, float y, float height, float advance, const std::string &s, ink_bi color);

private:
    ar_surface surface;
    ar_rect clip;
    float scale, left = 0, top = 0;
    ar_rect pixels(rect_bi area) const;
};

class window_buffer_bi
{
public:
    bool resize(HWND hwnd);
    canvas_bi canvas(float scale);
    bool startTransition();
    bool blendTransition();
    void present(HDC dc) const;
private:
    ULONGLONG start = 0;
    std::vector<ar_u32> previous, buffer;
    int w = 0, h = 0;
};

#endif

#include "draw_batteryinfo_bi.h"
#include "capture_compare_bi.h"
#include "app_identity_bi.h"
#include "paths_bi.h"
#include "i18n_bi.h"

#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cwchar>
#include <format>

namespace
{
    const float TABBAR_H = 56.0f;
    const float PAD = 20.0f;
    const float CONTENT_MAX = 1040.0f;
    const float CARD_R = 10.0f;
    const float CARD_PAD = 16.0f;
    const float CARD_GAP = 12.0f;

    const float RAIL_W = 152.0f;
    const float RAIL_ITEM_H = 36.0f;
    const float RAIL_GAP = 2.0f;

    const float ROW_H = 52.0f;
    const float METRIC_ROW_H = 64.0f;

    const float CHIP_ROW_W = 54.0f;
    const float CHIP_GRAPH_W = 58.0f;
    const float CHIP_H = 28.0f;
    const float CHIP_R = 6.0f;

    const float TOGGLE_W = 44.0f;
    const float TOGGLE_H = 24.0f;
    const float KNOB_R = 9.0f;

    const float BTN_H = 32.0f;
    const float BTN_R = 6.0f;

    const float SWATCH = 32.0f;
    const float SWATCH_GAP = 12.0f;

    const int MASTER_TOGGLE_INDEX = -100;
    const float FOOTER_H = 30.0f;
    const float COMPARISON_H = 376.0f;
    const size_t MAX_LAYOUT_CACHE_ENTRIES = 512;

    enum metric_color_bi
    {
        MC_NONE = -1,
        MC_CPU = 0,
        MC_GPU,
        MC_GPUMS,
        MC_POWER,
        MC_RAM,
        MC_COMMIT,
        MC_COUNT
    };

    const D2D1_COLOR_F METRIC_COLORS[MC_COUNT] = {
        D2D1::ColorF(0x82A0C2),
        D2D1::ColorF(0xA3BF8C),
        D2D1::ColorF(0xC98C8C),
        D2D1::ColorF(0xD9B585),
        D2D1::ColorF(0xBF99BF),
        D2D1::ColorF(0x8CBABD)};

    std::wstring wfmt(const wchar_t *format, ...)
    {
        wchar_t buffer[512];
        va_list args;
        va_start(args, format);
        int written = _vsnwprintf(buffer, 511, format, args);
        va_end(args);

        if (written < 0)
            written = 511;
        buffer[written] = L'\0';

        return std::wstring(buffer);
    }

    std::wstring widen(const std::string &s)
    {
        return paths_bi::utf8ToWide(s);
    }

    std::wstring minutesText(int minutes)
    {
        if (minutes < 0)
            return L"\u2014";
        if (minutes < 60)
            return wfmt(L"%d m", minutes);
        return wfmt(L"%d h %02d m", minutes / 60, minutes % 60);
    }

    bool inRect(const D2D1_RECT_F &r, POINT p)
    {
        return p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom;
    }

}

static D2D1_COLOR_F c(int hex) { return D2D1::ColorF(hex); }

static void applyDarkPalette(draw_batteryinfo_bi::palette_bi &pal)
{
    pal.bg = c(0x0F0F12);
    pal.surface = c(0x17171C);
    pal.inset = c(0x202027);
    pal.border = c(0x2E2E36);
    pal.borderStrong = c(0x3A3A44);
    pal.text = c(0xEBEBEB);
    pal.muted = c(0xC7C7C7);
    pal.faint = c(0x8A8A94);
    pal.disabled = c(0x5C5C66);
    pal.trackOff = c(0x3A3A44);
    pal.knob = c(0xF0F0F2);
    pal.ok = c(0x7FB894);
    pal.warn = c(0xD9B585);
    pal.bad = c(0xC98C8C);
}

static void applyLightPalette(draw_batteryinfo_bi::palette_bi &pal)
{
    pal.bg = c(0xFAFAFA);
    pal.surface = c(0xFFFFFF);
    pal.inset = c(0xEFEFF2);
    pal.border = c(0xE4E4E8);
    pal.borderStrong = c(0xCCCCCC);
    pal.text = c(0x1A1A1A);
    pal.muted = c(0x666666);
    pal.faint = c(0x90909A);
    pal.disabled = c(0xB4B4BC);
    pal.trackOff = c(0xC8C8D0);
    pal.knob = c(0xFFFFFF);
    pal.ok = c(0x3F8F63);
    pal.warn = c(0xB07A2B);
    pal.bad = c(0xB04A4A);
}

static void applyNordPalette(draw_batteryinfo_bi::palette_bi &pal)
{
    pal.bg = c(0x2E3440);
    pal.surface = c(0x3B4252);
    pal.inset = c(0x434C5E);
    pal.border = c(0x4C566A);
    pal.borderStrong = c(0x5E6A80);
    pal.text = c(0xD8DEE9);
    pal.muted = c(0xE5E9F0);
    pal.faint = c(0x8FBCBB);
    pal.disabled = c(0x616E88);
    pal.trackOff = c(0x4C566A);
    pal.knob = c(0xD8DEE9);
    pal.ok = c(0xA3BE8C);
    pal.warn = c(0xEBCB8B);
    pal.bad = c(0xBF616A);
}

static void applyDraculaPalette(draw_batteryinfo_bi::palette_bi &pal)
{
    pal.bg = c(0x282A36);
    pal.surface = c(0x44475A);
    pal.inset = c(0x363850);
    pal.border = c(0x555770);
    pal.borderStrong = c(0x666890);
    pal.text = c(0xF8F8F2);
    pal.muted = c(0xC0C0D0);
    pal.faint = c(0x9580D0);
    pal.disabled = c(0x6272A4);
    pal.trackOff = c(0x555770);
    pal.knob = c(0xF8F8F2);
    pal.ok = c(0x50FA7B);
    pal.warn = c(0xF1FA8C);
    pal.bad = c(0xFF5555);
}

static void applyGruvboxDarkPalette(draw_batteryinfo_bi::palette_bi &pal)
{
    pal.bg = c(0x282828);
    pal.surface = c(0x32302F);
    pal.inset = c(0x3C3836);
    pal.border = c(0x504945);
    pal.borderStrong = c(0x665C54);
    pal.text = c(0xEBDBD2);
    pal.muted = c(0xD5C4A1);
    pal.faint = c(0xA89984);
    pal.disabled = c(0x7C6F64);
    pal.trackOff = c(0x504945);
    pal.knob = c(0xEBDBD2);
    pal.ok = c(0x98971A);
    pal.warn = c(0xD79921);
    pal.bad = c(0xCC241D);
}

static const D2D1_COLOR_F paletteDefault[16] = {
    c(0x3366CC), c(0x4C7FB8), c(0x5E81AC), c(0x4C8C8C),
    c(0x4F9E7F), c(0x6E9E56), c(0x8CA352), c(0xB58A3C),
    c(0xC27B45), c(0xC25E5E), c(0xB54A5E), c(0xA65293),
    c(0x8A63B5), c(0x6C63B5), c(0x5B6478), c(0x7A7A80)};

static const D2D1_COLOR_F paletteDeuteranopia[16] = {
    c(0x3366CC), c(0x4488DD), c(0x5A9EE0), c(0x66AACC),
    c(0x88BBCC), c(0xAACCDD), c(0xDDCC88), c(0xEEBB77),
    c(0xEE9955), c(0xDD7733), c(0xCC6633), c(0xBB5566),
    c(0x996699), c(0x7777AA), c(0x667788), c(0x888890)};

static const D2D1_COLOR_F paletteProtanopia[16] = {
    c(0x3366CC), c(0x4488DD), c(0x6699DD), c(0x77AADD),
    c(0x99CCBB), c(0xBBEECC), c(0xDDEE88), c(0xEECC55),
    c(0xDDAA44), c(0xCC8833), c(0xBB7733), c(0xAA6677),
    c(0x886688), c(0x6666AA), c(0x557788), c(0x777790)};

static const D2D1_COLOR_F paletteTritanopia[16] = {
    c(0xCC3366), c(0xDD4488), c(0xDD6699), c(0xCC8877),
    c(0xBB9966), c(0xAABB66), c(0x88CC66), c(0x66CC77),
    c(0x44DD88), c(0x33CC99), c(0x44BBAA), c(0x6699BB),
    c(0x7777BB), c(0x8855AA), c(0x665577), c(0x777780)};

draw_batteryinfo_bi::draw_batteryinfo_bi() : accentColor(D2D1::ColorF(0x3366CC))
{
    nightMode = true;
    themeIndex = THEME_DARK;
    setTheme(THEME_DARK);
}

void draw_batteryinfo_bi::setTheme(int index, bool resetAccent)
{
    if (index < 0 || index >= THEME_COUNT)
        index = THEME_DARK;

    themeIndex = index;

    switch (index)
    {
    case THEME_LIGHT:
        nightMode = false;
        applyLightPalette(pal);
        colorPalette.assign(paletteDefault, paletteDefault + 16);
        break;
    case THEME_NORD:
        nightMode = true;
        applyNordPalette(pal);
        colorPalette.assign(paletteDefault, paletteDefault + 16);
        break;
    case THEME_DRACULA:
        nightMode = true;
        applyDraculaPalette(pal);
        colorPalette.assign(paletteDefault, paletteDefault + 16);
        break;
    case THEME_GRUVBOX:
        nightMode = true;
        applyGruvboxDarkPalette(pal);
        colorPalette.assign(paletteDefault, paletteDefault + 16);
        break;
    case THEME_DEUTERANOPIA_DARK:
        nightMode = true;
        applyDarkPalette(pal);
        colorPalette.assign(paletteDeuteranopia, paletteDeuteranopia + 16);
        if (resetAccent)
            accentColor = c(0x4488DD);
        break;
    case THEME_DEUTERANOPIA_LIGHT:
        nightMode = false;
        applyLightPalette(pal);
        colorPalette.assign(paletteDeuteranopia, paletteDeuteranopia + 16);
        if (resetAccent)
            accentColor = c(0x4488DD);
        break;
    case THEME_PROTANOPIA_DARK:
        nightMode = true;
        applyDarkPalette(pal);
        colorPalette.assign(paletteProtanopia, paletteProtanopia + 16);
        if (resetAccent)
            accentColor = c(0x4488DD);
        break;
    case THEME_PROTANOPIA_LIGHT:
        nightMode = false;
        applyLightPalette(pal);
        colorPalette.assign(paletteProtanopia, paletteProtanopia + 16);
        if (resetAccent)
            accentColor = c(0x4488DD);
        break;
    case THEME_TRITANOPIA_DARK:
        nightMode = true;
        applyDarkPalette(pal);
        colorPalette.assign(paletteTritanopia, paletteTritanopia + 16);
        if (resetAccent)
            accentColor = c(0xCC3366);
        break;
    case THEME_TRITANOPIA_LIGHT:
        nightMode = false;
        applyLightPalette(pal);
        colorPalette.assign(paletteTritanopia, paletteTritanopia + 16);
        if (resetAccent)
            accentColor = c(0xCC3366);
        break;
    default:
        nightMode = true;
        applyDarkPalette(pal);
        colorPalette.assign(paletteDefault, paletteDefault + 16);
        break;
    }
}

const wchar_t *draw_batteryinfo_bi::themeName(int index)
{
    switch (index)
    {
    case THEME_DARK:              return i18n_bi::tr("theme.dark", L"Dark");
    case THEME_LIGHT:             return i18n_bi::tr("theme.light", L"Light");
    case THEME_NORD:              return i18n_bi::tr("theme.nord", L"Nord");
    case THEME_DRACULA:           return i18n_bi::tr("theme.dracula", L"Dracula");
    case THEME_GRUVBOX:           return i18n_bi::tr("theme.gruvbox", L"Gruvbox");
    case THEME_DEUTERANOPIA_DARK: return i18n_bi::tr("theme.deuteranopia_dark", L"Deuteranopia (Dark)");
    case THEME_DEUTERANOPIA_LIGHT:return i18n_bi::tr("theme.deuteranopia_light", L"Deuteranopia (Light)");
    case THEME_PROTANOPIA_DARK:   return i18n_bi::tr("theme.protanopia_dark", L"Protanopia (Dark)");
    case THEME_PROTANOPIA_LIGHT:  return i18n_bi::tr("theme.protanopia_light", L"Protanopia (Light)");
    case THEME_TRITANOPIA_DARK:   return i18n_bi::tr("theme.tritanopia_dark", L"Tritanopia (Dark)");
    case THEME_TRITANOPIA_LIGHT:  return i18n_bi::tr("theme.tritanopia_light", L"Tritanopia (Light)");
    default:                      return i18n_bi::tr("theme.dark", L"Dark");
    }
}

bool draw_batteryinfo_bi::themeIsNight(int index) const
{
    switch (index)
    {
    case THEME_LIGHT:
    case THEME_DEUTERANOPIA_LIGHT:
    case THEME_PROTANOPIA_LIGHT:
    case THEME_TRITANOPIA_LIGHT:
        return false;
    default:
        return true;
    }
}

void draw_batteryinfo_bi::releaseDeviceResources()
{
    if (pBrush)
    {
        pBrush->Release();
        pBrush = nullptr;
    }

    rt = nullptr;
    hits.clear();
    clearLayoutCache();
}

draw_batteryinfo_bi::~draw_batteryinfo_bi()
{
    releaseDeviceResources();
}

bool draw_batteryinfo_bi::updateBrushes(ID2D1HwndRenderTarget *pRT)
{
    setTheme(themeIndex, false);  // keep the user's accent; only re-apply palette

    if (!pBrush && pRT)
        pRT->CreateSolidColorBrush(pal.text, &pBrush);

    return pBrush != nullptr;
}

bool draw_batteryinfo_bi::initBrush(ID2D1HwndRenderTarget *pRT)
{
    return updateBrushes(pRT);
}

bool draw_batteryinfo_bi::clearBackground(ID2D1HwndRenderTarget *pRT)
{
    pRT->Clear(pal.bg);
    return true;
}

D2D1_COLOR_F draw_batteryinfo_bi::accentText() const
{
    if (!nightMode)
        return accentColor;

    D2D1_COLOR_F c;
    c.r = accentColor.r + (1.0f - accentColor.r) * 0.22f;
    c.g = accentColor.g + (1.0f - accentColor.g) * 0.22f;
    c.b = accentColor.b + (1.0f - accentColor.b) * 0.22f;
    c.a = 1.0f;
    return c;
}

D2D1_COLOR_F draw_batteryinfo_bi::tint(const D2D1_COLOR_F &c, float alpha) const
{
    D2D1_COLOR_F out = c;
    out.a = alpha;
    return out;
}

const D2D1_COLOR_F &draw_batteryinfo_bi::metricColor(int index) const
{
    if (index < 0 || index >= MC_COUNT)
        return pal.faint;
    return METRIC_COLORS[index];
}

void draw_batteryinfo_bi::beginFrame(ID2D1HwndRenderTarget *pRT)
{
    rt = pRT;

    D2D1_SIZE_F size = pRT->GetSize();
    viewWidth = size.width;
    viewHeight = size.height;

    hits.clear();
    footerActive = false;
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}

float draw_batteryinfo_bi::contentLeft() const
{
    float usable = viewWidth - PAD * 2.0f;
    if (usable <= CONTENT_MAX)
        return PAD;
    return (viewWidth - CONTENT_MAX) * 0.5f;
}

float draw_batteryinfo_bi::contentRight() const
{
    float usable = viewWidth - PAD * 2.0f;
    if (usable <= CONTENT_MAX)
        return viewWidth - PAD;
    return (viewWidth + CONTENT_MAX) * 0.5f;
}

void draw_batteryinfo_bi::fillR(float l, float t, float r, float b, const D2D1_COLOR_F &c)
{
    pBrush->SetColor(c);
    D2D1_RECT_F rect = D2D1::RectF(l, t, r, b);
    rt->FillRectangle(&rect, pBrush);
}

void draw_batteryinfo_bi::fillRR(float l, float t, float r, float b, float radius,
                                 const D2D1_COLOR_F &c)
{
    pBrush->SetColor(c);
    D2D1_ROUNDED_RECT rr = {D2D1::RectF(l, t, r, b), radius, radius};
    rt->FillRoundedRectangle(rr, pBrush);
}

void draw_batteryinfo_bi::strokeRR(float l, float t, float r, float b, float radius,
                                   const D2D1_COLOR_F &c, float width)
{
    pBrush->SetColor(c);
    float inset = width * 0.5f;
    D2D1_ROUNDED_RECT rr = {D2D1::RectF(l + inset, t + inset, r - inset, b - inset),
                            radius, radius};
    rt->DrawRoundedRectangle(rr, pBrush, width);
}

void draw_batteryinfo_bi::fillEl(float cx, float cy, float radius, const D2D1_COLOR_F &c)
{
    pBrush->SetColor(c);
    D2D1_ELLIPSE e = {D2D1::Point2F(cx, cy), radius, radius};
    rt->FillEllipse(e, pBrush);
}

void draw_batteryinfo_bi::line(float x1, float y1, float x2, float y2,
                               const D2D1_COLOR_F &c, float width)
{
    pBrush->SetColor(c);
    rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), pBrush, width);
}

void draw_batteryinfo_bi::txt(IDWriteTextFormat *f, float l, float t, float r, float b,
                              const D2D1_COLOR_F &c, const std::wstring &s,
                              DWRITE_TEXT_ALIGNMENT align, bool clip)
{
    if (!f || s.empty())
        return;

    pBrush->SetColor(c);

    if (dwriteFactory && s.size() < 256)
    {
        LayoutKey key(s, f, r - l, b - t, align);
        std::unordered_map<LayoutKey, IDWriteTextLayout*, LayoutHash>::iterator it = layoutCache.find(key);
        IDWriteTextLayout *layout = nullptr;

        if (it != layoutCache.end())
        {
            layout = it->second;
        }
        else
        {
            HRESULT hr = dwriteFactory->CreateTextLayout(
                s.c_str(), (UINT32)s.size(), f, r - l, b - t, &layout);
            if (SUCCEEDED(hr) && layout)
            {
                layout->SetTextAlignment(align);
                if (layoutCache.size() >= MAX_LAYOUT_CACHE_ENTRIES)
                    clearLayoutCache();
                layoutCache[key] = layout;
            }
        }

        if (layout)
        {
            rt->DrawTextLayout(D2D1::Point2F(l, t), layout, pBrush,
                               clip ? D2D1_DRAW_TEXT_OPTIONS_CLIP : D2D1_DRAW_TEXT_OPTIONS_NONE);
            return;
        }
    }

    f->SetTextAlignment(align);
    rt->DrawText(s.c_str(), (UINT32)s.length(), f, D2D1::RectF(l, t, r, b), pBrush,
                 clip ? D2D1_DRAW_TEXT_OPTIONS_CLIP : D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void draw_batteryinfo_bi::clearLayoutCache()
{
    for (std::unordered_map<LayoutKey, IDWriteTextLayout*, LayoutHash>::iterator it = layoutCache.begin();
         it != layoutCache.end(); ++it)
    {
        if (it->second)
            it->second->Release();
    }
    layoutCache.clear();
}

void draw_batteryinfo_bi::bar(float l, float t, float w, float h, float fraction,
                              const D2D1_COLOR_F &c)
{
    float radius = h * 0.5f;
    fillRR(l, t, l + w, t + h, radius, pal.inset);

    if (fraction <= 0.0f)
        return;
    if (fraction > 1.0f)
        fraction = 1.0f;

    float filled = w * fraction;

    if (filled < h)
    {
        if (filled < 2.0f)
            filled = 2.0f;
        fillR(l, t, l + filled, t + h, c);
    }
    else
    {
        fillRR(l, t, l + filled, t + h, radius, c);
    }
}

void draw_batteryinfo_bi::card(float l, float t, float r, float b)
{
    fillRR(l, t, r, b, CARD_R, pal.surface);
    strokeRR(l, t, r, b, CARD_R, pal.border, 1.0f);
}

void draw_batteryinfo_bi::eyebrow(init_dwrite_bi *dw, float x, float y, const std::wstring &s)
{
    txt(dw->pTextFormatMicro, x, y, x + 400.0f, y + 13.0f, pal.faint, s);
}

void draw_batteryinfo_bi::statCell(init_dwrite_bi *dw, float x, float y, float w,
                                   const std::wstring &label, const std::wstring &value,
                                   bool missing)
{
    txt(dw->pTextFormatMicro, x, y, x + w, y + 13.0f, pal.faint, label);
    txt(dw->pTextFormatStrong, x, y + 17.0f, x + w, y + 36.0f,
        missing ? pal.faint : pal.text, value);
}

void draw_batteryinfo_bi::toggle(float x, float y, bool on, bool dimmed)
{
    if (dimmed)
    {
        fillRR(x, y, x + TOGGLE_W, y + TOGGLE_H, TOGGLE_H * 0.5f, pal.inset);
        strokeRR(x, y, x + TOGGLE_W, y + TOGGLE_H, TOGGLE_H * 0.5f, pal.borderStrong, 1.0f);
    }
    else
    {
        fillRR(x, y, x + TOGGLE_W, y + TOGGLE_H, TOGGLE_H * 0.5f,
               on ? accentColor : pal.trackOff);
    }

    float knobX = on ? (x + TOGGLE_W - 3.0f - KNOB_R) : (x + 3.0f + KNOB_R);
    fillEl(knobX, y + TOGGLE_H * 0.5f, KNOB_R, dimmed ? pal.disabled : pal.knob);
}

void draw_batteryinfo_bi::chip(init_dwrite_bi *dw, float x, float y, float w,
                               const std::wstring &label, bool on, bool dimmed)
{
    if (dimmed)
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.inset);
        strokeRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.border, 1.0f);
        txt(dw->pTextFormatMicro, x, y, x + w, y + CHIP_H, pal.disabled, label,
            DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    else if (on)
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, accentColor);
        txt(dw->pTextFormatMicro, x, y, x + w, y + CHIP_H, D2D1::ColorF(0xFFFFFF), label,
            DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    else
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.inset);
        strokeRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.border, 1.0f);
        txt(dw->pTextFormatMicro, x, y, x + w, y + CHIP_H, pal.faint, label,
            DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void draw_batteryinfo_bi::button(init_dwrite_bi *dw, float x, float y, float w,
                                 const std::wstring &label, bool primary, bool hot)
{
    if (primary)
    {
        fillRR(x, y, x + w, y + BTN_H, BTN_R, accentColor);
        txt(dw->pTextFormatSmall, x, y, x + w, y + BTN_H, D2D1::ColorF(0xFFFFFF), label,
            DWRITE_TEXT_ALIGNMENT_CENTER);

        if (hot)
            hoverRing(x, y, x + w, y + BTN_H, BTN_R);
    }
    else
    {
        if (hot)
            hoverFill(x, y, x + w, y + BTN_H, BTN_R);

        strokeRR(x, y, x + w, y + BTN_H, BTN_R, hot ? pal.faint : pal.border, 1.0f);
        txt(dw->pTextFormatSmall, x, y, x + w, y + BTN_H, pal.text, label,
            DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void draw_batteryinfo_bi::logoMark(float x, float y, float size)
{
    ID2D1Factory *factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory)
        return;

    ID2D1PathGeometry *geometry = nullptr;
    if (FAILED(factory->CreatePathGeometry(&geometry)) || !geometry)
    {
        factory->Release();
        return;
    }

    ID2D1GeometrySink *sink = nullptr;
    if (FAILED(geometry->Open(&sink)) || !sink)
    {
        geometry->Release();
        factory->Release();
        return;
    }

    float s = size / 256.0f;
    float oy = y + 10.0f * s;

    struct wing
    {
        float cx1, cy1, ex1, ey1;
        float cx2, cy2, ex2, ey2;
    };

    const wing wings[2] = {
        {198.0f, 82.0f, 244.0f, 182.0f, 172.0f, 126.0f, 128.0f, 108.0f},
        {58.0f, 82.0f, 12.0f, 182.0f, 84.0f, 126.0f, 128.0f, 108.0f}};

    for (int i = 0; i < 2; ++i)
    {
        const wing &w = wings[i];

        sink->BeginFigure(D2D1::Point2F(x + 128.0f * s, oy + 54.0f * s),
                          D2D1_FIGURE_BEGIN_FILLED);

        sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
            D2D1::Point2F(x + w.cx1 * s, oy + w.cy1 * s),
            D2D1::Point2F(x + w.ex1 * s, oy + w.ey1 * s)));

        sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
            D2D1::Point2F(x + w.cx2 * s, oy + w.cy2 * s),
            D2D1::Point2F(x + w.ex2 * s, oy + w.ey2 * s)));

        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }

    sink->Close();
    sink->Release();

    pBrush->SetColor(pal.text);
    rt->FillGeometry(geometry, pBrush);

    geometry->Release();
    factory->Release();
}

void draw_batteryinfo_bi::hoverRing(float l, float t, float r, float b, float radius)
{
    strokeRR(l - 2.0f, t - 2.0f, r + 2.0f, b + 2.0f, radius + 2.0f, accentText(), 1.5f);
}

void draw_batteryinfo_bi::hoverFill(float l, float t, float r, float b, float radius)
{
    fillRR(l, t, r, b, radius, tint(pal.text, nightMode ? 0.07f : 0.045f));
}

void draw_batteryinfo_bi::pushHit(const D2D1_RECT_F &rect, int kind, int index, bool *state)
{
    hit_bi h;
    h.rect = rect;
    h.kind = kind;
    h.index = index;
    h.state = state;
    hits.push_back(h);
}

void draw_batteryinfo_bi::setTab(selected_option tab)
{
    if (tab == selectedTab)
        return;

    tabScroll[selectedTab] = scrollOffsetY;
    selectedTab = tab;
    scrollOffsetY = tabScroll[tab];
    contentHeight = 0.0f;
}

void draw_batteryinfo_bi::setSettingsGroup(int g)
{
    if (g < 0 || g >= GROUP_COUNT || g == settingsGroup)
        return;

    expandedMetric = -1;
    settingsGroup = g;
    scrollOffsetY = 0.0f;
    contentHeight = 0.0f;
}

void draw_batteryinfo_bi::clampScroll()
{
    float maxScroll = contentHeight - viewHeight;
    if (maxScroll < 0.0f)
        maxScroll = 0.0f;

    if (scrollOffsetY > maxScroll)
        scrollOffsetY = maxScroll;
    if (scrollOffsetY < 0.0f)
        scrollOffsetY = 0.0f;
}

void draw_batteryinfo_bi::scrollBy(float amount)
{
    scrollOffsetY += amount;
    clampScroll();
}

const draw_batteryinfo_bi::hit_bi *draw_batteryinfo_bi::findHit(POINT cursorPos) const
{
    for (size_t i = 0; i < hits.size(); ++i)
    {
        const hit_bi &h = hits[i];

        if (h.kind != HIT_TAB && h.rect.top < TABBAR_H)
            continue;

        if (inRect(h.rect, cursorPos))
            return &h;
    }
    return nullptr;
}

bool draw_batteryinfo_bi::isHovered(int kind, int index) const
{
    return hoverKind == kind && hoverIndex == index;
}

bool draw_batteryinfo_bi::setHover(POINT cursorPos)
{
    if (scrollDragging)
        return false;

    const hit_bi *h = findHit(cursorPos);

    int kind = h ? h->kind : (int)HIT_NONE;
    int index = h ? h->index : -1;

    if (kind == hoverKind && index == hoverIndex)
        return false;

    hoverKind = kind;
    hoverIndex = index;
    return true;
}

bool draw_batteryinfo_bi::clearHover()
{
    if (hoverKind == HIT_NONE && hoverIndex == -1)
        return false;

    hoverKind = HIT_NONE;
    hoverIndex = -1;
    return true;
}

bool draw_batteryinfo_bi::isOverInteractive(POINT cursorPos) const
{
    if (findHit(cursorPos))
        return true;

    return scrollActive && cursorPos.x >= viewWidth - 16.0f &&
           cursorPos.y >= scrollTrackTop &&
           cursorPos.y <= scrollTrackTop + scrollTrackHeight;
}

bool draw_batteryinfo_bi::beginScrollDrag(POINT cursorPos)
{
    if (!scrollActive)
        return false;

    if (cursorPos.x < viewWidth - 16.0f || cursorPos.x > viewWidth)
        return false;

    if (cursorPos.y < scrollTrackTop || cursorPos.y > scrollTrackTop + scrollTrackHeight)
        return false;

    if (cursorPos.y >= scrollThumbRect.top && cursorPos.y <= scrollThumbRect.bottom)
    {
        scrollDragging = true;
        dragStartY = (float)cursorPos.y;
        dragStartOffset = scrollOffsetY;
        return true;
    }

    float page = (viewHeight - TABBAR_H) * 0.85f;
    scrollBy(cursorPos.y < scrollThumbRect.top ? -page : page);
    return true;
}

void draw_batteryinfo_bi::updateScrollDrag(POINT cursorPos)
{
    if (!scrollDragging)
        return;

    float usable = scrollTrackHeight - scrollThumbHeight;
    if (usable <= 0.0f)
        return;

    float maxScroll = contentHeight - viewHeight;
    if (maxScroll <= 0.0f)
        return;

    float delta = ((float)cursorPos.y - dragStartY) * (maxScroll / usable);

    scrollOffsetY = dragStartOffset + delta;
    clampScroll();
}

void draw_batteryinfo_bi::endScrollDrag()
{
    scrollDragging = false;
}

bool draw_batteryinfo_bi::beginGraphHeightDrag(POINT cursorPos, overlay_bi *ov)
{
    if (selectedTab != APPEARANCE)
        return false;

    // Generous padding so the thin track is easy to grab.
    const float padX = 10.0f;
    const float padY = 12.0f;
    if (cursorPos.x < graphSliderTrack.left - padX || cursorPos.x > graphSliderTrack.right + padX ||
        cursorPos.y < graphSliderTrack.top - padY || cursorPos.y > graphSliderTrack.bottom + padY)
        return false;

    graphHeightDragging = true;
    updateGraphHeightDrag(cursorPos, ov);
    return true;
}

void draw_batteryinfo_bi::updateGraphHeightDrag(POINT cursorPos, overlay_bi *ov)
{
    if (!ov)
        return;
    float w = graphSliderTrack.right - graphSliderTrack.left;
    if (w < 1.0f)
        return;
    float frac = (cursorPos.x - graphSliderTrack.left) / w;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    ov->graphHeightMultiplier = 0.5f + frac * 2.5f;
}

void draw_batteryinfo_bi::drawFooter(init_dwrite_bi *dw, const std::wstring &text)
{
    float top = viewHeight - FOOTER_H;

    fillR(0.0f, top, viewWidth, viewHeight, pal.bg);
    line(0.0f, top, viewWidth, top, pal.border, 1.0f);

    txt(dw->pTextFormatMicro, 0.0f, top, viewWidth, viewHeight, pal.faint, text,
        DWRITE_TEXT_ALIGNMENT_CENTER);

    footerActive = true;
}

void draw_batteryinfo_bi::drawScrollbar()
{
    scrollActive = contentHeight > viewHeight;

    if (!scrollActive)
    {
        scrollThumbRect = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
        return;
    }

    scrollTrackTop = TABBAR_H + 4.0f;
    scrollTrackHeight = viewHeight - scrollTrackTop - 4.0f -
                        (footerActive ? FOOTER_H : 0.0f);

    float visible = (viewHeight - TABBAR_H) / (contentHeight - TABBAR_H);
    if (visible > 1.0f)
        visible = 1.0f;

    scrollThumbHeight = scrollTrackHeight * visible;
    if (scrollThumbHeight < 32.0f)
        scrollThumbHeight = 32.0f;

    float maxScroll = contentHeight - viewHeight;
    float progress = (maxScroll > 0.0f) ? (scrollOffsetY / maxScroll) : 0.0f;
    float barY = scrollTrackTop + progress * (scrollTrackHeight - scrollThumbHeight);

    float width = scrollDragging ? 7.0f : 5.0f;
    float x = viewWidth - 5.0f - width;

    scrollThumbRect = D2D1::RectF(x, barY, x + width, barY + scrollThumbHeight);

    fillRR(x + width * 0.5f - 1.5f, scrollTrackTop, x + width * 0.5f + 1.5f,
           scrollTrackTop + scrollTrackHeight, 1.5f, pal.inset);

    fillRR(x, barY, x + width, barY + scrollThumbHeight, width * 0.5f,
           scrollDragging ? accentText() : pal.disabled);
}

void draw_batteryinfo_bi::drawTabBar(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw)
{
    rt = pRT;

    D2D1_SIZE_F size = pRT->GetSize();
    viewWidth = size.width;

    fillR(0.0f, 0.0f, viewWidth, TABBAR_H, pal.bg);

    logoMark(PAD, 15.0f, 26.0f);
    txt(dw->pTextFormatStrong, PAD + 34.0f, 19.0f, PAD + 110.0f, 37.0f, pal.text, L"Kestrel");

    const wchar_t *labels[TAB_COUNT] = {
        i18n_bi::tr("tab.battery", L"Battery"),
        i18n_bi::tr("tab.settings", L"Settings"),
        i18n_bi::tr("tab.capture", L"Capture"),
        i18n_bi::tr("tab.appearance", L"Appearance"),
        i18n_bi::tr("tab.about", L"About")};
    float widths[TAB_COUNT]{};
    float x = 126.0f;
    float spacing = 16.0f;
    float available = viewWidth - x - PAD - spacing * (TAB_COUNT - 1);
    float total = 0;
    for (int i = 0; i < TAB_COUNT; ++i)
    {
        IDWriteTextLayout *layout = nullptr;
        widths[i] = 68;
        if (dwriteFactory && SUCCEEDED(dwriteFactory->CreateTextLayout(labels[i], (UINT32)wcslen(labels[i]),
                dw->pTextFormatValue, 500, 40, &layout)))
        {
            DWRITE_TEXT_METRICS m{};
            if (SUCCEEDED(layout->GetMetrics(&m)))
                widths[i] = ceilf(m.width) + 2;
            layout->Release();
        }
        total += widths[i];
    }
    if (total > available)
        for (float &w : widths)
            w *= available / total;
    D2D1_COLOR_F active = accentText();

    for (int i = 0; i < TAB_COUNT; ++i)
    {
        bool on = (selectedTab == (selected_option)i);
        bool hot = isHovered(HIT_TAB, i);

        txt(dw->pTextFormatValue, x, 19.0f, x + widths[i] + 6.0f, 37.0f,
            on ? active : (hot ? pal.text : pal.muted), labels[i]);

        if (on)
            fillRR(x, 54.0f, x + widths[i], 56.0f, 1.0f, active);
        else if (hot)
            fillRR(x, 54.0f, x + widths[i], 56.0f, 1.0f, pal.borderStrong);

        pushHit(D2D1::RectF(x - 8.0f, 0.0f, x + widths[i] + 8.0f, TABBAR_H), HIT_TAB, i, nullptr);

        x += widths[i] + spacing;
    }

    line(0.0f, TABBAR_H, viewWidth, TABBAR_H, pal.borderStrong, 1.0f);
}

void draw_batteryinfo_bi::drawBatteryTab(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw,
                                         batteryinfo_bi *bi)
{
    beginFrame(pRT);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float IW = IR - IX;
    float shift = -scrollOffsetY;

    if (!bi || !bi->present)
    {
        float top = TABBAR_H + PAD + shift;
        card(L, top, R, top + 96.0f);
        txt(dw->pTextFormatStrong, IX, top + 24.0f, IR, top + 44.0f, pal.text,
            i18n_bi::tr("batt.none", L"No battery detected"));
        txt(dw->pTextFormatLabel, IX, top + 50.0f, IR, top + 68.0f, pal.muted,
            i18n_bi::tr("batt.none.desc",
                L"The battery device did not answer. Kestrel still reads CPU, GPU and memory."));
        contentHeight = top + 96.0f + scrollOffsetY + PAD;
        clampScroll();
        return;
    }

    bool charging = bi->info_1s.charging;
    bool discharging = bi->info_1s.discharging;

    const D2D1_COLOR_F &stateColor = charging ? pal.ok : (discharging ? pal.warn : pal.muted);
    std::wstring stateText = charging ? i18n_bi::tr("batt.charging", L"Charging")
                                      : (discharging ? i18n_bi::tr("batt.discharging", L"Discharging")
                                                     : i18n_bi::tr("batt.idle", L"Idle"));

    float y = TABBAR_H + PAD + shift;

    card(L, y, R, y + 136.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("batt.charge", L"CHARGE"));

    if (bi->info_1s.chargeValid)
    {
        std::wstring whole = wfmt(L"%.0f", bi->info_1s.chargePercent);
        txt(dw->pTextFormatDisplay, IX, y + 31.0f, IX + 120.0f, y + 73.0f, pal.text, whole);

        float offset = (float)whole.length() * 19.0f + 4.0f;
        txt(dw->pTextFormatHeader, IX + offset, y + 50.0f, IX + offset + 30.0f, y + 72.0f,
            pal.muted, L"%");
    }
    else
    {
        txt(dw->pTextFormatDisplay, IX, y + 31.0f, IX + 120.0f, y + 73.0f, pal.faint, L"\u2014");
    }

    float pillW = 100.0f;
    fillRR(IR - pillW, y + 18.0f, IR, y + 42.0f, 12.0f, tint(stateColor, 0.16f));
    txt(dw->pTextFormatLabel, IR - pillW, y + 18.0f, IR, y + 42.0f, stateColor, stateText,
        DWRITE_TEXT_ALIGNMENT_CENTER);

    if (bi->info_1s.rateValid)
    {
        txt(dw->pTextFormatHeader, IR - 200.0f, y + 47.0f, IR, y + 73.0f, pal.text,
            wfmt(L"%.1f W", bi->info_1s.rateW), DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    else
    {
        txt(dw->pTextFormatHeader, IR - 200.0f, y + 47.0f, IR, y + 73.0f, pal.faint, L"\u2014",
            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    float fraction = bi->info_1s.chargeValid ? (float)(bi->info_1s.chargePercent / 100.0) : 0.0f;
    bar(IX, y + 91.0f, IW, 10.0f, fraction, accentColor);

    if (bi->info_1s.remainingValid && bi->info_static.capacityValid)
    {
        txt(dw->pTextFormatLabel, IX, y + 109.0f, IX + 260.0f, y + 124.0f, pal.muted,
            wfmt(L"%.1f Wh of %.1f Wh", bi->info_1s.remainingWh, bi->info_static.fullChargedWh));
    }

    int left = discharging ? bi->info_10s.minutesToEmpty : bi->info_10s.minutesToFull;
    if (left >= 0)
    {
        txt(dw->pTextFormatLabel, IR - 220.0f, y + 109.0f, IR, y + 124.0f, pal.muted,
            wfmt(discharging ? i18n_bi::trf("batt.time_left", L"%ls left")
                             : i18n_bi::trf("batt.time_to_full", L"%ls to full"),
                 minutesText(left).c_str()),
            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    y += 136.0f + CARD_GAP;

    card(L, y, R, y + 108.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("batt.health", L"HEALTH"));

    if (bi->info_static.wearValid)
    {
        double health = 100.0 - bi->info_static.wearPercent;

        const D2D1_COLOR_F &wearColor = (bi->info_static.wearPercent < 15.0)
                                            ? pal.ok
                                            : (bi->info_static.wearPercent < 30.0 ? pal.warn : pal.bad);

        txt(dw->pTextFormatHeader, IX, y + 32.0f, IX + 70.0f, y + 56.0f, pal.text,
            wfmt(L"%.0f%%", health));
        txt(dw->pTextFormatSmall, IX + 52.0f, y + 37.0f, IX + 260.0f, y + 55.0f, pal.muted,
            i18n_bi::tr("batt.of_design", L"of design capacity"));
        txt(dw->pTextFormatLabel, IR - 160.0f, y + 37.0f, IR, y + 55.0f, wearColor,
            wfmt(i18n_bi::trf("batt.wear", L"%.0f%% wear"), bi->info_static.wearPercent),
            DWRITE_TEXT_ALIGNMENT_TRAILING);

        bar(IX, y + 67.0f, IW, 8.0f, (float)(health / 100.0), wearColor);
    }
    else
    {
        txt(dw->pTextFormatSmall, IX, y + 40.0f, IR, y + 58.0f, pal.faint,
            i18n_bi::tr("batt.no_design", L"This battery does not report a design capacity."));
    }

    if (bi->info_static.cycleCountValid)
    {
        txt(dw->pTextFormatLabel, IX, y + 85.0f, IX + 200.0f, y + 100.0f, pal.muted,
            wfmt(i18n_bi::trf("batt.cycles", L"%d cycles"), bi->info_static.cycleCount));
    }
    else
    {
        txt(dw->pTextFormatLabel, IX, y + 85.0f, IX + 200.0f, y + 100.0f, pal.faint,
            i18n_bi::tr("batt.cycles_unavailable", L"cycle count unavailable"));
    }

    if (bi->info_static.capacityValid)
    {
        txt(dw->pTextFormatLabel, IR - 280.0f, y + 85.0f, IR, y + 100.0f, pal.muted,
            wfmt(i18n_bi::trf("batt.design_full", L"%.1f Wh design \u00B7 %.1f Wh full"),
                 bi->info_static.designedWh, bi->info_static.fullChargedWh),
            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    y += 108.0f + CARD_GAP;

    struct detail_cell
    {
        const wchar_t *label;
        std::wstring value;
        bool missing;
    };

    detail_cell details[7] = {
        {i18n_bi::tr("batt.chemistry", L"CHEMISTRY"), widen(bi->info_static.Chemistry), false},
        {i18n_bi::tr("batt.power_state", L"POWER STATE"),
         bi->info_1s.onLine ? i18n_bi::tr("batt.on_mains", L"On mains")
                            : i18n_bi::tr("batt.on_battery", L"On battery"),
         false},
        {i18n_bi::tr("batt.voltage", L"VOLTAGE"),
         bi->info_1s.voltageValid ? wfmt(L"%.2f V", bi->info_1s.voltageV) : L"\u2014",
         !bi->info_1s.voltageValid},
        {i18n_bi::tr("batt.power_draw", L"POWER DRAW"),
         bi->info_1s.rateValid ? wfmt(L"%.2f W", bi->info_1s.rateW) : L"\u2014",
         !bi->info_1s.rateValid},
        {i18n_bi::tr("batt.temperature", L"TEMPERATURE"),
         bi->info_1s.tempValid ? wfmt(L"%.1f \u00B0C", bi->info_1s.tempC) : L"\u2014",
         !bi->info_1s.tempValid},
        {i18n_bi::tr("batt.time_to_empty", L"TIME TO EMPTY"),
         minutesText(bi->info_10s.minutesToEmpty),
         bi->info_10s.minutesToEmpty < 0},
        {i18n_bi::tr("batt.time_to_full_label", L"TIME TO FULL"),
         minutesText(bi->info_10s.minutesToFull),
         bi->info_10s.minutesToFull < 0}};

    const int detailCount = (int)(sizeof(details) / sizeof(details[0]));
    int cols = (IW > 660.0f) ? 3 : 2;
    int detailRows = (detailCount + cols - 1) / cols;

    float gap = 16.0f;
    float colW = (IW - gap * (float)(cols - 1)) / (float)cols;
    float detailH = 41.0f + (float)detailRows * 48.0f + 14.0f;

    card(L, y, R, y + detailH);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("batt.details", L"DETAILS"));

    for (int i = 0; i < detailCount; ++i)
    {
        float cx = IX + (float)(i % cols) * (colW + gap);
        float cy = y + 41.0f + (float)(i / cols) * 48.0f;

        statCell(dw, cx, cy, colW, details[i].label, details[i].value, details[i].missing);
    }

    y += detailH + CARD_GAP;

    card(L, y, R, y + 124.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("batt.alerts", L"ALERTS"));

    bool alerts = bi->info_static.alertsValid;

    txt(dw->pTextFormatValue, IX, y + 41.0f, IX + 240.0f, y + 61.0f, pal.text,
        i18n_bi::tr("batt.low", L"Low battery"));
    txt(dw->pTextFormatSmall, IR - 160.0f, y + 41.0f, IR, y + 61.0f,
        alerts ? pal.muted : pal.faint,
        alerts ? wfmt(L"%.1f Wh", bi->info_static.alert1Wh) : i18n_bi::tr("batt.not_set", L"Not set"),
        DWRITE_TEXT_ALIGNMENT_TRAILING);

    line(IX, y + 72.0f, IR, y + 72.0f, pal.border, 1.0f);

    txt(dw->pTextFormatValue, IX, y + 83.0f, IX + 240.0f, y + 103.0f, pal.text,
        i18n_bi::tr("batt.critical", L"Critical battery"));
    txt(dw->pTextFormatSmall, IR - 160.0f, y + 83.0f, IR, y + 103.0f,
        alerts ? pal.muted : pal.faint,
        alerts ? wfmt(L"%.1f Wh", bi->info_static.alert2Wh) : i18n_bi::tr("batt.not_set", L"Not set"),
        DWRITE_TEXT_ALIGNMENT_TRAILING);

    y += 124.0f + CARD_GAP;

    // Firmware identity. Age is the one number here that earns its place: it is
    // what makes a wear percentage mean something.
    detail_cell identity[5] = {
        {i18n_bi::tr("batt.manufacturer", L"MANUFACTURER"),
         bi->info_static.manufacturerValid ? widen(bi->info_static.Manufacturer) : L"\u2014",
         !bi->info_static.manufacturerValid},
        {i18n_bi::tr("batt.model", L"MODEL"),
         bi->info_static.deviceNameValid ? widen(bi->info_static.DeviceName) : L"\u2014",
         !bi->info_static.deviceNameValid},
        {i18n_bi::tr("batt.serial", L"SERIAL"),
         bi->info_static.serialValid ? widen(bi->info_static.SerialNumber) : L"\u2014",
         !bi->info_static.serialValid},
        {i18n_bi::tr("batt.manufactured", L"MANUFACTURED"),
         bi->info_static.manufactureDateValid ? widen(bi->info_static.ManufactureDate) : L"\u2014",
         !bi->info_static.manufactureDateValid},
        {i18n_bi::tr("batt.age", L"AGE"),
         bi->info_static.manufactureDateValid ? widen(bi->info_static.Age) : L"\u2014",
         !bi->info_static.manufactureDateValid}};

    const int identityCount = (int)(sizeof(identity) / sizeof(identity[0]));
    int idCols = (IW > 660.0f) ? 3 : 2;
    int idRows = (identityCount + idCols - 1) / idCols;
    float idColW = (IW - gap * (float)(idCols - 1)) / (float)idCols;
    float identityH = 41.0f + (float)idRows * 48.0f + 14.0f;

    card(L, y, R, y + identityH);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("batt.battery", L"BATTERY"));

    for (int i = 0; i < identityCount; ++i)
    {
        float cx = IX + (float)(i % idCols) * (idColW + gap);
        float cy = y + 41.0f + (float)(i / idCols) * 48.0f;

        statCell(dw, cx, cy, idColW, identity[i].label, identity[i].value, identity[i].missing);
    }

    y += identityH + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(dw, i18n_bi::tr("batt.footer",
        L"Windows owns these thresholds. Kestrel only reads them."));
    drawScrollbar();
}

int draw_batteryinfo_bi::buildGroupRows(int group, overlay_bi *ov, resource_usage_bi *ru,
                                        batteryinfo_bi *bi, std::vector<row_bi> &out) const
{
    out.clear();

    if (!ov || !ru || !bi)
        return 0;

    bool frameOk = ov->hud.metrics[HUD_M_FPS].available;
    bool powerOk = ru->cpuInfo.packagePowerAvailable;
    row_bi r;

    switch (group)
    {
    case GROUP_OVERLAY:
        r = {i18n_bi::tr("metric.display_info", L"Display info row"),
             &ov->hud.showDisplay, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.display_info.desc",
                 L"Monitor, resolution and refresh at the top")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.frame_percentiles", L"Frame time percentiles"),
             &ov->hud.showLows, nullptr, MC_NONE, frameOk,
             i18n_bi::tr("metric.frame_percentiles.desc",
                 L"Worst-case 1% and 0.1% low FPS (LOW:)")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.network", L"Network speeds"),
             &ov->hud.showNetwork, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.network.desc", L"Download and upload speeds (DW:/UP:)"), HUD_M_NETDOWN};
        out.push_back(r);
        r = {i18n_bi::tr("metric.disk", L"Disk usage"),
             &ov->hud.showDisk, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.disk.desc", L"Disk space used on the system drive (DSK:)"), HUD_M_DISK};
        out.push_back(r);
        break;

    case GROUP_FRAME:
        r = {i18n_bi::tr("metric.frame_rate", L"Frame rate"),
             &ov->hud.metrics[HUD_M_FPS].show,
             &ov->hud.metrics[HUD_M_FPS].graphed, MC_CPU, frameOk,
             i18n_bi::tr("metric.frame_rate.desc",
                 L"Frames per second (FPS:), on its own scale"), HUD_M_FPS};
        out.push_back(r);
        r = {i18n_bi::tr("metric.frame_interval", L"Frame interval"),
             &ov->hud.metrics[HUD_M_PRE].show,
             &ov->hud.metrics[HUD_M_PRE].graphed, MC_CPU, frameOk,
             i18n_bi::tr("metric.frame_interval.desc", L"Milliseconds between frames (PRE:)"),
             HUD_M_PRE};
        out.push_back(r);
        r = {i18n_bi::tr("metric.gpu_ms", L"GPU milliseconds"),
             &ov->hud.metrics[HUD_M_GPUMS].show,
             &ov->hud.metrics[HUD_M_GPUMS].graphed, MC_GPUMS, frameOk,
             i18n_bi::tr("metric.gpu_ms.desc", L"Estimated GPU time per frame (GPU: ms)"),
             HUD_M_GPUMS};
        out.push_back(r);
        r = {i18n_bi::tr("metric.bottleneck", L"CPU or GPU bound"),
             &ov->hud.showBottleneck, nullptr, MC_NONE, frameOk,
             i18n_bi::tr("metric.bottleneck.desc",
                 L"Which one is capping the frame rate (BND:)")};
        out.push_back(r);
        break;

    case GROUP_GPU:
        r = {i18n_bi::tr("metric.gpu_load", L"Load"),
             &ru->gpuInfo.show_gpuLoad, &ov->hud.metrics[HUD_M_GPU].graphed, MC_GPU, true,
             i18n_bi::tr("metric.gpu_load.desc", L"GPU busy percentage (GPU: %)"), HUD_M_GPU};
        out.push_back(r);
        r = {i18n_bi::tr("metric.vram", L"Video memory"), &ru->gpuInfo.show_vram, nullptr, MC_GPU,
             ru->gpuInfo.vramTotalMB > 0.0,
             i18n_bi::tr("metric.vram.desc", L"VRAM used and total (VRM:)")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.gpu_temp", L"Temperature"), &ru->gpuInfo.show_gpuTemp,
             &ov->hud.metrics[HUD_M_GPUTEMP].graphed, MC_GPUMS,
             ru->gpuInfo.gpuTempAvailable,
             i18n_bi::tr("metric.gpu_temp.desc",
                 L"GPU die temperature from the display driver (GPU: C)"), HUD_M_GPUTEMP};
        out.push_back(r);
        r = {i18n_bi::tr("metric.gpu_power", L"Power draw"), &ru->gpuInfo.show_gpuPower,
             &ov->hud.metrics[HUD_M_GPUW].graphed, MC_POWER, ru->gpuInfo.gpuPowerAvailable,
             i18n_bi::tr("metric.gpu_power.desc",
                 L"GPU watts from the Energy Meter (GPU: W)"), HUD_M_GPUW};
        out.push_back(r);
        r = {i18n_bi::tr("metric.gpu_fan", L"Fan speed"), &ru->gpuInfo.show_gpuFan,
             nullptr, MC_NONE, ru->gpuInfo.gpuFanAvailable,
             i18n_bi::tr("metric.gpu_fan.desc", L"Graphics card fan speed (GPU: RPM)"),
             HUD_M_GPUFAN};
        out.push_back(r);
        r = {i18n_bi::tr("metric.adapter_name", L"Adapter name"),
             &ru->gpuInfo.show_gpuName, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.adapter_name.desc", L"Graphics card model")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.per_adapter_vram", L"Per-adapter VRAM"),
             &ru->gpuInfo.show_adapters, nullptr, MC_NONE,
             ru->adapters.size() > 1,
             i18n_bi::tr("metric.per_adapter_vram.desc",
                 L"Show VRAM for each adapter separately")};
        out.push_back(r);
        break;

    case GROUP_CPU:
        r = {i18n_bi::tr("metric.cpu_load", L"Load"),
             &ru->cpuInfo.show_UsagePercent, &ov->hud.metrics[HUD_M_CPU].graphed,
             MC_CPU, true, i18n_bi::tr("metric.cpu_load.desc",
                 L"Total CPU utilisation (CPU: %)"), HUD_M_CPU};
        out.push_back(r);
        r = {i18n_bi::tr("metric.cpu_temp", L"Temperature"), &ru->cpuInfo.show_cpuTemp,
             &ov->hud.metrics[HUD_M_CPUTEMP].graphed, MC_POWER,
             ru->cpuInfo.cpuTempAvailable,
             ru->cpuInfo.cpuTempApproximate
                 ? i18n_bi::tr("metric.cpu_temp.approx.desc",
                     L"ACPI zone (CPU: C) - approximate, run Afterburner for the die")
                 : i18n_bi::tr("metric.cpu_temp.desc",
                     L"CPU die temperature via MSI Afterburner (CPU: C)"),
             HUD_M_CPUTEMP};
        out.push_back(r);
        r = {i18n_bi::tr("metric.package_power", L"Package power"),
             &ru->cpuInfo.show_packagePower,
             &ov->hud.metrics[HUD_M_CPUW].graphed, MC_POWER, powerOk,
             i18n_bi::tr("metric.package_power.desc", L"CPU package watts (CPU: W)"),
             HUD_M_CPUW};
        out.push_back(r);
        r = {i18n_bi::tr("metric.frames_per_watt", L"Frames per watt"),
             &ov->hud.showEfficiency, nullptr, MC_POWER,
             frameOk && powerOk,
             i18n_bi::tr("metric.frames_per_watt.desc", L"FPS delivered per CPU watt (EFF:)")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.per_core", L"Per-core load"),
             &ru->cpuInfo.show_CoreUsagePercents, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.per_core.desc", L"Utilisation of each logical core")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.processor_name", L"Processor name"),
             &ru->cpuInfo.show_cpuName, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.processor_name.desc", L"CPU model, shown above the adapter")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.architecture", L"Architecture"),
             &ru->cpuInfo.show_architecture, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.architecture.desc", L"Instruction set, e.g. x64 (ARCH:)")};
        out.push_back(r);
        break;

    case GROUP_BATTERY:
        r = {i18n_bi::tr("metric.batt_voltage", L"Voltage"),
             &bi->info_1s.Voltage_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_voltage.desc", L"Battery terminal voltage")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_power", L"Power draw"),
             &bi->info_1s.Rate_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_power.desc", L"Charge or discharge watts")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_state", L"Power state"),
             &bi->info_1s.PowerState_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_state.desc", L"Charging, discharging or idle")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_remaining", L"Remaining capacity"),
             &bi->info_1s.RemainingCapacity_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_remaining.desc", L"Energy left in watt-hours")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_charge", L"Charge level"),
             &bi->info_1s.ChargeLevel_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_charge.desc", L"Battery percentage")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_time", L"Time remaining"),
             &bi->info_10s.TimeRemaining_, nullptr, MC_NONE, bi->present,
             i18n_bi::tr("metric.batt_time.desc", L"Estimated time to empty or full")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.charger_deficit", L"Charger deficit warning"),
             &ov->hud.showChargerDeficit, nullptr, MC_NONE,
             bi->present, i18n_bi::tr("metric.charger_deficit.desc",
                 L"Warns when the charger cannot keep up (CHG:)")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_flow", L"Power flow graph"),
             &ov->hud.metrics[HUD_M_BATTERYD].show,
             &ov->hud.metrics[HUD_M_BATTERYD].graphed, MC_POWER, bi->present,
             i18n_bi::tr("metric.batt_flow.desc", L"Battery charge/discharge watts (BAT:)"),
             HUD_M_BATTERYD};
        out.push_back(r);
        r = {i18n_bi::tr("metric.batt_temp", L"Temperature"),
             &ov->hud.metrics[HUD_M_BATTEMP].show,
             &ov->hud.metrics[HUD_M_BATTEMP].graphed, MC_POWER,
             bi->present && bi->info_1s.tempValid,
             i18n_bi::tr("metric.batt_temp.desc", L"Battery pack temperature (BAT: C)"),
             HUD_M_BATTEMP};
        out.push_back(r);
        break;

    case GROUP_MEMORY:
        r = {i18n_bi::tr("metric.mem_load", L"Load"),
             &ru->ramInfo.show_dwMemoryLoad, &ov->hud.metrics[HUD_M_RAM].graphed,
             MC_RAM, true, i18n_bi::tr("metric.mem_load.desc",
                 L"Physical RAM in use (RAM: %)"), HUD_M_RAM};
        out.push_back(r);
        r = {i18n_bi::tr("metric.commit", L"Commit charge"),
             &ru->ramInfo.show_ullTotalPageFile,
             &ov->hud.metrics[HUD_M_COMMIT].graphed, MC_COMMIT, true,
             i18n_bi::tr("metric.commit.desc",
                 L"Committed memory against the limit (CMT:)"), HUD_M_COMMIT};
        out.push_back(r);
        r = {i18n_bi::tr("metric.mem_total", L"Total physical"),
             &ru->ramInfo.show_ullTotalPhys, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.mem_total.desc", L"Installed RAM")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.mem_avail", L"Available physical"),
             &ru->ramInfo.show_ullAvailPhys, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.mem_avail.desc", L"Free RAM")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.mem_page", L"Available page file"),
             &ru->ramInfo.show_ullAvailPageFile, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.mem_page.desc", L"Free page-file space")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.virtual_total", L"Total virtual"),
             &ru->ramInfo.show_ullTotalVirtual, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.virtual_total.desc", L"Size of the address space")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.virtual_avail", L"Available virtual"),
             &ru->ramInfo.show_ullAvailVirtual, nullptr, MC_NONE, true,
             i18n_bi::tr("metric.virtual_avail.desc", L"Free address space")};
        out.push_back(r);
        r = {i18n_bi::tr("metric.virtual_ext", L"Extended virtual"),
             &ru->ramInfo.show_ullAvailExtendedVirtual, nullptr,
             MC_NONE, true,
             i18n_bi::tr("metric.virtual_ext.desc", L"Free extended address space")};
        out.push_back(r);
        break;

    case GROUP_BEHAVIOR:
        r = {i18n_bi::tr("behavior.start", L"Start with Windows"),
             &ru->start_With_Windows, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.start.desc",
                 L"Launch at sign-in, into the tray if 'Minimize to tray' is on")};
        out.push_back(r);
        r = {i18n_bi::tr("behavior.admin", L"Run as administrator"),
             &ru->start_As_Admin, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.admin.desc", L"Needed for frame timing (ETW)")};
        out.push_back(r);
        r = {i18n_bi::tr("behavior.tray", L"Minimize to tray"),
             &ru->minimize_To_Tray, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.tray.desc", L"Hide to the tray instead of the taskbar")};
        out.push_back(r);
        r = {i18n_bi::tr("behavior.esc", L"Exit on ESC"),
             &ru->exit_on_key_esc, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.esc.desc", L"Close the window when you press Escape")};
        out.push_back(r);
        r = {i18n_bi::tr("behavior.autohide", L"Auto-hide overlay"),
             &ov->autoHideOverlay, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.autohide.desc",
                 L"Only show the overlay while a game or fullscreen app is running")};
        out.push_back(r);
        r = {i18n_bi::tr("behavior.clickthrough", L"Click-through overlay"),
             &ov->clickable, nullptr, MC_NONE, true,
             i18n_bi::tr("behavior.clickthrough.desc",
                 L"Let mouse clicks pass through the overlay (toggle off to interact)")};
        out.push_back(r);
        break;
    }

    return (int)out.size();
}

void draw_batteryinfo_bi::applyPreset(int preset, overlay_bi *ov, resource_usage_bi *ru,
                                      batteryinfo_bi *bi)
{
    if (!ov || !ru || !bi)
        return;

    for (int g = GROUP_OVERLAY; g < GROUP_BEHAVIOR; ++g)
    {
        std::vector<row_bi> rows;
        buildGroupRows(g, ov, ru, bi, rows);

        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (rows[i].show)
                *rows[i].show = false;
            if (rows[i].graph)
                *rows[i].graph = false;
        }
    }

    ov->hud.showDisplay = true;
    ov->hud.showChargerDeficit = true;

    for (auto &metric : ov->hud.metrics)
        metric.showLabel = metric.showRange = true;

    if (preset == 3)
    {
        ov->hud.showDisplay = false;
        ov->hud.showChargerDeficit = false;
        auto &fps = ov->hud.metrics[HUD_M_FPS];
        fps.show = true;
        fps.showLabel = fps.showRange = false;
    }
    else if (preset == 0)
    {
        ov->hud.metrics[HUD_M_FPS].show = true;
        ru->cpuInfo.show_UsagePercent = true;
        ru->gpuInfo.show_gpuLoad = true;
    }
    else if (preset == 1)
    {
        ov->hud.showLows = true;
        ov->hud.showBottleneck = true;
        ov->hud.showEfficiency = true;
        ov->hud.metrics[HUD_M_FPS].show = true;
        ov->hud.metrics[HUD_M_FPS].graphed = true;
        ov->hud.metrics[HUD_M_PRE].show = true;
        ov->hud.metrics[HUD_M_PRE].graphed = true;
        ov->hud.metrics[HUD_M_GPUMS].show = true;
        ov->hud.metrics[HUD_M_GPUMS].graphed = true;
        ru->cpuInfo.show_UsagePercent = true;
        ov->hud.metrics[HUD_M_CPU].graphed = true;
        ru->cpuInfo.show_packagePower = true;
        ov->hud.metrics[HUD_M_CPUW].graphed = true;
        ru->gpuInfo.show_gpuLoad = true;
        ov->hud.metrics[HUD_M_GPU].graphed = true;
        ru->gpuInfo.show_gpuName = true;
        ru->ramInfo.show_dwMemoryLoad = true;
        ru->ramInfo.show_ullTotalPhys = true;
    }
    else
    {
        for (int g = GROUP_OVERLAY; g < GROUP_BEHAVIOR; ++g)
        {
            std::vector<row_bi> rows;
            buildGroupRows(g, ov, ru, bi, rows);

            for (size_t i = 0; i < rows.size(); ++i)
            {
                if (rows[i].show)
                    *rows[i].show = true;
                if (rows[i].graph)
                    *rows[i].graph = true;
            }
        }
    }
}

void draw_batteryinfo_bi::snapshotRows(overlay_bi *ov, resource_usage_bi *ru,
                                       batteryinfo_bi *bi, std::vector<bool> &out) const
{
    out.clear();

    for (int g = GROUP_OVERLAY; g < GROUP_BEHAVIOR; ++g)
    {
        std::vector<row_bi> rows;
        buildGroupRows(g, ov, ru, bi, rows);

        for (size_t i = 0; i < rows.size(); ++i)
        {
            out.push_back(rows[i].show ? *rows[i].show : false);
            if (rows[i].graph)
                out.push_back(*rows[i].graph);
        }
    }
    // Append flags to keep 1.6's saved row bitmaps readable.
    for (const auto &m : ov->hud.metrics)
    {
        out.push_back(m.showLabel);
        out.push_back(m.showRange);
    }
}

void draw_batteryinfo_bi::restoreRows(overlay_bi *ov, resource_usage_bi *ru,
                                      batteryinfo_bi *bi, const std::vector<bool> &in) const
{
    size_t index = 0;

    for (int g = GROUP_OVERLAY; g < GROUP_BEHAVIOR; ++g)
    {
        std::vector<row_bi> rows;
        buildGroupRows(g, ov, ru, bi, rows);

        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (index >= in.size())
                return;

            if (rows[i].show)
                *rows[i].show = in[index];
            ++index;

            if (rows[i].graph)
            {
                if (index >= in.size())
                    return;
                *rows[i].graph = in[index];
                ++index;
            }
        }
    }
    for (auto &m : ov->hud.metrics)
    {
        if (index + 1 >= in.size())
        {
            m.showLabel = m.showRange = true;
            continue;
        }
        m.showLabel = in[index++];
        m.showRange = in[index++];
    }
}

std::string draw_batteryinfo_bi::captureLayout(overlay_bi *ov, resource_usage_bi *ru,
                                               batteryinfo_bi *bi) const
{
    if (!ov || !ru || !bi)
        return std::string();

    std::vector<bool> bits;
    snapshotRows(ov, ru, bi, bits);

    std::string out = std::format("{}:", (int)bits.size());
    for (size_t i = 0; i < bits.size(); ++i)
        out += bits[i] ? '1' : '0';

    return out;
}

void draw_batteryinfo_bi::applyLayout(const std::string &s, overlay_bi *ov,
                                      resource_usage_bi *ru, batteryinfo_bi *bi)
{
    if (!ov || !ru || !bi)
        return;

    size_t colon = s.find(':');
    if (colon == std::string::npos)
        return;

    int count = atoi(s.substr(0, colon).c_str());
    std::string bits = s.substr(colon + 1);

    if (count <= 0 || (int)bits.size() < count)
        return;

    std::vector<bool> expected;
    snapshotRows(ov, ru, bi, expected);

    if ((int)expected.size() != count && (int)expected.size() - 2 * HUD_M_COUNT != count)
        return;

    std::vector<bool> in;
    in.reserve((size_t)count);
    for (int i = 0; i < count; ++i)
        in.push_back(bits[(size_t)i] == '1');

    restoreRows(ov, ru, bi, in);
}

int draw_batteryinfo_bi::detectPreset(overlay_bi *ov, resource_usage_bi *ru,
                                      batteryinfo_bi *bi)
{
    if (!ov || !ru || !bi)
        return -1;

    std::vector<bool> original;
    snapshotRows(ov, ru, bi, original);

    int found = -1;

    for (int p = 0; p < 4; ++p)
    {
        applyPreset(p, ov, ru, bi);

        std::vector<bool> candidate;
        snapshotRows(ov, ru, bi, candidate);

        restoreRows(ov, ru, bi, original);

        if (candidate == original)
        {
            found = p;
            break;
        }
    }

    return found;
}

void draw_batteryinfo_bi::drawPanelText(init_dwrite_bi *dw, const std::string &text,
                                        float startColumn, float x, float y,
                                        float clipRight, const D2D1_COLOR_F &color,
                                        const D2D1_COLOR_F &bracketColor, float advance)
{
    if (text.empty() || !dw->pTextFormatPanel)
        return;

    size_t i = 0;
    size_t cell = 0;
    while (i < text.size())
    {
        bool isBracket = (text[i] == '[' || text[i] == ']');

        size_t j = i;
        while (j < text.size() && ((text[j] == '[' || text[j] == ']') == isBracket))
            ++j;

        std::string chunk = text.substr(i, j - i);
        std::wstring run = widen(chunk);

        float runX = x + (startColumn + (float)cell) * advance;

        pBrush->SetColor(isBracket ? bracketColor : color);

        D2D1_RECT_F rect = D2D1::RectF(runX, y, clipRight, y + 40.0f);
        rt->DrawText(run.c_str(), (UINT32)run.size(), dw->pTextFormatPanel, rect, pBrush,
                     D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

        cell += hud_display_width(chunk);
        i = j;
    }
}

void draw_batteryinfo_bi::drawPanelSeries(const hud_series_bi &series, double scaleMax,
                                          float left, float right, float top, float axisY,
                                          const D2D1_COLOR_F &color)
{
    size_t n = series.size();
    if (n < 2 || scaleMax <= 0.0)
        return;

    float height = axisY - top;

    float prevX = 0.0f;
    float prevY = 0.0f;

    for (size_t i = 0; i < n; ++i)
    {
        double v = series.at(i);
        if (v < 0.0)
            v = 0.0;

        float px = left + series.position(i) * (right - left);
        float py = axisY - (float)(v / scaleMax) * height;

        if (px < left)
        {
            prevX = px;
            prevY = py;
            continue;
        }

        if (series.connected(i) && prevX >= left)
            line(prevX, prevY, px, py, color, 1.0f);

        prevX = px;
        prevY = py;
    }
}

D2D1_SIZE_F draw_batteryinfo_bi::measureOverlayPanel(overlay_bi *ov) const
{
    const hud_layout_bi &lay = ov->layout;

    std::vector<hud_element_bi> &elements = panelScratch;
    ov->hud.buildLayoutInto(elements);

    if (elements.empty())
        return D2D1::SizeF(200.0f, 40.0f);

    float height = ov->measureLayout(elements) + lay.padBottom;

    return D2D1::SizeF(lay.panelWidthFor(ov->hud.columnsFor(elements)), height);
}

void draw_batteryinfo_bi::drawOverlayPreview(init_dwrite_bi *dw, overlay_bi *ov,
                                             resource_usage_bi *ru,
                                             float l, float t, float r, float b)
{
    (void)ru;

    const hud_layout_bi &lay = ov->layout;
    const hud_theme_bi &th = ov->theme;

    if (!dw->ensurePanelFormat(lay.charAdvance, lay.lineHeight))
        return;

    const auto &elements = panelScratch;

    if (elements.empty())
    {
        fillRR(l, t, l + 200.0f, t + 40.0f, lay.cornerRadius, th.panel);
        txt(dw->pTextFormatLabel, l + 12.0f, t, l + 200.0f, t + 40.0f,
            D2D1::ColorF(0x8C8C8C), i18n_bi::tr("preview.nothing", L"Nothing enabled"));
        return;
    }

    int columns = ov->hud.columnsFor(elements);

    D2D1_SIZE_F panel = D2D1::SizeF(lay.panelWidthFor(columns), ov->measureLayout(elements) + lay.padBottom);
    float panelW = panel.width;
    float panelH = panel.height;

    float scale = 1.0f;
    if (panelW > (r - l) && panelW > 1.0f)
        scale = (r - l) / panelW;
    if (panelH > (b - t) && panelH > 1.0f)
    {
        float vertical = (b - t) / panelH;
        if (vertical < scale)
            scale = vertical;
    }
    if (scale < 0.25f)
        scale = 0.25f;

    rt->PushAxisAlignedClip(D2D1::RectF(l, t, r, b), D2D1_ANTIALIAS_MODE_ALIASED);

    if (scale < 0.999f)
    {
        rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(l, t)));
        previewScale = scale;
    }
    else
    {
        previewScale = 1.0f;
    }

    fillRR(l, t, l + panelW, t + panelH, lay.cornerRadius, th.panel);

    float y = t + lay.padTop;
    float left = l + lay.padLeft;
    float right = l + panelW - lay.padRight;

    for (size_t i = 0; i < elements.size(); ++i)
    {
        const hud_element_bi &el = elements[i];

        if (el.kind == HUD_EL_ROW)
        {
            const D2D1_COLOR_F &rowColor = ov->resolveColor(el.row.color);
            float textY = y - dw->panelGlyphTopOffset;

            drawPanelText(dw, el.row.left, 0.0f, left, textY, l + panelW,
                          rowColor, th.bracket, lay.charAdvance);

            if (!el.row.right.empty())
            {
                float column = (float)columns - (float)hud_display_width(el.row.right);
                if (column < 0.0f)
                    column = 0.0f;

                drawPanelText(dw, el.row.right, column, left, textY, l + panelW,
                              rowColor, th.bracket, lay.charAdvance);
            }

            y += lay.lineHeight;
        }
        else
        {
            float top = y + lay.graphTopNudge;
            float axisY = top + lay.graphHeight * ov->graphHeightMultiplier;

            int divisions = lay.gridDivisions > 0 ? lay.gridDivisions : 1;
            float span = (right - left) - 1.0f;
            float stepX = span / (float)divisions;

            for (int d = 0; d <= divisions; ++d)
            {
                bool isEdge = (d == 0 || d == divisions);
                float gx = left + 0.5f + (float)d * stepX;
                line(gx, top, gx, axisY, isEdge ? th.axis : th.grid, lay.gridStroke);
            }

            line(left, axisY, right, axisY, th.axis, lay.axisStroke);

            double scaleMax = ov->hud.graphScale(el.graph);
            for (int m = HUD_M_COUNT - 1; m >= 0; --m)
            {
                const hud_metric_bi &metric = ov->hud.metrics[m];
                if (metric.graph != el.graph || !metric.show || !metric.graphed ||
                    !metric.available)
                    continue;

                drawPanelSeries(metric.series, scaleMax, left, right, top, axisY,
                                ov->resolveColor(metric.color));

            }

            y = axisY + lay.graphGap;
        }
    }

    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->PopAxisAlignedClip();
}

void draw_batteryinfo_bi::drawSettingsTab(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw,
                                          overlay_bi *ov, resource_usage_bi *ru,
                                          batteryinfo_bi *bi)
{
    beginFrame(pRT);

    const wchar_t *GROUP_NAMES[] = {
        i18n_bi::tr("group.overlay", L"Overlay"),
        i18n_bi::tr("group.frame", L"Frame timing"),
        i18n_bi::tr("group.gpu", L"GPU"),
        i18n_bi::tr("group.cpu", L"CPU"),
        i18n_bi::tr("group.battery", L"Battery"),
        i18n_bi::tr("group.memory", L"Memory"),
        i18n_bi::tr("group.behavior", L"Behavior")};

    const wchar_t *GROUP_DESC[] = {
        i18n_bi::tr("group.overlay.desc", L"What the panel shows besides metrics."),
        i18n_bi::tr("group.frame.desc", L"Frame rate and estimated GPU time."),
        i18n_bi::tr("group.gpu.desc", L"Adapter load and identity."),
        i18n_bi::tr("group.cpu.desc", L"Processor load, package power and identity."),
        i18n_bi::tr("group.battery.desc", L"Battery readings mirrored into the overlay."),
        i18n_bi::tr("group.memory.desc", L"Physical, commit and virtual memory."),
        i18n_bi::tr("group.behavior.desc", L"How Kestrel itself behaves.")};

    const wchar_t *PRESET_NAMES[] = {
        i18n_bi::tr("preset.minimal", L"Minimal"),
        i18n_bi::tr("preset.gaming", L"Gaming"),
        i18n_bi::tr("preset.everything", L"Everything"),
        i18n_bi::tr("preset.fps", L"FPS only")};
    static const float PRESET_WIDTHS[] = {74.0f, 68.0f, 82.0f, 92.0f};

    float L = contentLeft();
    float R = contentRight();
    float shift = -scrollOffsetY;

    bool overlayOn = ov->show_on_screen_display;
    bool frameOk = ov->hud.metrics[HUD_M_FPS].available;

    float y = TABBAR_H + 17.0f + shift;

    card(L, y, R, y + 62.0f);

    if (isHovered(HIT_TOGGLE, MASTER_TOGGLE_INDEX))
        hoverFill(L + 1.0f, y + 1.0f, R - 1.0f, y + 61.0f, CARD_R);

    txt(dw->pTextFormatStrong, L + CARD_PAD, y + 11.0f, L + 320.0f, y + 31.0f, pal.text,
        i18n_bi::tr("settings.show_overlay", L"Show overlay"));
    txt(dw->pTextFormatLabel, L + CARD_PAD, y + 33.0f, L + 360.0f, y + 49.0f, pal.faint,
        i18n_bi::tr("settings.show_overlay.desc", L"The panel drawn on top of games"));

    float toggleX = R - CARD_PAD - TOGGLE_W;
    toggle(toggleX, y + 19.0f, overlayOn, false);
    pushHit(D2D1::RectF(L, y, R, y + 62.0f), HIT_TOGGLE, MASTER_TOGGLE_INDEX,
            &ov->show_on_screen_display);

    y += 62.0f + CARD_GAP;

    std::wstring scope = editingProfile.empty() ? i18n_bi::tr("profile.global", L"Global settings") : widen(editingProfile);
    std::wstring editing = std::wstring(i18n_bi::tr("profile.current", L"Editing")) + L"    " + scope;
    if (!targetExe.empty() && targetExe != editingProfile)
        editing += L"    ·    " + std::wstring(i18n_bi::tr("profile.game", L"Game")) + L"    " + widen(targetExe);
    txt(dw->pTextFormatSmall, L, y, R - 128, y + BTN_H, pal.text, editing, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    button(dw, R - 118, y, 118, std::wstring(i18n_bi::tr("profile.choose", L"Profiles")) + L"   ▾",
           false, isHovered(HIT_ACTION, ACT_PROFILES));
    pushHit(D2D1::RectF(R - 118, y, R, y + BTN_H), HIT_ACTION, ACT_PROFILES, nullptr);
    y += BTN_H + CARD_GAP;

    txt(dw->pTextFormatLabel, L, y, L + 50.0f, y + 28.0f, pal.faint,
        i18n_bi::tr("settings.preset", L"Preset"));

    if (settingsDirty)
    {
        cachedPreset = detectPreset(ov, ru, bi);
        settingsDirty = false;
    }

    int currentPreset = cachedPreset;

    float px = L + 54.0f;
    for (int i = 0; i < 4; ++i)
    {
        float w = PRESET_WIDTHS[i];
        bool on = (currentPreset == i);
        bool hot = isHovered(HIT_PRESET, i);

        if (on)
        {
            fillRR(px, y, px + w, y + 28.0f, BTN_R, accentColor);
            txt(dw->pTextFormatLabel, px, y, px + w, y + 28.0f, D2D1::ColorF(0xFFFFFF),
                PRESET_NAMES[i], DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        else
        {
            if (hot)
                hoverFill(px, y, px + w, y + 28.0f, BTN_R);

            strokeRR(px, y, px + w, y + 28.0f, BTN_R, hot ? pal.faint : pal.border, 1.0f);
            txt(dw->pTextFormatLabel, px, y, px + w, y + 28.0f, pal.text, PRESET_NAMES[i],
                DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        if (on && hot)
            hoverRing(px, y, px + w, y + 28.0f, BTN_R);

        pushHit(D2D1::RectF(px, y, px + w, y + 28.0f), HIT_PRESET, i, nullptr);
        px += w + 6.0f;
    }

    int groupTotal[GROUP_COUNT];
    int groupOn[GROUP_COUNT];
    int totalOn = 0;
    int totalRows = 0;

    for (int g = 0; g < GROUP_COUNT; ++g)
    {
        groupTotal[g] = buildGroupRows(g, ov, ru, bi, rowScratch);

        groupOn[g] = 0;
        for (size_t i = 0; i < rowScratch.size(); ++i)
        {
            if (rowScratch[i].show && *rowScratch[i].show)
                ++groupOn[g];
        }

        totalRows += groupTotal[g];
        totalOn += groupOn[g];
    }

    if (R - px >= 95)
        txt(dw->pTextFormatMicro, px, y, R, y + 28.0f, pal.faint,
            wfmt(i18n_bi::trf("settings.shown", L"%d of %d shown"), totalOn, totalRows),
            DWRITE_TEXT_ALIGNMENT_TRAILING);

    y += 28.0f + CARD_GAP;

    txt(dw->pTextFormatLabel, L, y, L + 82.0f, y + 28.0f, pal.faint,
        i18n_bi::tr("settings.my_presets", L"My presets"));

    std::string curLayout = captureLayout(ov, ru, bi);

    float upx = L + 88.0f;
    for (int i = 0; i < 3; ++i)
    {
        bool filled = !userPreset[i].empty();
        bool activeSlot = filled && curLayout == userPreset[i];

        float aw = 44.0f;
        float sw = 24.0f;

        if (activeSlot)
        {
            fillRR(upx, y, upx + aw, y + 28.0f, BTN_R, accentColor);
            txt(dw->pTextFormatLabel, upx, y, upx + aw, y + 28.0f, D2D1::ColorF(0xFFFFFF),
                wfmt(L"%d", i + 1), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        else
        {
            bool hot = filled && isHovered(HIT_USERPRESET_APPLY, i);
            if (hot)
                hoverFill(upx, y, upx + aw, y + 28.0f, BTN_R);
            strokeRR(upx, y, upx + aw, y + 28.0f, BTN_R, hot ? pal.faint : pal.border, 1.0f);
            txt(dw->pTextFormatLabel, upx, y, upx + aw, y + 28.0f,
                filled ? pal.text : pal.disabled, wfmt(L"%d", i + 1),
                DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        if (filled)
            pushHit(D2D1::RectF(upx, y, upx + aw, y + 28.0f), HIT_USERPRESET_APPLY, i, nullptr);

        float sx = upx + aw + 3.0f;
        bool shot = isHovered(HIT_USERPRESET_SAVE, i);
        if (shot)
            hoverFill(sx, y, sx + sw, y + 28.0f, BTN_R);
        strokeRR(sx, y, sx + sw, y + 28.0f, BTN_R, shot ? pal.faint : pal.border, 1.0f);

        float cxs = sx + sw * 0.5f;
        float cys = y + 14.0f;
        line(cxs, cys - 5.0f, cxs, cys + 4.0f, pal.text, 1.6f);
        line(cxs - 4.0f, cys, cxs, cys + 4.0f, pal.text, 1.6f);
        line(cxs + 4.0f, cys, cxs, cys + 4.0f, pal.text, 1.6f);

        pushHit(D2D1::RectF(sx, y, sx + sw, y + 28.0f), HIT_USERPRESET_SAVE, i, nullptr);

        upx = sx + sw + 12.0f;
    }

    if (R - upx > 210.0f)
        txt(dw->pTextFormatMicro, upx + 6.0f, y, R, y + 28.0f, pal.faint,
            i18n_bi::tr("settings.preset_hint",
                L"number applies \u00B7 arrow saves current setup"));

    y += 28.0f + CARD_GAP;

    float railTop = y;
    D2D1_COLOR_F active = accentText();

    for (int g = 0; g < GROUP_COUNT; ++g)
    {
        float ry = railTop + g * (RAIL_ITEM_H + RAIL_GAP);
        bool on = (settingsGroup == g);

        if (on)
        {
            fillRR(L, ry, L + RAIL_W, ry + RAIL_ITEM_H, BTN_R, tint(active, 0.12f));
            fillRR(L, ry + 9.0f, L + 3.0f, ry + 27.0f, 1.5f, active);
        }
        else if (isHovered(HIT_RAIL, g))
        {
            hoverFill(L, ry, L + RAIL_W, ry + RAIL_ITEM_H, BTN_R);
        }

        txt(dw->pTextFormatSmall, L + 14.0f, ry, L + 110.0f, ry + RAIL_ITEM_H,
            on ? active : pal.muted, GROUP_NAMES[g]);

        if (g == GROUP_FRAME && !frameOk && !processElevated)
        {
            txt(dw->pTextFormatMicro, L + 14.0f, ry, L + RAIL_W - 12.0f, ry + RAIL_ITEM_H,
                pal.warn, i18n_bi::tr("settings.admin", L"admin"), DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        else
        {
            txt(dw->pTextFormatMicro, L + 14.0f, ry, L + RAIL_W - 12.0f, ry + RAIL_ITEM_H,
                pal.faint, wfmt(L"%d/%d", groupOn[g], groupTotal[g]),
                DWRITE_TEXT_ALIGNMENT_TRAILING);
        }

        pushHit(D2D1::RectF(L, ry, L + RAIL_W, ry + RAIL_ITEM_H), HIT_RAIL, g, nullptr);
    }

    float railBottom = railTop + (float)GROUP_COUNT * (RAIL_ITEM_H + RAIL_GAP);

    D2D1_SIZE_F panel = measureOverlayPanel(ov);

    float sideColumn = panel.width + CARD_PAD * 2.0f;
    if (sideColumn < 260.0f)
        sideColumn = 260.0f;

    bool sidePreview = (R - L) >= (RAIL_W + 16.0f + 320.0f + 16.0f + sideColumn);

    float paneRight = sidePreview ? (R - sideColumn - 16.0f) : R;
    float PX = L + RAIL_W + 16.0f;

    txt(dw->pTextFormatStrong, PX, y, PX + 240.0f, y + 20.0f, pal.text,
        GROUP_NAMES[settingsGroup]);
    txt(dw->pTextFormatLabel, PX, y + 23.0f, paneRight, y + 38.0f, pal.muted,
        GROUP_DESC[settingsGroup]);

    float paneY = y + 49.0f;

    bool groupDimmed = (settingsGroup != GROUP_BEHAVIOR) && !overlayOn;

    if (settingsGroup == GROUP_FRAME && !frameOk && !processElevated)
    {
        float bannerH = 88.0f;
        fillRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, tint(pal.warn, 0.12f));
        strokeRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, pal.warn, 1.0f);

        txt(dw->pTextFormatSmall, PX + 14.0f, paneY + 10.0f, paneRight - 14.0f, paneY + 28.0f,
            pal.warn, i18n_bi::tr("settings.frame_admin", L"Frame timing needs administrator rights"));
        txt(dw->pTextFormatLabel, PX + 14.0f, paneY + 30.0f, paneRight - 14.0f, paneY + 46.0f,
            pal.muted, i18n_bi::tr("settings.frame_admin.desc",
                L"ETW session creation is refused for standard users."));

        fillRR(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 66.0f + 14.0f, BTN_R, pal.warn);
        txt(dw->pTextFormatLabel, PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f,
            D2D1::ColorF(0x1A1A1A), i18n_bi::tr("settings.restart_admin", L"Restart as admin"),
            DWRITE_TEXT_ALIGNMENT_CENTER);

        if (isHovered(HIT_ACTION, ACT_RESTART_ADMIN))
            hoverRing(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f, BTN_R);

        pushHit(D2D1::RectF(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f),
                HIT_ACTION, ACT_RESTART_ADMIN, nullptr);

        paneY += bannerH + CARD_GAP;
    }
    else if (settingsGroup == GROUP_FRAME && !frameOk)
    {
        float bannerH = 52.0f;
        fillRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, pal.inset);

        txt(dw->pTextFormatSmall, PX + 14.0f, paneY + 9.0f, paneRight - 14.0f, paneY + 27.0f,
            pal.text, i18n_bi::tr("settings.frame_wait",
                L"Frame timing is on \u2014 waiting for a full-screen app"));
        txt(dw->pTextFormatLabel, PX + 14.0f, paneY + 28.0f, paneRight - 14.0f, paneY + 44.0f,
            pal.muted, i18n_bi::tr("settings.frame_wait.desc",
                L"Open a game or 3D app and its frame data appears here."));

        paneY += bannerH + CARD_GAP;
    }
    else if (groupDimmed)
    {
        fillRR(PX, paneY, paneRight, paneY + 40.0f, 8.0f, pal.inset);
        txt(dw->pTextFormatLabel, PX + 14.0f, paneY, paneRight - 14.0f, paneY + 40.0f, pal.muted,
            i18n_bi::tr("settings.overlay_off",
                L"The overlay is off. These rows still save \u2014 nothing is drawn."));
        paneY += 40.0f + CARD_GAP;
    }

    if (settingsGroup == GROUP_MEMORY && ru)
    {
        float uH = 46.0f;
        card(PX, paneY, paneRight, paneY + uH);
        txt(dw->pTextFormatValue, PX + 14.0f, paneY, PX + 220.0f, paneY + uH, pal.text,
            i18n_bi::tr("settings.mem_units", L"Memory units"));

        const wchar_t *unitLabels[3] = {i18n_bi::tr("units.auto", L"Auto"), L"MB", L"GB"};
        float segW = 56.0f;
        float segH = 26.0f;
        float segY = paneY + (uH - segH) * 0.5f;
        float segX0 = paneRight - 14.0f - 3.0f * segW - 2.0f * 6.0f;

        for (int u = 0; u < 3; ++u)
        {
            float bx = segX0 + u * (segW + 6.0f);
            bool on = (ru->memUnit == u);
            bool hot = isHovered(HIT_MEMUNIT, u);

            if (on)
            {
                fillRR(bx, segY, bx + segW, segY + segH, BTN_R, accentColor);
                txt(dw->pTextFormatMicro, bx, segY, bx + segW, segY + segH,
                    D2D1::ColorF(0xFFFFFF), unitLabels[u], DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            else
            {
                if (hot)
                    hoverFill(bx, segY, bx + segW, segY + segH, BTN_R);
                strokeRR(bx, segY, bx + segW, segY + segH, BTN_R, hot ? pal.faint : pal.border, 1.0f);
                txt(dw->pTextFormatMicro, bx, segY, bx + segW, segY + segH, pal.text,
                    unitLabels[u], DWRITE_TEXT_ALIGNMENT_CENTER);
            }

            pushHit(D2D1::RectF(bx, segY, bx + segW, segY + segH), HIT_MEMUNIT, u, nullptr);
        }

        paneY += uH + CARD_GAP;
    }

    std::vector<row_bi> &rows = rowScratch;
    int rowCount = buildGroupRows(settingsGroup, ov, ru, bi, rows);

    bool useToggles = (settingsGroup == GROUP_BEHAVIOR);
    float rowHeight = useToggles ? ROW_H : METRIC_ROW_H;
    float cardH = rowCount * rowHeight + 16.0f;
    for (const auto &row : rows)
        if (row.metricId >= 0 && row.metricId == expandedMetric)
            cardH += row.metricId == HUD_M_NETDOWN ? 76.0f : 38.0f;
    float offset = 0;

    card(PX, paneY, paneRight, paneY + cardH);

    for (int i = 0; i < rowCount; ++i)
    {
        const row_bi &row = rows[i];
        float ry = paneY + 8.0f + i * rowHeight + offset;
        bool dimmed = !row.available;
        bool reorder = false;
        if (row.metricId >= 0 && row.graph && *row.show)
        {
            const auto &current = ov->hud.metrics[row.metricId];
            for (const auto &other : ov->hud.metrics)
                if (&other != &current && other.show && other.graph == current.graph)
                    reorder = true;
        }
        if (row.metricId >= 0)
        {
            bool open = expandedMetric == row.metricId;
            float x = PX + 10;
            std::wstring sign = open ? L"▾" : L"▸";
            txt(dw->pTextFormatValue, x, ry, x + 18, ry + rowHeight, active, sign);
            float reserve = reorder ? 192 : row.graph ? 144 : 78;
            pushHit(D2D1::RectF(PX, ry, paneRight - reserve, ry + rowHeight), HIT_FORMAT, row.metricId, nullptr);
            if (open)
            {
                int count = row.metricId == HUD_M_NETDOWN ? 2 : 1;
                for (int j = 0; j < count; ++j)
                {
                    int id = row.metricId + j;
                    auto &m = ov->hud.metrics[id];
                    float band = ry + rowHeight + j * 38;
                    auto label = count == 2 ? widen(m.label) : std::wstring(i18n_bi::tr("settings.format", L"Format"));
                    txt(dw->pTextFormatMicro, PX + 28, band, paneRight - 190, band + CHIP_H, pal.muted, label);
                    float base = paneRight - 184;
                    chip(dw, base, band, 78, i18n_bi::tr("settings.label", L"Label"), m.showLabel, false);
                    pushHit(D2D1::RectF(base, band, base + 78, band + CHIP_H), HIT_LABEL, id, &m.showLabel);
                    if (id != HUD_M_DISK)
                    {
                        chip(dw, base + 84, band, 86, i18n_bi::tr("settings.range", L"Min / max"), m.showRange, false);
                        pushHit(D2D1::RectF(base + 84, band, base + 170, band + CHIP_H), HIT_RANGE, id, &m.showRange);
                    }
                    offset += 38;
                }
            }
        }

        bool rowHot = row.available && (isHovered(HIT_TOGGLE, i) || isHovered(HIT_ROW_CHIP, i) ||
                                        isHovered(HIT_GRAPH_CHIP, i));

        if (rowHot)
            hoverFill(PX + 1.0f, ry + 1.0f, paneRight - 1.0f, ry + rowHeight - 1.0f, 4.0f);

        if (i > 0)
            line(PX + 14.0f, ry, paneRight - 14.0f, ry, pal.border, 1.0f);

        float labelX = PX + (row.metricId >= 0 ? 28.0f : 14.0f);

        if (row.color != MC_NONE)
        {
            float dotY = row.desc ? (ry + 19.0f) : (ry + rowHeight * 0.5f);
            fillEl(PX + (row.metricId >= 0 ? 31 : 18), dotY, 4.0f,
                   dimmed ? pal.disabled : metricColor(row.color));
            labelX = PX + (row.metricId >= 0 ? 40 : 28);
        }

        // Compute control geometry first, then clamp the description to its left
        // edge \u2014 otherwise long descriptions run under the arrows/chips.
        float chipY = ry + 5.0f;
        float rowChipX = paneRight - 14.0f - CHIP_ROW_W;
        float graphChipX = rowChipX - 6.0f - CHIP_GRAPH_W;
        float arrowSize = 22.0f;
        float arrowGap = 2.0f;
        float arrowY = chipY + (CHIP_H - arrowSize) * 0.5f;
        float dnX = graphChipX - arrowGap - arrowSize;
        float upX = dnX - arrowGap - arrowSize;

        float controlLeft;
        if (useToggles)
            controlLeft = paneRight - 14.0f - TOGGLE_W;
        else if (reorder)
            controlLeft = upX;
        else if (row.graph)
            controlLeft = graphChipX;
        else
            controlLeft = rowChipX;

        float descRight = controlLeft - 12.0f;

        if (row.desc)
        {
            txt(dw->pTextFormatValue, labelX, ry + 8.0f, descRight, ry + 30.0f,
                dimmed ? pal.disabled : pal.text, row.label, DWRITE_TEXT_ALIGNMENT_LEADING, true);
            float descY = useToggles ? ry + 30 : ry + 36;
            txt(dw->pTextFormatMicro, labelX, descY, useToggles ? descRight : paneRight - 12, descY + 18,
                dimmed ? pal.disabled : pal.faint, row.desc, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        }
        else
        {
            txt(dw->pTextFormatValue, labelX, ry, descRight, ry + rowHeight,
                dimmed ? pal.disabled : pal.text, row.label);
        }

        if (useToggles)
        {
            float tx = paneRight - 14.0f - TOGGLE_W;
            bool enabled = row.show == &ov->clickable ? !*row.show : *row.show;
            toggle(tx, ry + (rowHeight - TOGGLE_H) * 0.5f, enabled, dimmed);
            if (row.available)
                pushHit(D2D1::RectF(PX, ry, paneRight, ry + rowHeight), HIT_TOGGLE, i, row.show);
        }
        else
        {
            if (reorder)
            {
                txt(dw->pTextFormatMicro, upX, arrowY, upX + arrowSize, arrowY + arrowSize,
                    isHovered(HIT_MOVEUP, i) ? active : pal.faint, L"\u25B2",
                    DWRITE_TEXT_ALIGNMENT_CENTER);
                pushHit(D2D1::RectF(upX, arrowY, upX + arrowSize, arrowY + arrowSize),
                        HIT_MOVEUP, i, nullptr);

                txt(dw->pTextFormatMicro, dnX, arrowY, dnX + arrowSize, arrowY + arrowSize,
                    isHovered(HIT_MOVEDOWN, i) ? active : pal.faint, L"\u25BC",
                    DWRITE_TEXT_ALIGNMENT_CENTER);
                pushHit(D2D1::RectF(dnX, arrowY, dnX + arrowSize, arrowY + arrowSize),
                        HIT_MOVEDOWN, i, nullptr);
            }

            chip(dw, rowChipX, chipY, CHIP_ROW_W, i18n_bi::tr("settings.row", L"Row"),
                 *row.show, dimmed && row.metricId < 0);
            if (row.available || row.metricId >= 0)
            {
                if (isHovered(HIT_ROW_CHIP, i))
                    hoverRing(rowChipX, chipY, rowChipX + CHIP_ROW_W, chipY + CHIP_H, CHIP_R);
                pushHit(D2D1::RectF(rowChipX, chipY, rowChipX + CHIP_ROW_W, chipY + CHIP_H),
                        HIT_ROW_CHIP, i, row.show);
            }

            if (row.graph)
            {
                chip(dw, graphChipX, chipY, CHIP_GRAPH_W, i18n_bi::tr("settings.graph", L"Graph"),
                     *row.graph, false);
                if (isHovered(HIT_GRAPH_CHIP, i))
                    hoverRing(graphChipX, chipY, graphChipX + CHIP_GRAPH_W, chipY + CHIP_H, CHIP_R);
                pushHit(D2D1::RectF(graphChipX, chipY, graphChipX + CHIP_GRAPH_W, chipY + CHIP_H),
                        HIT_GRAPH_CHIP, i, row.graph);
            }
        }
    }

    float paneBottom = paneY + cardH;

    // Graph-height slider and metric-order reset both live on the Appearance tab.

    if (settingsGroup == GROUP_BEHAVIOR)
    {
        paneBottom += CARD_GAP;
        float btnH = 32.0f;
        float btnY = paneBottom;
        float btnW = 234.0f;
        bool hot = isHovered(HIT_ACTION, ACT_SAVE_PROFILE);

        if (hot)
            hoverFill(PX, btnY, PX + btnW, btnY + btnH, BTN_R);
        strokeRR(PX, btnY, PX + btnW, btnY + btnH, BTN_R, hot ? pal.faint : pal.border, 1.0f);
        txt(dw->pTextFormatLabel, PX, btnY, PX + btnW, btnY + btnH, pal.text,
            i18n_bi::tr("settings.save_profile", L"Save profile for foreground app"),
            DWRITE_TEXT_ALIGNMENT_CENTER);

        if (hot)
            hoverRing(PX, btnY, PX + btnW, btnY + btnH, BTN_R);
        pushHit(D2D1::RectF(PX, btnY, PX + btnW, btnY + btnH), HIT_ACTION, ACT_SAVE_PROFILE, nullptr);

        paneBottom += btnH;
    }

    if (settingsGroup == GROUP_CPU && !ru->cpuInfo.packagePowerAvailable)
    {
        txt(dw->pTextFormatMicro, PX, paneBottom + 8.0f, paneRight, paneBottom + 23.0f, pal.faint,
            i18n_bi::tr("settings.no_package_power",
                L"Package power counter is not present on this machine."));
        paneBottom += 23.0f;
    }

    float bottom = (paneBottom > railBottom) ? paneBottom : railBottom;

    float previewLeft = sidePreview ? (R - sideColumn) : L;
    float previewRight = R;
    float previewTop = sidePreview ? railTop : (bottom + CARD_GAP + 8.0f);

    float boxW = previewRight - previewLeft - CARD_PAD * 2.0f;

    float availableH = sidePreview
                           ? (viewHeight - previewTop - PAD - 52.0f)
                           : (viewHeight - TABBAR_H - 120.0f);
    if (availableH < 140.0f)
        availableH = 140.0f;

    float fit = 1.0f;
    if (panel.width > boxW && panel.width > 1.0f)
        fit = boxW / panel.width;
    if (panel.height > availableH && panel.height > 1.0f)
    {
        float vertical = availableH / panel.height;
        if (vertical < fit)
            fit = vertical;
    }
    if (fit < 0.25f)
        fit = 0.25f;

    float previewH = panel.height * fit + 52.0f;
    if (previewH < 120.0f)
        previewH = 120.0f;

    card(previewLeft, previewTop, previewRight, previewTop + previewH);

    eyebrow(dw, previewLeft + CARD_PAD, previewTop + 16.0f,
            fit < 0.999f
                ? wfmt(i18n_bi::trf("preview.scaled", L"PREVIEW \u00B7 %.0f%% OF ACTUAL SIZE"), fit * 100.0)
                : std::wstring(i18n_bi::tr("preview.actual", L"PREVIEW \u00B7 ACTUAL SIZE")));

    drawOverlayPreview(dw, ov, ru, previewLeft + CARD_PAD, previewTop + 36.0f,
                       previewRight - CARD_PAD, previewTop + previewH - 16.0f);

    float previewBottom = previewTop + previewH;
    y = (previewBottom > bottom ? previewBottom : bottom) + PAD;

    contentHeight = y + scrollOffsetY;
    clampScroll();
    drawScrollbar();
}

float draw_batteryinfo_bi::drawRunCard(init_dwrite_bi *dw, float L, float R, float y,
                                       const capture_bi::summary_bi &s, const wchar_t *title)
{
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float IW = IR - IX;

    card(L, y, R, y + 232.0f);
    eyebrow(dw, IX, y + 16.0f, title);

    txt(dw->pTextFormatSmall, IR - 320.0f, y + 14.0f, IR, y + 30.0f, pal.muted,
        widen(s.process) + L" " +
            wfmt(i18n_bi::trf("capture.frames_meta", L"\u00B7 %.0f s \u00B7 %u frames"),
                 s.seconds, (unsigned)s.frames),
        DWRITE_TEXT_ALIGNMENT_TRAILING, true);

    float colW = (IW - 32.0f) / 3.0f;
    float c1 = IX;
    float c2 = IX + colW + 16.0f;
    float c3 = IX + (colW + 16.0f) * 2.0f;
    float rowY = y + 44.0f;

    bool haveFrames = s.frames > 0;

    statCell(dw, c1, rowY, colW, i18n_bi::tr("capture.avg", L"AVERAGE"),
             haveFrames ? wfmt(L"%.1f fps", s.avgFps) : L"\u2014", !haveFrames);
    statCell(dw, c2, rowY, colW, i18n_bi::tr("capture.low1", L"1% LOW"),
             s.low1Valid ? wfmt(L"%.1f fps", s.low1Fps) : L"\u2014", !s.low1Valid);
    statCell(dw, c3, rowY, colW, i18n_bi::tr("capture.low01", L"0.1% LOW"),
             s.low01Valid ? wfmt(L"%.1f fps", s.low01Fps) : L"\u2014", !s.low01Valid);

    rowY += 52.0f;

    statCell(dw, c1, rowY, colW, i18n_bi::tr("capture.median", L"MEDIAN FRAME"),
             haveFrames ? wfmt(L"%.2f ms", s.medianMs) : L"\u2014", !haveFrames);
    statCell(dw, c2, rowY, colW, i18n_bi::tr("capture.worst", L"WORST FRAME"),
             haveFrames ? wfmt(L"%.1f ms", s.maxMs) : L"\u2014", !haveFrames);
    statCell(dw, c3, rowY, colW, i18n_bi::tr("capture.stutters", L"STUTTERS"),
             haveFrames ? wfmt(L"%u", s.stutters) : L"\u2014", !haveFrames);

    rowY += 52.0f;

    statCell(dw, c1, rowY, colW, i18n_bi::tr("capture.cpu_package", L"CPU PACKAGE"),
             s.packageValid ? wfmt(L"%.1f W", s.avgPackageW) : L"\u2014", !s.packageValid);
    statCell(dw, c2, rowY, colW, i18n_bi::tr("capture.energy", L"CPU ENERGY"),
             s.energyValid ? wfmt(L"%.2f Wh", s.energyWh) : L"\u2014", !s.energyValid);
    statCell(dw, c3, rowY, colW, i18n_bi::tr("capture.battery_life", L"BATTERY LIFE"),
             s.projectionValid ? wfmt(L"%.1f h", s.projectedHours) : L"\u2014",
             !s.projectionValid);

    rowY += 46.0f;

    bool effOk = s.energyValid && s.energyWh > 0.0 && s.frames > 0;

    if (effOk)
    {
        txt(dw->pTextFormatMicro, IX, rowY, IR, rowY + 15.0f, pal.faint,
            wfmt(i18n_bi::trf("capture.per_wh", L"%.0f frames per watt-hour"),
                 (double)s.frames / s.energyWh));
    }
    else
    {
        txt(dw->pTextFormatMicro, IX, rowY, IR, rowY + 15.0f, pal.faint,
            i18n_bi::tr("capture.no_power",
                L"Package power was not readable, so energy could not be measured."));
    }

    return 232.0f;
}

void draw_batteryinfo_bi::drawCaptureTab(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw,
                                         const capture_view_bi &cap)
{
    beginFrame(pRT);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float shift = -scrollOffsetY;

    float y = TABBAR_H + PAD + shift;

    card(L, y, R, y + 172.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("capture.session", L"SESSION"));

    if (cap.recording)
    {
        int mins = (int)(cap.seconds / 60.0);
        int secs = (int)cap.seconds % 60;

        fillEl(IX + 5.0f, y + 47.0f, 5.0f, pal.bad);
        txt(dw->pTextFormatDisplay, IX + 18.0f, y + 26.0f, IX + 200.0f, y + 68.0f, pal.text,
            wfmt(L"%d:%02d", mins, secs));

        txt(dw->pTextFormatSmall, IR - 260.0f, y + 32.0f, IR, y + 50.0f, pal.muted,
            wfmt(i18n_bi::trf("capture.frames", L"%u frames"), (unsigned)cap.frames),
            DWRITE_TEXT_ALIGNMENT_TRAILING);
        txt(dw->pTextFormatSmall, IR - 260.0f, y + 50.0f, IR, y + 68.0f, pal.muted,
            cap.liveLow1Valid
                ? wfmt(i18n_bi::trf("capture.fps_low", L"%.0f fps avg \u00B7 %.0f low"),
                       cap.liveFps, cap.liveLow1)
                : wfmt(i18n_bi::trf("capture.fps_avg", L"%.0f fps avg"), cap.liveFps),
            DWRITE_TEXT_ALIGNMENT_TRAILING);

        button(dw, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.stop_save", L"Stop and save"),
               true, isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }
    else if (cap.finalizing)
    {
        txt(dw->pTextFormatStrong, IX, y + 32.0f, IR, y + 52.0f, pal.text,
            i18n_bi::tr("capture.saving", L"Saving capture..."));
        txt(dw->pTextFormatSmall, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.saving.desc",
                L"The frame CSV and summary are being written in the background."));

        button(dw, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.wait", L"Please wait"),
               false, false);
    }
    else if (cap.finalizeFailed)
    {
        txt(dw->pTextFormatStrong, IX, y + 32.0f, IR, y + 52.0f, pal.bad,
            i18n_bi::tr("capture.failed", L"The last run could not be saved"));
        txt(dw->pTextFormatSmall, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.failed.desc",
                L"Nothing reached the captures folder. kestrel.log records why."));

        button(dw, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.start", L"Start recording"), true,
               isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }
    else
    {
        txt(dw->pTextFormatStrong, IX, y + 32.0f, IR, y + 52.0f, pal.text,
            i18n_bi::tr("capture.record_title", L"Record a run and measure it"));
        txt(dw->pTextFormatSmall, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.record_desc",
                L"Frame times, package power and what the run cost the battery."));

        button(dw, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.start", L"Start recording"), true,
               isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }

    if (!cap.finalizing)
    {
        pushHit(D2D1::RectF(IX, y + 80.0f, IX + 160.0f, y + 80.0f + BTN_H),
                HIT_ACTION, ACT_TOGGLE_CAPTURE, nullptr);
    }

    txt(dw->pTextFormatMicro, IX + 172.0f, y + 80.0f, IR, y + 112.0f, pal.faint,
        i18n_bi::tr("capture.hotkey", L"or press Ctrl+Alt+B anywhere"));

    txt(dw->pTextFormatSmall, IX, y + 126, IR - 274, y + 126 + CHIP_H, pal.text,
        i18n_bi::tr("capture.duration", L"Duration"));
    float dx = IR - 270;
    for (int seconds : {0, 30, 60, 120})
    {
        float width = seconds ? 56 : 84;
        bool locked = cap.recording || cap.finalizing;
        chip(dw, dx, y + 126, width,
             seconds ? wfmt(i18n_bi::trf("capture.seconds", L"%d s"), seconds)
                     : i18n_bi::tr("capture.manual", L"Manual"),
             duration == seconds, locked && duration != seconds);
        if (!locked)
            pushHit(D2D1::RectF(dx, y + 126, dx + width, y + 126 + CHIP_H), HIT_DURATION, seconds, nullptr);
        dx += width + 6;
    }
    y += 172.0f + CARD_GAP;

    if (cap.hasLast)
        y += drawRunCard(dw, L, R, y, cap.last, i18n_bi::tr("capture.last_run", L"LAST RUN")) + CARD_GAP;

    renderedFiles.clear();
    auto findRun = [&](std::string &file) -> const capture_bi::summary_bi * {
        if (!file.empty())
            for (const auto &run : cap.history)
                if (run.file == file)
                    return &run;
        file.clear();
        return nullptr;
    };
    auto a = findRun(runA);
    auto b = findRun(runB);
    bool expandInline = findRun(selectedRun) != nullptr;
    compareOffset = y - shift - TABBAR_H - PAD;
    float compareH = a && b ? COMPARISON_H : 88.0f;
    card(L, y, R, y + compareH);
    eyebrow(dw, IX, y + 21, i18n_bi::tr("compare.title", L"COMPARE RUNS"));
    std::wstring filter = gameFilter.empty() ? i18n_bi::tr("capture.filter", L"All games") : widen(gameFilter);
    if (filter.size() > 19)
    {
        filter.resize(IS_HIGH_SURROGATE(filter[17]) ? 17 : 18);
        filter += L"\u2026";
    }
    button(dw, IR - 190, y + 12, 190, filter + L"  \u25BE", false, isHovered(HIT_ACTION, ACT_FILTER));
    pushHit(D2D1::RectF(IR - 190, y + 12, IR, y + 12 + BTN_H), HIT_ACTION, ACT_FILTER, nullptr);
    if (!a || !b)
    {
        txt(dw->pTextFormatSmall, IX, y + 48, IR, y + 72, pal.muted,
            i18n_bi::tr("compare.hint", L"Choose A and B below to compare"));
    }
    else
    {
        using namespace capture_compare_bi;
        txt(dw->pTextFormatSmall, IX, y + 50, IR, y + 70, pal.text,
            L"A    " + widen(a->label) + L"    " + widen(a->process), DWRITE_TEXT_ALIGNMENT_LEADING, true);
        txt(dw->pTextFormatSmall, IX, y + 70, IR, y + 90, pal.text,
            L"B    " + widen(b->label) + L"    " + widen(b->process), DWRITE_TEXT_ALIGNMENT_LEADING, true);
        const auto va = metrics(*a);
        const auto vb = metrics(*b);
        const wchar_t *names[] = {
            i18n_bi::tr("compare.duration", L"Duration, s"),
            i18n_bi::tr("compare.fps", L"Average FPS"),
            i18n_bi::tr("capture.low1", L"1% LOW"),
            i18n_bi::tr("capture.low01", L"0.1% LOW"),
            i18n_bi::tr("compare.stutters", L"Stutters / min"),
            i18n_bi::tr("compare.power", L"CPU power, W"),
            i18n_bi::tr("compare.energy", L"CPU energy, Wh"),
            i18n_bi::tr("compare.efficiency", L"Frames / CPU Wh"),
            i18n_bi::tr("compare.battery", L"Battery draw, W")
        };
        static_assert(std::size(names) == COUNT);
        const float col = (IR - IX - 162) / 3;
        if (std::abs(a->seconds - b->seconds) > 0.5)
            txt(dw->pTextFormatMicro, IX, y + 94, IX + 162, y + 118, pal.bad,
                i18n_bi::tr("compare.unequal", L"Different durations"));
        for (int c = 0; c < 3; ++c)
        {
            float x = IR - (2 - c) * col;
            txt(dw->pTextFormatStrong, x - col, y + 94, x, y + 118, accentText(),
                c == 0 ? L"A" : c == 1 ? L"B" : L"B \u2212 A", DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        for (int i = 0; i < COUNT; ++i)
        {
            float top = y + 120 + i * 27;
            line(IX, top, IR, top, pal.border, 1);
            txt(dw->pTextFormatSmall, IX, top, IX + 162, top + 27, pal.muted, names[i]);
            value cells[] = {va[i], vb[i], difference(va[i], vb[i])};
            int precision = i == CPU_WH ? 3 : i == EFFICIENCY ? 0 : 1;
            for (int c = 0; c < 3; ++c)
            {
                float x = IR - (2 - c) * col;
                std::wstring number = cells[c] ? wfmt(c == 2 ? L"%+.*f" : L"%.*f", precision, *cells[c])
                                               : L"\u2014";
                txt(dw->pTextFormatSmall, x - col, top, x, top + 27, c == 2 ? accentText() : pal.text,
                    number, DWRITE_TEXT_ALIGNMENT_TRAILING, true);
            }
        }
    }
    y += compareH + CARD_GAP;

    float rowPitch = 40.0f;
    size_t historyRows = cap.history.size();

    float historyH = 66.0f + (float)historyRows * rowPitch;
    if (expandInline)
        historyH += 232.0f + CARD_GAP;
    if (cap.history.empty())
        historyH = 64.0f;

    card(L, y, R, y + historyH);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("capture.saved", L"SAVED RUNS"));

    if (cap.history.empty())
    {
        txt(dw->pTextFormatSmall, IX, y + 34.0f, IR, y + 52.0f, pal.faint,
            i18n_bi::tr("capture.none", L"Nothing recorded yet."));
    }
    else
    {
        txt(dw->pTextFormatMicro, IR - 220.0f, y + 18.0f, IR, y + 32.0f, pal.faint,
            i18n_bi::tr("capture.click", L"Click a run to see its full stats"),
            DWRITE_TEXT_ALIGNMENT_TRAILING);

        float listY = y + 40.0f;

        for (size_t i = 0; i < historyRows; ++i)
        {
            const capture_bi::summary_bi &h = cap.history[i];
            float ry = listY;

            renderedFiles.push_back(h.file);
            bool sel = !selectedRun.empty() && h.file == selectedRun;
            if (!sel && (ry + rowPitch <= TABBAR_H || ry >= viewHeight))
            {
                listY += rowPitch;
                continue;
            }
            bool hot = isHovered(HIT_CAPTURE_RUN, (int)i);

            if (sel)
                fillRR(IX - 4.0f, ry + 2.0f, IR + 4.0f, ry + rowPitch - 2.0f, 6.0f,
                       tint(accentColor, 0.10f));
            else if (hot)
                hoverFill(IX - 4.0f, ry + 2.0f, IR + 4.0f, ry + rowPitch - 2.0f, 6.0f);

            if (i > 0 && !sel)
                line(IX, ry, IR, ry, pal.border, 1.0f);

            fillEl(IX + 4.0f, ry + rowPitch * 0.5f, 3.0f,
                   sel ? accentText() : pal.disabled);

            txt(dw->pTextFormatValue, IX + 18.0f, ry + 5.0f, IR - 240.0f, ry + 23.0f,
                pal.text, widen(h.process), DWRITE_TEXT_ALIGNMENT_LEADING, true);
            txt(dw->pTextFormatMicro, IX + 18.0f, ry + 22.0f, IR - 240.0f, ry + 37.0f,
                pal.faint, widen(h.label), DWRITE_TEXT_ALIGNMENT_LEADING, true);

            txt(dw->pTextFormatValue, IR - 235.0f, ry + 5.0f, IR - 96.0f, ry + 23.0f,
                pal.text, wfmt(L"%.0f fps", h.avgFps), DWRITE_TEXT_ALIGNMENT_TRAILING);
            txt(dw->pTextFormatMicro, IR - 235.0f, ry + 22.0f, IR - 96.0f, ry + 37.0f,
                pal.muted,
                h.energyValid ? wfmt(L"%.0f s \u00B7 %.2f Wh", h.seconds, h.energyWh)
                              : wfmt(L"%.0f s", h.seconds),
                DWRITE_TEXT_ALIGNMENT_TRAILING);

            float chev = IR - 84.0f;
            float chevY = ry + rowPitch * 0.5f;
            const D2D1_COLOR_F &chevC = sel ? accentText() : pal.faint;
            if (sel)
            {
                line(chev - 5.0f, chevY - 2.0f, chev, chevY + 3.0f, chevC, 1.6f);
                line(chev, chevY + 3.0f, chev + 5.0f, chevY - 2.0f, chevC, 1.6f);
            }
            else
            {
                line(chev - 2.0f, chevY - 5.0f, chev + 3.0f, chevY, chevC, 1.6f);
                line(chev + 3.0f, chevY, chev - 2.0f, chevY + 5.0f, chevC, 1.6f);
            }

            pushHit(D2D1::RectF(IX - 4.0f, ry, IR - 70, ry + rowPitch), HIT_CAPTURE_RUN, (int)i, nullptr);
            chip(dw, IR - 64, ry + 6, 29, L"A", a == &h, false);
            chip(dw, IR - 29, ry + 6, 29, L"B", b == &h, false);
            pushHit(D2D1::RectF(IR - 64, ry + 6, IR - 35, ry + 6 + CHIP_H), HIT_COMPARE_A, (int)i, nullptr);
            pushHit(D2D1::RectF(IR - 29, ry + 6, IR, ry + 6 + CHIP_H), HIT_COMPARE_B, (int)i, nullptr);

            listY += rowPitch;

            if (sel)
                listY += drawRunCard(dw, IX - CARD_PAD + 10.0f, IR + CARD_PAD - 10.0f,
                                     listY, h, i18n_bi::tr("capture.run_detail", L"RUN DETAIL")) +
                         CARD_GAP;
        }
    }

    y += historyH + CARD_GAP;

    button(dw, L, y, 150.0f, i18n_bi::tr("capture.open_folder", L"Open captures folder"),
           false, isHovered(HIT_ACTION, ACT_OPEN_CAPTURES));
    pushHit(D2D1::RectF(L, y, L + 150.0f, y + BTN_H), HIT_ACTION, ACT_OPEN_CAPTURES, nullptr);

    y += BTN_H + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(dw, i18n_bi::tr("capture.footer",
        L"Frame times are written as CSV, one row per frame."));
    drawScrollbar();
}

void draw_batteryinfo_bi::drawAppearanceTab(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw,
                                            overlay_bi *ov)
{
    beginFrame(pRT);

    const wchar_t *CORNER_NAMES[] = {
        i18n_bi::tr("corner.tl", L"Top left"),
        i18n_bi::tr("corner.tr", L"Top right"),
        i18n_bi::tr("corner.bl", L"Bottom left"),
        i18n_bi::tr("corner.br", L"Bottom right")};

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float IW = IR - IX;
    float shift = -scrollOffsetY;

    D2D1_COLOR_F active = accentText();
    float y = TABBAR_H + PAD + shift;

    card(L, y, R, y + 60.0f);
    txt(dw->pTextFormatStrong, IX, y + 14, IR - 220, y + 46, pal.text,
        i18n_bi::tr("language.title", L"Interface language"));
    std::wstring language = i18n_bi::name(i18n_bi::language());
    if (language.empty())
        language = widen(i18n_bi::language());
    float langY = y + (60 - BTN_H) * 0.5f;
    button(dw, IR - 206, langY, 206, language + L"   ▾", false, isHovered(HIT_ACTION, ACT_LANGUAGE));
    pushHit(D2D1::RectF(IR - 206, langY, IR, langY + BTN_H), HIT_ACTION, ACT_LANGUAGE, nullptr);
    y += 60 + CARD_GAP;

    const int themeCols = IW < 600 ? 2 : 3;
    float chipH = 72.0f;
    float gap = 8.0f;
    float previewW = (IW - (themeCols - 1) * gap) / (float)themeCols;
    int themeRows = (THEME_COUNT + themeCols - 1) / themeCols;
    float previewY = y + 38.0f;
    float themeGridBottom = previewY + themeRows * (chipH + gap) - gap;

    // Size the card to the actual grid; a fixed height left the last rows
    // spilling outside the card.
    card(L, y, R, themeGridBottom + 14.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("appearance.theme", L"THEME"));

    for (int i = 0; i < THEME_COUNT; ++i)
    {
        int col = i % themeCols;
        int row = i / themeCols;
        float bx = IX + col * (previewW + gap);

        D2D1_COLOR_F chipBg = pal.inset;
        D2D1_COLOR_F chipBorder = pal.border;

        fillRR(bx, previewY + row * (chipH + gap), bx + previewW, previewY + row * (chipH + gap) + chipH,
               6.0f, chipBg);
        strokeRR(bx, previewY + row * (chipH + gap), bx + previewW, previewY + row * (chipH + gap) + chipH,
                 6.0f, chipBorder, 1.0f);

        bool selected = (i == themeIndex);
        if (selected)
            strokeRR(bx - 2.0f, previewY + row * (chipH + gap) - 2.0f,
                     bx + previewW + 2.0f, previewY + row * (chipH + gap) + chipH + 2.0f,
                     8.0f, active, 2.0f);
        else if (isHovered(HIT_THEME, i))
            strokeRR(bx - 2.0f, previewY + row * (chipH + gap) - 2.0f,
                     bx + previewW + 2.0f, previewY + row * (chipH + gap) + chipH + 2.0f,
                     8.0f, pal.faint, 1.5f);

        D2D1_COLOR_F swatch = accentColor;
        if (i == THEME_NORD) swatch = c(0x5E81AC);
        else if (i == THEME_DRACULA) swatch = c(0xBD93F9);
        else if (i == THEME_GRUVBOX) swatch = c(0x83A598);
        else if (i == THEME_DEUTERANOPIA_DARK || i == THEME_DEUTERANOPIA_LIGHT) swatch = c(0x4488DD);
        else if (i == THEME_PROTANOPIA_DARK || i == THEME_PROTANOPIA_LIGHT) swatch = c(0x6699DD);
        else if (i == THEME_TRITANOPIA_DARK || i == THEME_TRITANOPIA_LIGHT) swatch = c(0xCC3366);

        fillRR(bx + 8.0f, previewY + row * (chipH + gap) + 8.0f,
               bx + 20.0f, previewY + row * (chipH + gap) + 20.0f, 3.0f, swatch);

        txt(dw->pTextFormatSmall,
            bx + 28.0f, previewY + row * (chipH + gap) + 6.0f,
            bx + previewW - 4.0f, previewY + row * (chipH + gap) + 22.0f,
            selected ? active : pal.text,
            themeName(i));

        float barY = previewY + row * (chipH + gap) + 30.0f;
        D2D1_COLOR_F barPal[4] = {swatch, c(0x7FB894), c(0xD9B585), c(0xC98C8C)};
        float barW = (previewW - 20.0f) / 4.0f;
        for (int b = 0; b < 4; ++b)
        {
            fillRR(bx + 8.0f + b * (barW + 2.0f), barY,
                   bx + 8.0f + (b + 1) * barW + b * 2.0f, barY + 8.0f,
                   2.0f, barPal[b]);
        }

        pushHit(D2D1::RectF(bx, previewY + row * (chipH + gap),
                            bx + previewW, previewY + row * (chipH + gap) + chipH),
                HIT_THEME, i, nullptr);
    }

    y = themeGridBottom + 14.0f + CARD_GAP;

    card(L, y, R, y + 146.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("appearance.accent", L"ACCENT"));

    float swatchY = y + 39.0f;
    for (size_t i = 0; i < colorPalette.size(); ++i)
    {
        float sx = IX + (i % 8) * (SWATCH + SWATCH_GAP);
        float sy = swatchY + (i / 8) * (SWATCH + SWATCH_GAP);

        fillRR(sx, sy, sx + SWATCH, sy + SWATCH, BTN_R, colorPalette[i]);

        const float eps = 0.01f;
        if (std::fabs(colorPalette[i].r - accentColor.r) < eps &&
            std::fabs(colorPalette[i].g - accentColor.g) < eps &&
            std::fabs(colorPalette[i].b - accentColor.b) < eps)
        {
            strokeRR(sx - 4.0f, sy - 4.0f, sx + SWATCH + 4.0f, sy + SWATCH + 4.0f,
                     8.0f, pal.text, 2.0f);
        }
        else if (isHovered(HIT_ACCENT, (int)i))
        {
            strokeRR(sx - 4.0f, sy - 4.0f, sx + SWATCH + 4.0f, sy + SWATCH + 4.0f,
                     8.0f, pal.faint, 1.5f);
        }

        pushHit(D2D1::RectF(sx, sy, sx + SWATCH, sy + SWATCH), HIT_ACCENT, (int)i, nullptr);
    }

    txt(dw->pTextFormatMicro, IX, y + 127.0f, IR, y + 142.0f, pal.faint,
        i18n_bi::tr("appearance.accent.desc",
            L"Used for highlights, the charge bar and selected controls."));

    y += 146.0f + CARD_GAP;

    card(L, y, R, y + 145.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("appearance.position", L"OVERLAY POSITION"));

    float boxY = y + 39.0f;
    float boxW = 108.0f;
    float boxH = 68.0f;
    float boxGap = 16.0f;

    for (int i = 0; i < 4; ++i)
    {
        float bx = IX + i * (boxW + boxGap);
        bool selected = (ov && (int)ov->corner == i);
        bool hot = isHovered(HIT_CORNER, i);

        if (selected)
            fillRR(bx, boxY, bx + boxW, boxY + boxH, BTN_R, tint(active, 0.10f));
        else if (hot)
            hoverFill(bx, boxY, bx + boxW, boxY + boxH, BTN_R);

        strokeRR(bx, boxY, bx + boxW, boxY + boxH, BTN_R,
                 selected ? active : (hot ? pal.faint : pal.border), selected ? 2.0f : 1.0f);

        float panelW = 40.0f;
        float panelH = 22.0f;
        float ppx = (i % 2 == 0) ? (bx + 8.0f) : (bx + boxW - 8.0f - panelW);
        float ppy = (i < 2) ? (boxY + 8.0f) : (boxY + boxH - 8.0f - panelH);

        fillRR(ppx, ppy, ppx + panelW, ppy + panelH, 4.0f, selected ? active : pal.disabled);

        txt(dw->pTextFormatMicro, bx, boxY + boxH + 6.0f, bx + boxW, boxY + boxH + 20.0f,
            selected ? active : pal.faint, CORNER_NAMES[i], DWRITE_TEXT_ALIGNMENT_CENTER);

        pushHit(D2D1::RectF(bx, boxY, bx + boxW, boxY + boxH + 20.0f), HIT_CORNER, i, nullptr);
    }

    y += 145.0f + CARD_GAP;

    // Graph height (moved here from the Settings tab). Draggable slider.
    card(L, y, R, y + 74.0f);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("appearance.graph_height", L"GRAPH HEIGHT"));
    txt(dw->pTextFormatSmall, IR - 90.0f, y + 12.0f, IR, y + 30.0f, pal.text,
        wfmt(L"%.1fx", ov ? ov->graphHeightMultiplier : 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
    if (ov)
    {
        float gsL = IX;
        float gsR = IR;
        float gsY = y + 44.0f;
        float gsH = 14.0f;
        fillRR(gsL, gsY, gsR, gsY + gsH, 7.0f, pal.inset);

        float gsFrac = (ov->graphHeightMultiplier - 0.5f) / 2.5f;
        if (gsFrac < 0.0f) gsFrac = 0.0f;
        if (gsFrac > 1.0f) gsFrac = 1.0f;
        float gsFill = gsL + gsFrac * (gsR - gsL);
        fillRR(gsL, gsY, gsFill, gsY + gsH, 7.0f, tint(active, 0.5f));
        float gsKnobR = 8.0f;
        fillEl(gsFill, gsY + gsH * 0.5f, gsKnobR, pal.knob);
        strokeRR(gsFill - gsKnobR, gsY + gsH * 0.5f - gsKnobR,
                 gsFill + gsKnobR, gsY + gsH * 0.5f + gsKnobR,
                 gsKnobR, isHovered(HIT_GRAPHHEIGHT, 0) ? active : pal.border, 1.5f);

        graphSliderTrack = D2D1::RectF(gsL, gsY, gsR, gsY + gsH);
        pushHit(D2D1::RectF(gsL, gsY - 8.0f, gsR, gsY + gsH + 8.0f), HIT_GRAPHHEIGHT, 0, nullptr);
    }
    y += 74.0f + CARD_GAP;

    card(L, y, R, y + 246.0f);
    txt(dw->pTextFormatValue, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.refresh", L"Refresh rate"));
    txt(dw->pTextFormatMicro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.refresh.desc", L"Slower redraws cost less while playing"));

    const int RATES[4] = {50, 100, 250, 500};
    float rateX = IR - 4.0f * 52.0f - 3.0f * 6.0f;

    for (int i = 0; i < 4; ++i)
    {
        float bx = rateX + i * 58.0f;
        bool on = (ov && ov->refreshMs == RATES[i]);
        bool hot = isHovered(HIT_REFRESH, i);

        if (on)
        {
            fillRR(bx, y + 21.0f, bx + 52.0f, y + 51.0f, BTN_R, accentColor);
            txt(dw->pTextFormatMicro, bx, y + 21.0f, bx + 52.0f, y + 51.0f,
                D2D1::ColorF(0xFFFFFF), wfmt(L"%d ms", RATES[i]),
                DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        else
        {
            if (hot)
                hoverFill(bx, y + 21.0f, bx + 52.0f, y + 51.0f, BTN_R);

            strokeRR(bx, y + 21.0f, bx + 52.0f, y + 51.0f, BTN_R,
                     hot ? pal.faint : pal.border, 1.0f);
            txt(dw->pTextFormatMicro, bx, y + 21.0f, bx + 52.0f, y + 51.0f, pal.text,
                wfmt(L"%d ms", RATES[i]), DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        pushHit(D2D1::RectF(bx, y + 21.0f, bx + 52.0f, y + 51.0f), HIT_REFRESH,
                RATES[i], nullptr);
    }

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(dw->pTextFormatValue, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.scale", L"Overlay scale"));
    txt(dw->pTextFormatMicro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.scale.desc", L"Size of the in-game panel and its text"));

    float scStepY = y + 21.0f;
    float scMinusX = IR - 108.0f;
    float scPlusX = IR - 30.0f;

    if (isHovered(HIT_SCALE, -1))
        hoverFill(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f, BTN_R);

    strokeRR(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(scMinusX + 9.0f, scStepY + 15.0f, scMinusX + 21.0f, scStepY + 15.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f), HIT_SCALE, -1, nullptr);

    txt(dw->pTextFormatSmall, IR - 74.0f, scStepY, IR - 32.0f, scStepY + 30.0f, pal.text,
        wfmt(L"%d%%", ov ? ov->getScale() : 100), DWRITE_TEXT_ALIGNMENT_CENTER);

    if (isHovered(HIT_SCALE, 1))
        hoverFill(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f, BTN_R);

    strokeRR(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(scPlusX + 9.0f, scStepY + 15.0f, scPlusX + 21.0f, scStepY + 15.0f, pal.text, 1.6f);
    line(scPlusX + 15.0f, scStepY + 9.0f, scPlusX + 15.0f, scStepY + 21.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f), HIT_SCALE, 1, nullptr);

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(dw->pTextFormatValue, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.margin", L"Overlay margin"));
    txt(dw->pTextFormatMicro, IX, y + 36.0f, IX + 320.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.margin.desc", L"Distance from the screen edge"));

    float stepY = y + 21.0f;
    float minusX = IR - 108.0f;
    float plusX = IR - 30.0f;

    if (isHovered(HIT_MARGIN, -1))
        hoverFill(minusX, stepY, minusX + 30.0f, stepY + 30.0f, BTN_R);

    strokeRR(minusX, stepY, minusX + 30.0f, stepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(minusX + 9.0f, stepY + 15.0f, minusX + 21.0f, stepY + 15.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(minusX, stepY, minusX + 30.0f, stepY + 30.0f), HIT_MARGIN, -1, nullptr);

    txt(dw->pTextFormatSmall, IR - 74.0f, stepY, IR - 32.0f, stepY + 30.0f, pal.text,
        wfmt(L"%d px", ov ? ov->margin : 0), DWRITE_TEXT_ALIGNMENT_CENTER);

    if (isHovered(HIT_MARGIN, 1))
        hoverFill(plusX, stepY, plusX + 30.0f, stepY + 30.0f, BTN_R);

    strokeRR(plusX, stepY, plusX + 30.0f, stepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(plusX + 9.0f, stepY + 15.0f, plusX + 21.0f, stepY + 15.0f, pal.text, 1.6f);
    line(plusX + 15.0f, stepY + 9.0f, plusX + 15.0f, stepY + 21.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(plusX, stepY, plusX + 30.0f, stepY + 30.0f), HIT_MARGIN, 1, nullptr);

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(dw->pTextFormatValue, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.opacity", L"Overlay opacity"));
    txt(dw->pTextFormatMicro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.opacity.desc", L"Transparency of the in-game panel"));

    float alStepY = y + 21.0f;
    float alMinusX = IR - 108.0f;
    float alPlusX = IR - 30.0f;

    if (isHovered(HIT_ALPHA, -1))
        hoverFill(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f, BTN_R);

    strokeRR(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(alMinusX + 9.0f, alStepY + 15.0f, alMinusX + 21.0f, alStepY + 15.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f), HIT_ALPHA, -1, nullptr);

    txt(dw->pTextFormatSmall, IR - 74.0f, alStepY, IR - 32.0f, alStepY + 30.0f, pal.text,
        wfmt(L"%d%%", ov ? (ov->overlayAlpha * 100 / 255) : 100), DWRITE_TEXT_ALIGNMENT_CENTER);

    if (isHovered(HIT_ALPHA, 1))
        hoverFill(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f, BTN_R);

    strokeRR(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(alPlusX + 9.0f, alStepY + 15.0f, alPlusX + 21.0f, alStepY + 15.0f, pal.text, 1.6f);
    line(alPlusX + 15.0f, alStepY + 9.0f, alPlusX + 15.0f, alStepY + 21.0f, pal.text, 1.6f);
    pushHit(D2D1::RectF(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f), HIT_ALPHA, 1, nullptr);

    y += 72.0f + PAD;

    contentHeight = y + scrollOffsetY;
    clampScroll();
    drawScrollbar();
}

void draw_batteryinfo_bi::drawAboutTab(ID2D1HwndRenderTarget *pRT, init_dwrite_bi *dw,
                                       const diag_bi &diag, const update_view_bi &upd)
{
    beginFrame(pRT);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float shift = -scrollOffsetY;

    float y = TABBAR_H + PAD + shift;

    card(L, y, R, y + 176.0f);
    logoMark(IX, y + 20.0f, 48.0f);

    txt(dw->pTextFormatTitle, IX + 64.0f, y + 21.0f, IX + 320.0f, y + 53.0f, pal.text, L"Kestrel");
    txt(dw->pTextFormatLabel, IX + 64.0f, y + 54.0f, IX + 360.0f, y + 70.0f, pal.muted,
        wfmt(i18n_bi::trf("about.version", L"Version %d.%d.%d \u00B7 portable build"),
             APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH));

    txt(dw->pTextFormatSmall, IX, y + 89.0f, IR, y + 107.0f, pal.muted,
        i18n_bi::tr("about.desc1",
            L"Battery health, CPU and GPU load, package power and real"));
    txt(dw->pTextFormatSmall, IX, y + 107.0f, IR, y + 125.0f, pal.muted,
        i18n_bi::tr("about.desc2",
            L"per-application frame timing, in an always-on-top overlay."));

    button(dw, IX, y + 137.0f, 96.0f, i18n_bi::tr("about.repository", L"Repository"),
           false, isHovered(HIT_ACTION, ACT_OPEN_REPO));
    pushHit(D2D1::RectF(IX, y + 137.0f, IX + 96.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_REPO, nullptr);

    button(dw, IX + 106.0f, y + 137.0f, 158.0f, i18n_bi::tr("about.issue", L"Report an issue"),
           false, isHovered(HIT_ACTION, ACT_OPEN_ISSUES));
    pushHit(D2D1::RectF(IX + 106.0f, y + 137.0f, IX + 264.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_ISSUES, nullptr);

    button(dw, IX + 274.0f, y + 137.0f, 90.0f, i18n_bi::tr("about.licence", L"Licence"),
           false, isHovered(HIT_ACTION, ACT_OPEN_LICENCE));
    pushHit(D2D1::RectF(IX + 274.0f, y + 137.0f, IX + 364.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_LICENCE, nullptr);

    y += 176.0f + CARD_GAP;

    float updateH = 116.0f;
    card(L, y, R, y + updateH);
    eyebrow(dw, IX, y + 16.0f, i18n_bi::tr("about.updates", L"UPDATES"));

    std::wstring status;
    D2D1_COLOR_F statusColor = pal.muted;

    std::wstring primaryLabel = i18n_bi::tr("about.check", L"Check for updates");
    int primaryAction = ACT_CHECK_UPDATE;
    bool primaryEnabled = true;

    switch (upd.state)
    {
    case 1:
        status = i18n_bi::tr("about.contacting", L"Contacting GitHub\u2026");
        primaryLabel = i18n_bi::tr("about.checking", L"Checking\u2026");
        primaryEnabled = false;
        break;

    case 2:
        status = wfmt(i18n_bi::trf("about.newest", L"%d.%d.%d is the newest release"),
                      APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);
        statusColor = pal.ok;
        break;

    case 3:
        status = wfmt(i18n_bi::trf("about.update_available", L"Version %ls is available"),
                      widen(upd.version).c_str());
        statusColor = pal.warn;
        primaryLabel = wfmt(i18n_bi::trf("about.download", L"Download %ls"),
                            widen(upd.version).c_str());
        primaryAction = ACT_DOWNLOAD_UPDATE;
        break;

    case 4:
        status = wfmt(i18n_bi::trf("about.downloading_pct", L"Downloading\u2026 %d%%"), upd.progress);
        primaryLabel = i18n_bi::tr("about.downloading", L"Downloading\u2026");
        primaryEnabled = false;
        break;

    case 5:
        status = wfmt(i18n_bi::trf("about.update_ready", L"Version %ls is ready to install"),
                      widen(upd.version).c_str());
        statusColor = pal.ok;
        primaryLabel = i18n_bi::tr("about.install", L"Install and restart");
        primaryAction = ACT_INSTALL_UPDATE;
        break;

    case 6:
        status = widen(upd.message);
        statusColor = pal.bad;
        primaryLabel = i18n_bi::tr("about.retry", L"Try again");
        break;

    default:
        status = i18n_bi::tr("about.no_check",
            L"Kestrel does not check for updates on its own.");
        break;
    }

    txt(dw->pTextFormatSmall, IX, y + 34.0f, IR, y + 52.0f, statusColor, status);

    if (upd.state == 4)
    {
        float fraction = (float)upd.progress / 100.0f;
        bar(IX, y + 58.0f, IR - IX, 6.0f, fraction, accentColor);
    }

    float btnY = y + 74.0f;
    float primaryW = 168.0f;

    if (primaryEnabled)
    {
        button(dw, IX, btnY, primaryW, primaryLabel, true,
               isHovered(HIT_ACTION, primaryAction));
        pushHit(D2D1::RectF(IX, btnY, IX + primaryW, btnY + BTN_H),
                HIT_ACTION, primaryAction, nullptr);
    }
    else
    {
        fillRR(IX, btnY, IX + primaryW, btnY + BTN_H, BTN_R, pal.inset);
        txt(dw->pTextFormatSmall, IX, btnY, IX + primaryW, btnY + BTN_H, pal.disabled,
            primaryLabel, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    if (upd.backupAvailable)
    {
        float rollX = IX + primaryW + 10.0f;
        float rollW = 158.0f;

        std::wstring rollLabel = upd.backupVersion.empty()
                                     ? i18n_bi::tr("about.rollback", L"Roll back")
                                     : wfmt(i18n_bi::trf("about.rollback_to", L"Roll back to %ls"),
                                            widen(upd.backupVersion).c_str());

        button(dw, rollX, btnY, rollW, rollLabel, false, isHovered(HIT_ACTION, ACT_ROLLBACK));
        pushHit(D2D1::RectF(rollX, btnY, rollX + rollW, btnY + BTN_H),
                HIT_ACTION, ACT_ROLLBACK, nullptr);
    }

    y += updateH + CARD_GAP;

    float diagH = 335.0f;
    card(L, y, R, y + diagH);
    eyebrow(dw, IX, y + 16.0f,
            i18n_bi::tr("about.diag_title", L"WHAT KESTREL CAN READ ON THIS MACHINE"));

    struct diag_row
    {
        std::wstring label;
        std::wstring status;
        bool ok;
    };

    std::vector<diag_row> lines;

    diag_row d0 = {i18n_bi::tr("about.diag_frame", L"Frame timing (ETW)"),
                   diag.frameTiming ? i18n_bi::tr("about.active", L"Active")
                                    : diag.frameReason,
                   diag.frameTiming};
    if (!diag.process.empty())
        d0.status += L" · " + widen(diag.process);
    if (d0.status.empty())
        d0.status = i18n_bi::tr("about.unavailable", L"Unavailable");
    lines.push_back(d0);

    diag_row d1 = {i18n_bi::tr("about.diag_cpu_power", L"CPU package power"),
                   diag.cpuPower ? i18n_bi::tr("about.energy_meter", L"Energy Meter counter")
                                 : i18n_bi::tr("about.counter_missing", L"Counter not present"),
                   diag.cpuPower};
    lines.push_back(d1);

    diag_row d2 = {i18n_bi::tr("about.diag_gpu", L"GPU load"),
                   diag.gpuName.empty() ? i18n_bi::tr("about.no_adapter", L"No adapter")
                                        : widen(diag.gpuName),
                   !diag.gpuName.empty()};
    lines.push_back(d2);

    diag_row d3 = {i18n_bi::tr("about.diag_battery", L"Battery"),
                   diag.battery ? wfmt(i18n_bi::trf("about.one_device", L"1 device \u00B7 %ls"),
                                       widen(diag.chemistry).c_str())
                                : i18n_bi::tr("about.no_device", L"No device"),
                   diag.battery};
    lines.push_back(d3);

    diag_row d4 = {i18n_bi::tr("about.diag_per_core", L"Per-core load"),
                   wfmt(i18n_bi::trf("about.threads", L"%d threads"), diag.threads),
                   diag.threads > 0};
    lines.push_back(d4);

    diag_row d5 = {i18n_bi::tr("about.diag_hotkeys", L"Global hotkeys"),
                    diag.hotkeys ? i18n_bi::tr("about.registered", L"Registered")
                                 : widen(diag.hotkeyReason),
                    diag.hotkeys};
    lines.push_back(d5);

    for (size_t i = 0; i < lines.size(); ++i)
    {
        float ry = y + 37.0f + i * 40.0f;

        if (i > 0)
            line(IX, ry, IR, ry, pal.border, 1.0f);

        fillEl(IX + 4.0f, ry + 20.0f, 4.0f, lines[i].ok ? pal.ok : pal.warn);
        txt(dw->pTextFormatValue, IX + 20.0f, ry + 11.0f, IX + 240.0f, ry + 29.0f,
            pal.text, lines[i].label);
        txt(dw->pTextFormatLabel, IX + 244.0f, ry + 11.0f, IR, ry + 29.0f,
            lines[i].ok ? pal.muted : pal.warn, lines[i].status,
            DWRITE_TEXT_ALIGNMENT_TRAILING, true);
    }

    float logY = y + diagH - 46.0f;
    button(dw, IX, logY - 1.0f, 110.0f, i18n_bi::tr("about.open_log", L"Open log file"),
           false, isHovered(HIT_ACTION, ACT_OPEN_LOG));
    pushHit(D2D1::RectF(IX, logY - 1.0f, IX + 110.0f, logY + 31.0f),
            HIT_ACTION, ACT_OPEN_LOG, nullptr);

    y += diagH + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(dw, i18n_bi::tr("about.footer", L"MIT licence \u00B7 github.com/semiloker/Kestrel"));
    drawScrollbar();
}

draw_batteryinfo_bi::click_result_bi draw_batteryinfo_bi::handleClick(POINT cursorPos,
                                                                     overlay_bi *ov,
                                                                     resource_usage_bi *ru,
                                                                     batteryinfo_bi *bi)
{
    click_result_bi result;

    for (size_t i = 0; i < hits.size(); ++i)
    {
        const hit_bi &h = hits[i];

        if (h.kind != HIT_TAB && h.rect.top < TABBAR_H)
            continue;

        if (!inRect(h.rect, cursorPos))
            continue;

        result.handled = true;

        switch (h.kind)
        {
        case HIT_TAB:
            setTab((selected_option)h.index);
            break;

        case HIT_FORMAT:
            expandedMetric = expandedMetric == h.index ? -1 : h.index;
            break;

        case HIT_LABEL:
        case HIT_RANGE:
        case HIT_TOGGLE:
        case HIT_ROW_CHIP:
        case HIT_GRAPH_CHIP:
            if (h.state)
            {
                bool wasAutostart = ru ? ru->start_With_Windows : false;
                bool wasAdmin = ru ? ru->start_As_Admin : false;

                *h.state = !*h.state;

                if (ru && ru->start_As_Admin != wasAdmin)
                    result.toggledAdmin = true;
                else if (ru && ru->start_With_Windows != wasAutostart)
                    result.toggledAutostart = true;

                if (ov && h.state == &ov->clickable)
                    ov->updateClickThrough();

                result.needsSave = true;
            }
            break;

        case HIT_RAIL:
            setSettingsGroup(h.index);
            break;

        case HIT_PRESET:
            applyPreset(h.index, ov, ru, bi);
            result.needsSave = true;
            break;

        case HIT_THEME:
            setTheme(h.index);
            result.needsBrushRebuild = true;
            result.needsSave = true;
            break;

        case HIT_ACCENT:
            if (h.index >= 0 && h.index < (int)colorPalette.size())
            {
                accentColor = colorPalette[h.index];
                result.needsBrushRebuild = true;
                result.needsSave = true;
            }
            break;

        case HIT_CORNER:
            if (ov)
            {
                ov->corner = (overlay_bi::corner_bi)h.index;
                ov->UpdatePosition();
                result.needsSave = true;
            }
            break;

        case HIT_REFRESH:
            if (ov && h.index >= 30 && h.index <= 2000)
            {
                ov->refreshMs = h.index;
                result.needsSave = true;
                result.refreshChanged = true;
            }
            break;

        case HIT_MARGIN:
            if (ov)
            {
                ov->margin += h.index * 2;
                if (ov->margin < 0)
                    ov->margin = 0;
                if (ov->margin > 200)
                    ov->margin = 200;

                ov->UpdatePosition();
                result.needsSave = true;
            }
            break;

        case HIT_ALPHA:
            if (ov)
            {
                int step = h.index * 25;
                int newAlpha = ov->overlayAlpha + step;
                if (newAlpha < 25)
                    newAlpha = 25;
                if (newAlpha > 255)
                    newAlpha = 255;
                ov->overlayAlpha = newAlpha;
                result.needsSave = true;
            }
            break;

        case HIT_SCALE:
            if (ov)
            {
                ov->setScale(ov->getScale() + h.index * 25);
                result.needsSave = true;
            }
            break;

        case HIT_MEMUNIT:
            if (ru && h.index >= resource_usage_bi::MEM_UNIT_AUTO &&
                h.index <= resource_usage_bi::MEM_UNIT_GB)
            {
                ru->memUnit = h.index;
                result.needsSave = true;
            }
            break;

        case HIT_MOVEUP:
        case HIT_MOVEDOWN:
            if (ov)
            {
                std::vector<int> &order = ov->hud.metricOrder;
                if (order.empty())
                {
                    order.resize(HUD_M_COUNT);
                    for (int mi = 0; mi < HUD_M_COUNT; ++mi)
                        order[mi] = mi;
                }

                int metricId = -1;
                std::vector<row_bi> &rows = rowScratch;
                int rowCount = buildGroupRows(settingsGroup, ov, ru, bi, rows);
                if (h.index >= 0 && h.index < rowCount)
                    metricId = rows[h.index].metricId;

                if (metricId >= 0)
                {
                    int pos = -1;
                    for (size_t oi = 0; oi < order.size(); ++oi)
                    {
                        if (order[oi] == metricId)
                        {
                            pos = (int)oi;
                            break;
                        }
                    }
                    if (pos >= 0)
                    {
                        int step = h.kind == HIT_MOVEUP ? -1 : 1;
                        for (int next = pos + step; next >= 0 && next < (int)order.size(); next += step)
                        {
                            const auto &m = ov->hud.metrics[order[next]];
                            if (m.graph == ov->hud.metrics[metricId].graph && m.show)
                            {
                                std::swap(order[pos], order[next]);
                                result.needsSave = true;
                                break;
                            }
                        }
                    }
                }
            }
            break;

        case HIT_GRAPHHEIGHT:
            if (ov)
            {
                float sliderL = h.rect.left;
                float sliderR = h.rect.right;
                float frac = (cursorPos.x - sliderL) / (sliderR - sliderL);
                if (frac < 0.0f) frac = 0.0f;
                if (frac > 1.0f) frac = 1.0f;
                ov->graphHeightMultiplier = 0.5f + frac * 2.5f;
                result.needsSave = true;
            }
            break;

        case HIT_RESETORDER:
            if (ov)
            {
                ov->hud.metricOrder.clear();
                result.needsSave = true;
            }
            break;

        case HIT_DURATION:
            duration = capture_bi::validDuration(h.index);
            result.needsSave = true;
            break;

        case HIT_CAPTURE_RUN:
        case HIT_COMPARE_A:
        case HIT_COMPARE_B:
            if (h.index >= 0 && (size_t)h.index < renderedFiles.size())
            {
                const auto &file = renderedFiles[h.index];
                auto &target = h.kind == HIT_CAPTURE_RUN ? selectedRun : h.kind == HIT_COMPARE_A ? runA : runB;
                if (h.kind != HIT_CAPTURE_RUN)
                {
                    auto &other = h.kind == HIT_COMPARE_A ? runB : runA;
                    if (other == file)
                        other.clear();
                }
                target = target == file ? "" : file;
                if (h.kind != HIT_CAPTURE_RUN && !runA.empty() && !runB.empty() &&
                    (scrollOffsetY > compareOffset ||
                     compareOffset - scrollOffsetY + TABBAR_H + PAD + COMPARISON_H > viewHeight - FOOTER_H))
                    scrollOffsetY = compareOffset;
            }
            break;

        case HIT_USERPRESET_APPLY:
            if (h.index >= 0 && h.index < 3 && !userPreset[h.index].empty())
            {
                applyLayout(userPreset[h.index], ov, ru, bi);
                result.needsSave = true;
            }
            break;

        case HIT_USERPRESET_SAVE:
            if (h.index >= 0 && h.index < 3)
            {
                userPreset[h.index] = captureLayout(ov, ru, bi);
                result.needsSave = true;
            }
            break;

        case HIT_ACTION:
            result.action = h.index;
            break;

        default:
            result.handled = false;
            break;
        }

        if (result.needsSave)
            settingsDirty = true;

        if (result.handled)
            return result;
    }

    return result;
}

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
    const float PAD = 20.0f;
    const float CONTENT_MAX = 1040.0f;
    const float CARD_R = 6.0f;
    const float CARD_PAD = 16.0f;
    const float CARD_GAP = 12.0f;

    const float ROW_H = 52.0f;
    const float METRIC_ROW_H = 64.0f;

    const float CHIP_H = 28.0f;
    const float CHIP_R = 6.0f;

    const float TOGGLE_W = 44.0f;
    const float TOGGLE_H = 24.0f;
    const float KNOB_R = 9.0f;

    const float BTN_H = 32.0f;
    const float BTN_R = 6.0f;

    const int MASTER_TOGGLE_INDEX = -100;
    const float FOOTER_H = 30.0f;
    const float COMPARISON_H = 376.0f;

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

    bool inRect(const rect_bi &r, POINT p)
    {
        return p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom;
    }

}

draw_batteryinfo_bi::draw_batteryinfo_bi()
{
    setTheme(THEME_DARK);
}

void draw_batteryinfo_bi::setTheme(int index)
{
    // Preserve the luminance preference of legacy light themes in 1.6 INIs.
    bool light = index == THEME_LIGHT || index == 6 || index == 8 || index == 10;
    nightMode = !light;
    themeIndex = light ? THEME_LIGHT : THEME_DARK;
    auto gray = [light](int dark, int pale) { return ink_bi((light ? pale : dark) * 0x010101); };
    pal.bg = gray(9, 250);
    pal.surface = gray(17, 255);
    pal.inset = gray(29, 236);
    pal.border = gray(44, 222);
    pal.borderStrong = gray(72, 194);
    pal.text = gray(248, 12);
    pal.muted = gray(192, 64);
    pal.faint = gray(158, 94);
    pal.disabled = gray(127, 117);
    pal.knob = gray(252, 255);
    pal.trackOff = gray(60, 157);
    pal.ok = pal.text;
    pal.warn = pal.text;
    pal.bad = pal.text;
    accentColor = pal.text;
}

const wchar_t *draw_batteryinfo_bi::themeName(int index)
{
    return index == THEME_LIGHT ? i18n_bi::tr("theme.light", L"Light") :
                                  i18n_bi::tr("theme.dark", L"Dark");
}

void draw_batteryinfo_bi::clearBackground(canvas_bi *target)
{
    target->clear(pal.bg);
}

ink_bi draw_batteryinfo_bi::accentText() const
{
    return pal.text;
}

ink_bi draw_batteryinfo_bi::tint(const ink_bi &c, float alpha) const
{
    ink_bi out = c;
    out.a = alpha;
    return out;
}

void draw_batteryinfo_bi::beginFrame(canvas_bi *target)
{
    rt = target;

    size_bi size = target->size();
    viewWidth = size.width;
    viewHeight = size.height;
    headerHeight = sidebar() ? 78 : 106;
    hits.clear();
    footerActive = false;
}

float draw_batteryinfo_bi::contentLeft() const
{
    float available = viewWidth - sidebar();
    return sidebar() + (std::max)(sidebar() ? 32.f : PAD, (available - CONTENT_MAX) / 2);
}

float draw_batteryinfo_bi::contentRight() const
{
    return viewWidth - (contentLeft() - sidebar());
}

void draw_batteryinfo_bi::fillR(float l, float t, float r, float b, const ink_bi &c)
{
    rt->fill({l, t, r, b}, 0, c);
}

void draw_batteryinfo_bi::fillRR(float l, float t, float r, float b, float radius, const ink_bi &c)
{
    rt->fill({l, t, r, b}, radius, c);
}

void draw_batteryinfo_bi::strokeRR(float l, float t, float r, float b, float radius,
                                  const ink_bi &c, float width)
{
    rt->fill({l, t, r, b}, radius, c, width);
}

void draw_batteryinfo_bi::fillEl(float cx, float cy, float radius, const ink_bi &c)
{
    rt->fill({cx - radius, cy - radius, cx + radius, cy + radius}, radius, c);
}

void draw_batteryinfo_bi::line(float x1, float y1, float x2, float y2, const ink_bi &c, float width)
{
    rt->line(x1, y1, x2, y2, width, c);
}

void draw_batteryinfo_bi::txt(font_bi f, float l, float t, float r, float b, const ink_bi &c,
                              const std::wstring &s, align_bi align, bool clip)
{
    rt->text({l, t, r, b}, s, f, c, align, clip);
}

void draw_batteryinfo_bi::bar(float l, float t, float w, float h, float fraction,
                              const ink_bi &c)
{
    float radius = 1;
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

void draw_batteryinfo_bi::eyebrow(typography_bi *type, float x, float y, const std::wstring &s)
{
    txt(type->micro, x, y, x + 400.0f, y + 13.0f, pal.faint, s);
}

void draw_batteryinfo_bi::statCell(typography_bi *type, float x, float y, float w,
                                   const std::wstring &label, const std::wstring &value,
                                   bool missing)
{
    txt(type->micro, x, y, x + w, y + 13.0f, pal.faint, label);
    txt(type->strong, x, y + 17.0f, x + w, y + 36.0f,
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
    fillEl(knobX, y + TOGGLE_H * 0.5f, KNOB_R, dimmed ? pal.disabled : on ? pal.bg : pal.knob);
}

void draw_batteryinfo_bi::chip(typography_bi *type, float x, float y, float w,
                               const std::wstring &label, bool on, bool dimmed)
{
    if (dimmed)
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.inset);
        strokeRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.border, 1.0f);
        txt(type->micro, x, y, x + w, y + CHIP_H, pal.disabled, label,
            align_bi::center);
    }
    else if (on)
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, accentColor);
        txt(type->micro, x, y, x + w, y + CHIP_H, pal.bg, label,
            align_bi::center);
    }
    else
    {
        fillRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.inset);
        strokeRR(x, y, x + w, y + CHIP_H, CHIP_R, pal.border, 1.0f);
        txt(type->micro, x, y, x + w, y + CHIP_H, pal.faint, label,
            align_bi::center);
    }
}

void draw_batteryinfo_bi::button(typography_bi *type, float x, float y, float w,
                                 const std::wstring &label, bool primary, bool hot)
{
    if (primary)
    {
        fillRR(x, y, x + w, y + BTN_H, BTN_R, accentColor);
        txt(type->small, x, y, x + w, y + BTN_H, pal.bg, label,
            align_bi::center);

        if (hot)
            hoverRing(x, y, x + w, y + BTN_H, BTN_R);
    }
    else
    {
        if (hot)
            hoverFill(x, y, x + w, y + BTN_H, BTN_R);

        strokeRR(x, y, x + w, y + BTN_H, BTN_R, hot ? pal.faint : pal.border, 1.0f);
        txt(type->small, x, y, x + w, y + BTN_H, pal.text, label,
            align_bi::center);
    }
}

void draw_batteryinfo_bi::logoMark(float x, float y, float size)
{
    rt->mark(x, y, size, pal.text);
}

void draw_batteryinfo_bi::hoverRing(float l, float t, float r, float b, float radius)
{
    strokeRR(l - 2.0f, t - 2.0f, r + 2.0f, b + 2.0f, radius + 2.0f, accentText(), 1.5f);
}

void draw_batteryinfo_bi::hoverFill(float l, float t, float r, float b, float radius)
{
    fillRR(l, t, r, b, radius, tint(pal.text, nightMode ? 0.07f : 0.045f));
}

void draw_batteryinfo_bi::pushHit(const rect_bi &rect, int kind, int index, bool *state)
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
    if (tab == SETTINGS)
    {
        editorPage = EDIT_LAYOUT;
        expandedMetric = -1;
        tabScroll[SETTINGS] = 0;
        if (selectedTab == SETTINGS)
            scrollOffsetY = 0;
    }
    if (tab == selectedTab)
        return;

    tabScroll[selectedTab] = scrollOffsetY;
    selectedTab = tab;
    scrollOffsetY = tabScroll[tab];
    contentHeight = 0.0f;
}

bool draw_batteryinfo_bi::backToOverlay()
{
    if (selectedTab != SETTINGS || editorPage == EDIT_LAYOUT)
        return false;
    setTab(SETTINGS);
    return true;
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

        if (h.kind != HIT_TAB && h.index != MASTER_TOGGLE_INDEX &&
            (cursorPos.y < headerHeight || (footerActive && cursorPos.y >= viewHeight - FOOTER_H)))
            continue;

        if (inRect(h.rect, cursorPos))
            return &h;
    }
    return nullptr;
}

bool draw_batteryinfo_bi::beginMetricDrag(POINT pt)
{
    auto hit = findHit(pt);
    if (!hit || hit->kind != HIT_DRAG) return false;
    dragMetric = dropMetric = hit->index;
    return true;
}

void draw_batteryinfo_bi::updateMetricDrag(POINT pt)
{
    auto hit = findHit(pt);
    dropMetric = hit && (hit->kind == HIT_DRAG || hit->kind == HIT_COLOR) ? hit->index : -1;
    if (pt.y < headerHeight + 18) scrollBy(-22);
    else if (pt.y > viewHeight - 24) scrollBy(22);
}

bool draw_batteryinfo_bi::endMetricDrag(overlay_bi *ov)
{
    bool changed = false;
    if (ov && dropMetric >= 0 && dragMetric != dropMetric)
    {
        auto order = ov->hud.orderedIds();
        changed = editor_bi::move(order, dragMetric, dropMetric);
        if (changed) ov->hud.metricOrder = std::move(order);
    }
    dropMetric = dragMetric = -1;
    return changed;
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

    float page = (viewHeight - headerHeight) * 0.85f;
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
    if (selectedTab != APPEARANCE || cursorPos.y < headerHeight)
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

void draw_batteryinfo_bi::drawFooter(typography_bi *type, const std::wstring &text)
{
    float top = viewHeight - FOOTER_H;

    fillR(0.0f, top, viewWidth, viewHeight, pal.bg);
    line(0.0f, top, viewWidth, top, pal.border, 1.0f);

    txt(type->micro, contentLeft(), top, contentRight(), viewHeight, pal.faint, text,
        align_bi::center);

    footerActive = true;
}

void draw_batteryinfo_bi::drawScrollbar()
{
    scrollActive = contentHeight > viewHeight;

    if (!scrollActive)
    {
        scrollThumbRect = rect_bi(0.0f, 0.0f, 0.0f, 0.0f);
        return;
    }

    scrollTrackTop = headerHeight + 4.0f;
    scrollTrackHeight = viewHeight - scrollTrackTop - 4.0f -
                        (footerActive ? FOOTER_H : 0.0f);

    float visible = (viewHeight - headerHeight) / (contentHeight - headerHeight);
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

    scrollThumbRect = rect_bi(x, barY, x + width, barY + scrollThumbHeight);

    fillRR(x + width * 0.5f - 1.5f, scrollTrackTop, x + width * 0.5f + 1.5f,
           scrollTrackTop + scrollTrackHeight, 1.5f, pal.inset);

    fillRR(x, barY, x + width, barY + scrollThumbHeight, width * 0.5f,
           scrollDragging ? accentText() : pal.disabled);
}

float draw_batteryinfo_bi::sidebar() const
{
    return viewWidth >= 780 ? 186.0f : 0.0f;
}

void draw_batteryinfo_bi::navIcon(int page, float x, float y, ink_bi ink)
{
    auto segment = [&](float a, float b, float c, float d) {
        line(x + a, y + b, x + c, y + d, ink, 1.5f);
    };
    if (page == BATTERY_INFO)
    {
        for (int i = 0; i < 4; ++i)
        {
            float l = x + (i % 2) * 10, t = y + (i / 2) * 10;
            strokeRR(l, t, l + 7, t + 7, 2, ink, 1.5f);
        }
    }
    else if (page == SETTINGS)
    {
        strokeRR(x, y + 1, x + 18, y + 14, 3, ink, 1.5f);
        segment(6, 17, 12, 17);
        segment(4, 9, 7, 6);
        segment(7, 6, 10, 9);
        segment(10, 9, 14, 5);
    }
    else if (page == CAPTURE)
    {
        strokeRR(x, y, x + 18, y + 18, 9, ink, 1.5f);
        fillEl(x + 9, y + 9, 3, ink);
    }
    else if (page == APPEARANCE)
    {
        for (int i = 0; i < 3; ++i)
        {
            float cy = 3 + 6 * i;
            segment(0, cy, 18, cy);
            fillEl(x + (i == 1 ? 13 : 5), y + cy, 2.5f, ink);
        }
    }
    else
    {
        strokeRR(x, y, x + 18, y + 18, 9, ink, 1.5f);
        fillEl(x + 9, y + 5, 1.2f, ink);
        segment(9, 8, 9, 13);
    }
}

void draw_batteryinfo_bi::drawTabBar(canvas_bi *target, typography_bi *type, overlay_bi *ov)
{
    rt = target;
    const wchar_t *labels[TAB_COUNT] = {
        i18n_bi::tr("tab.battery", L"Overview"),
        i18n_bi::tr("tab.settings", L"Overlay"),
        i18n_bi::tr("tab.capture", L"Recordings"),
        i18n_bi::tr("tab.appearance", L"Settings"),
        i18n_bi::tr("tab.about", L"About")};
    float L = contentLeft(), R = contentRight();
    fillR(0, 0, viewWidth, headerHeight, pal.bg);
    if (sidebar())
    {
        float w = sidebar();
        fillR(0, 0, w, viewHeight, pal.surface);
        line(w, 0, w, viewHeight, pal.border, 1);
        logoMark(21, 22, 34);
        txt(type->header, 64, 17, w - 12, 61, pal.text, L"Kestrel");
        for (int i = 0; i < TAB_COUNT; ++i)
        {
            float y = i == ABOUT_ME ? viewHeight - 68 : 96 + i * 49;
            bool selected = i == selectedTab;
            if (selected || isHovered(HIT_TAB, i))
                fillRR(12, y, w - 12, y + 42, 7, selected ? pal.text : pal.inset);
            auto fg = selected ? pal.bg : pal.muted;
            navIcon(i, 26, y + 12, fg);
            txt(selected ? type->strong : type->value, 56, y, w - 16, y + 42, fg, labels[i]);
            pushHit({12, y, w - 12, y + 42}, HIT_TAB, i, nullptr);
        }
    }
    else
    {
        logoMark(18, 9, 28);
        float x = 54;
        float step = (R - x) / (float)TAB_COUNT;
        for (int i = 0; i < TAB_COUNT; ++i)
        {
            bool on = i == selectedTab;
            if (on || isHovered(HIT_TAB, i))
                fillRR(x, 8, x + step, 39, 5, on ? pal.text : pal.inset);
            txt(type->small, x + 3, 8, x + step - 3, 39, on ? pal.bg : pal.muted, labels[i], align_bi::center);
            pushHit({x, 6, x + step, 42}, HIT_TAB, i, nullptr);
            x += step;
        }
    }
    float y = sidebar() ? 39 : 76;
    txt(type->title, L, y - 21, R - 200, y + 21, pal.text, labels[selectedTab]);
    if (ov)
    {
        txt(type->small, R - 206, y - 16, R - TOGGLE_W - 12, y + 16, pal.muted,
            i18n_bi::tr("settings.show_overlay", L"Show overlay"), align_bi::right);
        toggle(R - TOGGLE_W, y - TOGGLE_H / 2, ov->show_on_screen_display, false);
        pushHit({R - 180, y - 19, R, y + 19}, HIT_TOGGLE, MASTER_TOGGLE_INDEX, &ov->show_on_screen_display);
    }
    line(L, headerHeight - 1, R, headerHeight - 1, pal.border, 1);
}

void draw_batteryinfo_bi::sampleOverview(const resource_usage_bi &ru)
{
    ULONGLONG now = GetTickCount64();
    for (auto &series : overview)
        series.advance(now, 1000);
    if (!ru.cpuInfo.UsagePercent.empty())
        overview[0].push(ru.cpuInfo.UsageValue);
    if (!ru.gpuInfo.gpuLoad.empty() && !ru.gpuInfo.gpuName.empty())
        overview[1].push(ru.gpuInfo.gpuLoadValue);
    if (!ru.ramInfo.dwMemoryLoad.empty())
        overview[2].push(ru.ramInfo.loadValue);
}

float draw_batteryinfo_bi::drawOverview(typography_bi *type, float L, float R, float y)
{
    const wchar_t *names[] = {L"CPU", L"GPU", L"RAM"};
    float width = (R - L - 24) / 3;
    for (int i = 0; i < 3; ++i)
    {
        const auto &series = overview[i];
        float x = L + i * (width + 12);
        card(x, y, x + width, y + 142);
        float a = x + 18, b = x + width - 18;
        txt(type->strong, a, y + 15, b, y + 35, pal.muted, names[i]);
        bool available = series.size() && series.position(series.size() - 1) > 0.98f;
        txt(type->display, a, y + 37, b, y + 82, pal.text,
            available ? wfmt(L"%.0f%%", series.current()) : L"—");
        line(a, y + 121, b, y + 121, pal.border, 1);
        float lastX = 0, lastY = 0;
        for (size_t j = 0; j < series.size(); ++j)
        {
            float sx = a + series.position(j) * (b - a);
            float sy = y + 121 - 34 * (float)std::clamp(series.at(j) / 100.0, 0.0, 1.0);
            if (series.connected(j))
                line(lastX, lastY, sx, sy, pal.muted, 1.6f);
            if (j + 1 == series.size() && available)
                fillEl(sx, sy, 2.5f, pal.text);
            lastX = sx;
            lastY = sy;
        }
    }

    y += 164;
    const wchar_t *actions[] = {
        i18n_bi::tr("home.layout", L"Customize overlay"),
        i18n_bi::tr("home.runs", L"Record or compare runs")};
    const wchar_t *descriptions[] = {
        i18n_bi::tr("home.layout_hint", L"Choose a preset and preview its metrics"),
        i18n_bi::tr("home.runs_hint", L"Review FPS, frame times and energy use")};
    for (int i = 0; i < 2; ++i)
    {
        float top = y + 76 * i;
        if (isHovered(HIT_SHORTCUT, i))
            fillRR(L, top, R, top + 74, CARD_R, pal.surface);
        navIcon(i + 1, L + 12, top + 28, pal.text);
        txt(type->strong, L + 48, top + 15, R - 44, top + 35, pal.text, actions[i]);
        txt(type->small, L + 48, top + 38, R - 44, top + 58, pal.faint, descriptions[i]);
        line(R - 23, top + 32, R - 18, top + 37, pal.muted, 1.5f);
        line(R - 18, top + 37, R - 23, top + 42, pal.muted, 1.5f);
        line(L, top + 75, R, top + 75, pal.border, 1);
        pushHit({L, top, R, top + 74}, HIT_SHORTCUT, i, nullptr);
    }
    return y + 176;
}

void draw_batteryinfo_bi::drawBatteryTab(canvas_bi *target, typography_bi *type,
                                         batteryinfo_bi *bi)
{
    beginFrame(target);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float IW = IR - IX;
    float shift = -scrollOffsetY;
    float start = drawOverview(type, L, R, headerHeight + PAD + shift);
    if (!bi || !bi->present)
    {
        txt(type->strong, L, start, R, start + 26, pal.text,
            i18n_bi::tr("home.shortcuts", L"Keyboard shortcuts"));
        const wchar_t *actions[] = {i18n_bi::tr("home.toggle", L"Show or hide overlay"),
            i18n_bi::tr("home.record", L"Start or stop recording"), i18n_bi::tr("home.preset", L"Switch presets")};
        const wchar_t *keys[] = {L"Ctrl + Alt + H", L"Ctrl + Alt + B", L"Ctrl + Alt + 1 / 2 / 3"};
        for (int i = 0; i < 3; ++i)
        {
            float top = start + 41 + i * 40;
            txt(type->value, L, top, R - 180, top + 29, pal.muted, actions[i]);
            txt(type->mono, R - 180, top, R, top + 29, pal.text, keys[i], align_bi::right);
        }
        txt(type->small, L, start + 184, R, start + 209, pal.faint,
            i18n_bi::tr("batt.none", L"No battery detected"));
        contentHeight = start + 209 + scrollOffsetY + PAD;
        clampScroll();
        drawScrollbar();
        return;
    }

    bool charging = bi->info_1s.charging;
    bool discharging = bi->info_1s.discharging;

    const ink_bi &stateColor = charging ? pal.ok : (discharging ? pal.warn : pal.muted);
    std::wstring stateText = charging ? i18n_bi::tr("batt.charging", L"Charging")
                                      : (discharging ? i18n_bi::tr("batt.discharging", L"Discharging")
                                                     : i18n_bi::tr("batt.idle", L"Idle"));

    float y = start;

    card(L, y, R, y + 136.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("batt.charge", L"CHARGE"));

    if (bi->info_1s.chargeValid)
    {
        std::wstring whole = wfmt(L"%.0f", bi->info_1s.chargePercent);
        txt(type->display, IX, y + 31.0f, IX + 120.0f, y + 73.0f, pal.text, whole);

        float offset = rt->measure(whole, type->display) + 3;
        txt(type->header, IX + offset, y + 50.0f, IX + offset + 30.0f, y + 72.0f,
            pal.muted, L"%");
    }
    else
    {
        txt(type->display, IX, y + 31.0f, IX + 120.0f, y + 73.0f, pal.faint, L"\u2014");
    }

    float pillW = 100.0f;
    fillRR(IR - pillW, y + 18.0f, IR, y + 42.0f, 12.0f, tint(stateColor, 0.16f));
    txt(type->label, IR - pillW, y + 18.0f, IR, y + 42.0f, stateColor, stateText,
        align_bi::center);

    if (bi->info_1s.rateValid)
    {
        txt(type->header, IR - 200.0f, y + 47.0f, IR, y + 73.0f, pal.text,
            wfmt(L"%.1f W", bi->info_1s.rateW), align_bi::right);
    }
    else
    {
        txt(type->header, IR - 200.0f, y + 47.0f, IR, y + 73.0f, pal.faint, L"\u2014",
            align_bi::right);
    }

    float fraction = bi->info_1s.chargeValid ? (float)(bi->info_1s.chargePercent / 100.0) : 0.0f;
    int segments = (int)(IW / 10);
    float step = IW / segments;
    for (int i = 0; i < segments; ++i)
        fillR(IX + i * step, y + 87, IX + (i + 1) * step - 2, y + 101,
              i < (int)std::round(segments * fraction) ? pal.text : pal.border);

    if (bi->info_1s.remainingValid && bi->info_static.capacityValid)
    {
        txt(type->label, IX, y + 109.0f, IX + 260.0f, y + 124.0f, pal.muted,
            wfmt(L"%.1f Wh of %.1f Wh", bi->info_1s.remainingWh, bi->info_static.fullChargedWh));
    }

    int left = discharging ? bi->info_10s.minutesToEmpty : bi->info_10s.minutesToFull;
    if (left >= 0)
    {
        txt(type->label, IR - 220.0f, y + 109.0f, IR, y + 124.0f, pal.muted,
            wfmt(discharging ? i18n_bi::trf("batt.time_left", L"%ls left")
                             : i18n_bi::trf("batt.time_to_full", L"%ls to full"),
                 minutesText(left).c_str()),
            align_bi::right);
    }

    y += 136.0f + CARD_GAP;

    card(L, y, R, y + 108.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("batt.health", L"HEALTH"));

    if (bi->info_static.wearValid)
    {
        double health = 100.0 - bi->info_static.wearPercent;

        const ink_bi &wearColor = (bi->info_static.wearPercent < 15.0)
                                            ? pal.ok
                                            : (bi->info_static.wearPercent < 30.0 ? pal.warn : pal.bad);

        txt(type->header, IX, y + 32.0f, IX + 70.0f, y + 56.0f, pal.text,
            wfmt(L"%.0f%%", health));
        txt(type->small, IX + 52.0f, y + 37.0f, IX + 260.0f, y + 55.0f, pal.muted,
            i18n_bi::tr("batt.of_design", L"of design capacity"));
        txt(type->label, IR - 160.0f, y + 37.0f, IR, y + 55.0f, wearColor,
            wfmt(i18n_bi::trf("batt.wear", L"%.0f%% wear"), bi->info_static.wearPercent),
            align_bi::right);

        bar(IX, y + 67.0f, IW, 8.0f, (float)(health / 100.0), wearColor);
    }
    else
    {
        txt(type->small, IX, y + 40.0f, IR, y + 58.0f, pal.faint,
            i18n_bi::tr("batt.no_design", L"This battery does not report a design capacity."));
    }

    if (bi->info_static.cycleCountValid)
    {
        txt(type->label, IX, y + 85.0f, IX + 200.0f, y + 100.0f, pal.muted,
            wfmt(i18n_bi::trf("batt.cycles", L"%d cycles"), bi->info_static.cycleCount));
    }
    else
    {
        txt(type->label, IX, y + 85.0f, IX + 200.0f, y + 100.0f, pal.faint,
            i18n_bi::tr("batt.cycles_unavailable", L"cycle count unavailable"));
    }

    if (bi->info_static.capacityValid)
    {
        txt(type->label, IR - 280.0f, y + 85.0f, IR, y + 100.0f, pal.muted,
            wfmt(i18n_bi::trf("batt.design_full", L"%.1f Wh design \u00B7 %.1f Wh full"),
                 bi->info_static.designedWh, bi->info_static.fullChargedWh),
            align_bi::right);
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
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("batt.details", L"DETAILS"));

    for (int i = 0; i < detailCount; ++i)
    {
        float cx = IX + (float)(i % cols) * (colW + gap);
        float cy = y + 41.0f + (float)(i / cols) * 48.0f;

        statCell(type, cx, cy, colW, details[i].label, details[i].value, details[i].missing);
    }

    y += detailH + CARD_GAP;

    card(L, y, R, y + 124.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("batt.alerts", L"ALERTS"));

    bool alerts = bi->info_static.alertsValid;

    txt(type->value, IX, y + 41.0f, IX + 240.0f, y + 61.0f, pal.text,
        i18n_bi::tr("batt.low", L"Low battery"));
    txt(type->small, IR - 160.0f, y + 41.0f, IR, y + 61.0f,
        alerts ? pal.muted : pal.faint,
        alerts ? wfmt(L"%.1f Wh", bi->info_static.alert1Wh) : i18n_bi::tr("batt.not_set", L"Not set"),
        align_bi::right);

    line(IX, y + 72.0f, IR, y + 72.0f, pal.border, 1.0f);

    txt(type->value, IX, y + 83.0f, IX + 240.0f, y + 103.0f, pal.text,
        i18n_bi::tr("batt.critical", L"Critical battery"));
    txt(type->small, IR - 160.0f, y + 83.0f, IR, y + 103.0f,
        alerts ? pal.muted : pal.faint,
        alerts ? wfmt(L"%.1f Wh", bi->info_static.alert2Wh) : i18n_bi::tr("batt.not_set", L"Not set"),
        align_bi::right);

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
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("batt.battery", L"BATTERY"));

    for (int i = 0; i < identityCount; ++i)
    {
        float cx = IX + (float)(i % idCols) * (idColW + gap);
        float cy = y + 41.0f + (float)(i / idCols) * 48.0f;

        statCell(type, cx, cy, idColW, identity[i].label, identity[i].value, identity[i].missing);
    }

    y += identityH + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(type, i18n_bi::tr("batt.footer",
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

    if (preset == 4) // Esports
    {
        ov->hud.showDisplay = ov->hud.showChargerDeficit = false;
        ov->hud.showLows = true;
        ov->hud.metrics[HUD_M_FPS].show = true;
        ov->hud.metrics[HUD_M_PRE].show = ov->hud.metrics[HUD_M_PRE].graphed = true;
    }
    else if (preset == 5) // Laptop
    {
        ov->hud.showDisplay = false;
        bi->info_1s.ChargeLevel_ = bi->info_10s.TimeRemaining_ = true;
        bi->info_1s.Rate_ = true;
        ov->hud.metrics[HUD_M_BATTERYD].show = ov->hud.metrics[HUD_M_BATTERYD].graphed = true;
        ru->cpuInfo.show_packagePower = true;
        ov->hud.metrics[HUD_M_FPS].show = true;
    }
    else if (preset == 6) // Benchmark
    {
        ov->hud.showLows = ov->hud.showBottleneck = ov->hud.showEfficiency = true;
        for (int i : {HUD_M_FPS, HUD_M_PRE, HUD_M_GPUMS})
            ov->hud.metrics[i].show = ov->hud.metrics[i].graphed = true;
        ru->cpuInfo.show_UsagePercent = ru->cpuInfo.show_cpuTemp = ru->cpuInfo.show_packagePower = true;
        ru->gpuInfo.show_gpuLoad = ru->gpuInfo.show_gpuTemp = ru->gpuInfo.show_gpuPower = true;
        ru->gpuInfo.show_vram = ru->ramInfo.show_dwMemoryLoad = true;
        for (int i : {HUD_M_CPU, HUD_M_GPU, HUD_M_CPUW, HUD_M_GPUW})
            ov->hud.metrics[i].graphed = true;
    }
    else if (preset == 7) // Streamer
    {
        ov->hud.showDisplay = ov->hud.showChargerDeficit = false;
        ov->hud.showNetwork = true;
        ov->hud.metrics[HUD_M_FPS].show = true;
        ru->cpuInfo.show_UsagePercent = ru->gpuInfo.show_gpuLoad = true;
        for (auto &metric : ov->hud.metrics)
            metric.showRange = false;
    }
    else if (preset == 3)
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

    editor_bi::preset layout;
    snapshotRows(ov, ru, bi, layout.flags);
    layout.appearance = ov->style();
    layout.order = ov->hud.metricOrder;
    return layout.encode();
}

bool draw_batteryinfo_bi::applyLayout(const std::string &s, overlay_bi *ov,
                                      resource_usage_bi *ru, batteryinfo_bi *bi)
{
    if (!ov || !ru || !bi) return false;
    std::vector<bool> expected;
    snapshotRows(ov, ru, bi, expected);
    editor_bi::preset layout;
    if (!layout.parse(s, (int)expected.size())) return false;
    restoreRows(ov, ru, bi, layout.flags);
    if (layout.extended)
    {
        ov->setStyle(layout.appearance);
        ov->hud.metricOrder = std::move(layout.order);
    }
    settingsDirty = true;
    return true;
}

int draw_batteryinfo_bi::detectPreset(overlay_bi *ov, resource_usage_bi *ru,
                                      batteryinfo_bi *bi)
{
    if (!ov || !ru || !bi)
        return -1;

    std::vector<bool> original;
    snapshotRows(ov, ru, bi, original);

    int found = -1;

    for (int p = 0; p < 8; ++p)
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

size_bi draw_batteryinfo_bi::measureOverlayPanel(overlay_bi *ov) const
{
    const hud_layout_bi &lay = ov->layout;

    std::vector<hud_element_bi> &elements = panelScratch;
    ov->hud.buildLayoutInto(elements);

    if (elements.empty())
        return size_bi(200.0f, 40.0f);

    float height = ov->measureLayout(elements) + lay.padBottom;

    return size_bi(lay.panelWidthFor(ov->hud.columnsFor(elements)), height);
}

void draw_batteryinfo_bi::drawOverlayPreview(typography_bi *type, overlay_bi *ov,
                                             resource_usage_bi *ru,
                                             float l, float t, float r, float b)
{
    (void)ru;

    const hud_layout_bi &lay = ov->layout;
    const hud_theme_bi &th = ov->theme;
    const auto &elements = panelScratch;

    if (elements.empty())
    {
        fillRR(l, t, l + 200.0f, t + 40.0f, lay.cornerRadius, th.panel);
        txt(type->label, l + 12.0f, t, l + 200.0f, t + 40.0f,
            ink_bi(0x8C8C8C), i18n_bi::tr("preview.nothing", L"Nothing enabled"));
        return;
    }

    int columns = ov->hud.columnsFor(elements);

    size_bi panel = size_bi(lay.panelWidthFor(columns), ov->measureLayout(elements) + lay.padBottom);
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

    auto preview = rt->view({l, t, r, b}, scale);
    ov->paintPanel(preview, elements);
}

void draw_batteryinfo_bi::drawSettingsTab(canvas_bi *target, typography_bi *type,
                                          overlay_bi *ov, resource_usage_bi *ru,
                                          batteryinfo_bi *bi)
{
    beginFrame(target);

    const wchar_t *GROUP_NAMES[] = {
        i18n_bi::tr("group.overlay", L"Overlay"),
        i18n_bi::tr("group.frame", L"Frame timing"),
        i18n_bi::tr("group.gpu", L"GPU"),
        i18n_bi::tr("group.cpu", L"CPU"),
        i18n_bi::tr("group.battery", L"Battery"),
        i18n_bi::tr("group.memory", L"Memory")};

    const wchar_t *GROUP_DESC[] = {
        i18n_bi::tr("group.overlay.desc", L"What the panel shows besides metrics."),
        i18n_bi::tr("group.frame.desc", L"Frame rate and estimated GPU time."),
        i18n_bi::tr("group.gpu.desc", L"Adapter load and identity."),
        i18n_bi::tr("group.cpu.desc", L"Processor load, package power and identity."),
        i18n_bi::tr("group.battery.desc", L"Battery readings mirrored into the overlay."),
        i18n_bi::tr("group.memory.desc", L"Physical, commit and virtual memory.")};

    const wchar_t *PRESET_NAMES[] = {
        i18n_bi::tr("preset.minimal", L"Minimal"),
        i18n_bi::tr("preset.gaming", L"Gaming"),
        i18n_bi::tr("preset.everything", L"Everything"),
        i18n_bi::tr("preset.fps", L"FPS only"),
        i18n_bi::tr("preset.esports", L"Esports"),
        i18n_bi::tr("preset.laptop", L"Laptop"),
        i18n_bi::tr("preset.benchmark", L"Benchmark"),
        i18n_bi::tr("preset.streamer", L"Streamer")};
    float L = contentLeft();
    float R = contentRight();
    float y = headerHeight + PAD - scrollOffsetY;
    bool frameOk = ov->hud.metrics[HUD_M_FPS].available;

    auto finish = [&](float bottom) {
        contentHeight = bottom + scrollOffsetY + PAD;
        clampScroll();
        drawScrollbar();
    };
    auto link = [&](const std::wstring &title, int page) {
        bool hot = isHovered(HIT_EDITOR, page);
        if (hot)
            fillRR(L, y, R, y + 56, 6, pal.surface);
        txt(type->strong, L + 10, y, R - 46, y + 56, pal.text, title);
        line(R - 24, y + 23, R - 19, y + 28, pal.muted, 1.5f);
        line(R - 19, y + 28, R - 24, y + 33, pal.muted, 1.5f);
        pushHit({L, y, R, y + 56}, HIT_EDITOR, page, nullptr);
        y += 57;
        line(L, y, R, y, pal.border, 1);
    };
    const wchar_t *metrics = i18n_bi::tr("editor.metrics", L"Choose metrics");
    const wchar_t *styleTitle = i18n_bi::tr("editor.style", L"Style and order");
    const wchar_t *slots = i18n_bi::tr("settings.my_presets", L"My presets");

    if (editorPage != EDIT_LAYOUT)
    {
        button(type, L, y, 98, i18n_bi::tr("editor.back", L"‹   Back"), false, isHovered(HIT_EDITOR, EDIT_LAYOUT));
        pushHit({L, y, L + 98, y + BTN_H}, HIT_EDITOR, EDIT_LAYOUT, nullptr);
        const wchar_t *title = editorPage == EDIT_METRICS ? metrics : editorPage == EDIT_SLOTS ? slots
                              : editorPage == EDIT_STYLE ? styleTitle : i18n_bi::tr("preview.title", L"Overlay preview");
        txt(type->strong, L + 116, y, R, y + BTN_H, pal.text, title);
        y += 54;
    }
    if (editorPage == EDIT_SLOTS)
    {
        std::string current = captureLayout(ov, ru, bi);
        txt(type->small, L, y, R, y + 22, pal.muted,
            i18n_bi::tr("settings.preset_hint", L"Save your current overlay here or apply a saved layout."));
        y += 34;
        for (int i = 0; i < 3; ++i)
        {
            card(L, y, R, y + 68);
            bool filled = !userPreset[i].empty();
            std::wstring title = std::wstring(i18n_bi::tr("settings.preset", L"Preset")) + L" " + std::to_wstring(i + 1);
            if (!filled)
                title += L"   ·   " + std::wstring(i18n_bi::tr("editor.empty", L"Empty"));
            txt(type->strong, L + 16, y, R - 270, y + 68, pal.text, title);
            if (filled)
            {
                button(type, R - 250, y + 18, 112, i18n_bi::tr("editor.apply", L"Apply"),
                       current == userPreset[i], isHovered(HIT_USERPRESET_APPLY, i));
                pushHit({R - 250, y + 18, R - 138, y + 50}, HIT_USERPRESET_APPLY, i, nullptr);
            }
            button(type, R - 128, y + 18, 112,
                   filled ? i18n_bi::tr("editor.replace", L"Replace") : i18n_bi::tr("editor.save", L"Save"),
                   !filled, isHovered(HIT_USERPRESET_SAVE, i));
            pushHit({R - 128, y + 18, R - 16, y + 50}, HIT_USERPRESET_SAVE, i, nullptr);
            y += 80;
        }
        float half = (R - L - 12) / 2;
        for (int i = 0; i < 2; ++i)
        {
            float x = L + i * (half + 12);
            int action = i ? ACT_EXPORT : ACT_IMPORT;
            button(type, x, y, half, i ? i18n_bi::tr("editor.export", L"Export current preset") :
                   i18n_bi::tr("editor.import", L"Import preset"), false, isHovered(HIT_ACTION, action));
            pushHit({x, y, x + half, y + BTN_H}, HIT_ACTION, action, nullptr);
        }
        finish(y + BTN_H);
        return;
    }

    if (editorPage == EDIT_LAYOUT)
    {
        std::wstring scope = editingProfile.empty() ? i18n_bi::tr("profile.global", L"Global settings") : widen(editingProfile);
        std::wstring editing = std::wstring(i18n_bi::tr("profile.current", L"Editing")) + L"    " + scope;
        if (!targetExe.empty() && targetExe != editingProfile)
            editing += L"    ·    " + std::wstring(i18n_bi::tr("profile.game", L"Game")) + L"    " + widen(targetExe);
        txt(type->value, L, y, R - 145, y + BTN_H, pal.muted, editing, align_bi::left, true);
        button(type, R - 132, y, 132, std::wstring(i18n_bi::tr("profile.choose", L"Profiles")) + L"   ▾",
               false, isHovered(HIT_ACTION, ACT_PROFILES));
        pushHit({R - 132, y, R, y + BTN_H}, HIT_ACTION, ACT_PROFILES, nullptr);
        y += 56;

        if (settingsDirty)
        {
            cachedPreset = detectPreset(ov, ru, bi);
            settingsDirty = false;
        }
        float segment = (R - L - 12) / 4;
        fillRR(L, y, R, y + 90, 8, pal.inset);
        for (int pos = 0; pos < 8; ++pos)
        {
            if (pos == 4) y += 44;
            int i = pos < 4 ? (pos + 3) % 4 : pos;
            float x = L + 6 + (pos % 4) * segment;
            bool on = cachedPreset == i;
            if (on || isHovered(HIT_PRESET, i))
                fillRR(x, y + 5, x + segment, y + 41, 5, on ? pal.text : pal.border);
            txt(type->value, x + 2, y, x + segment - 2, y + 46, on ? pal.bg : pal.muted,
                PRESET_NAMES[i], align_bi::center);
            pushHit({x, y + 3, x + segment, y + 43}, HIT_PRESET, i, nullptr);
        }
        y += 64;
    }

    if (editorPage == EDIT_STYLE)
    {
        const auto &appearance = ov->style();
        auto stepper = [&](int kind, const wchar_t *label, std::wstring value) {
            txt(type->value, L, y, R - 168, y + BTN_H, pal.text, label, align_bi::left, true);
            txt(type->strong, R - 118, y, R - 42, y + BTN_H, pal.text, value, align_bi::center);
            for (int dir : {-1, 1})
            {
                float x = dir < 0 ? R - 160 : R - 36;
                button(type, x, y, 36, dir < 0 ? L"−" : L"+", false, isHovered(kind, dir));
                pushHit({x, y, x + 36, y + BTN_H}, kind, dir, nullptr);
            }
            y += BTN_H + 10;
        };
        stepper(HIT_FONT, i18n_bi::tr("editor.font", L"Font size"), std::to_wstring(appearance.font) + L"%");
        stepper(HIT_SPACING, i18n_bi::tr("editor.spacing", L"Row spacing"), std::to_wstring(appearance.spacing));
        float half = (R - L - 12) / 2;
        button(type, L, y, half, ov->editingPosition() ? i18n_bi::tr("compare.done", L"Done") :
               i18n_bi::tr("editor.move", L"Move overlay"), ov->editingPosition(), isHovered(HIT_ACTION, ACT_POSITION));
        pushHit({L, y, L + half, y + BTN_H}, HIT_ACTION, ACT_POSITION, nullptr);
        button(type, R - half, y, half, i18n_bi::tr("editor.reset", L"Reset style"),
               false, isHovered(HIT_RESETSTYLE, 0));
        pushHit({R - half, y, R, y + BTN_H}, HIT_RESETSTYLE, 0, nullptr);
        y += 44;
        if (ov->editingPosition())
        {
            txt(type->small, L, y, R, y + 24, pal.text,
                i18n_bi::tr("editor.grab", L"Drag the overlay on your desktop. Release to save."));
            y += 34;
        }
    }

    if (editorPage == EDIT_LAYOUT || editorPage == EDIT_PREVIEW || editorPage == EDIT_STYLE)
    {
        auto panel = measureOverlayPanel(ov);
        float widthFit = (std::min)(1.0f, (R - L - 44) / panel.width);
        float height = editorPage == EDIT_PREVIEW ? panel.height * widthFit + 56
                                                  : std::clamp(viewHeight - 550, 164.0f, 310.0f);
        card(L, y, R, y + height);
        float fit = (std::min)(widthFit, (height - 56) / panel.height);
        if (editorPage == EDIT_LAYOUT && fit < widthFit - 0.001f)
        {
            button(type, R - 126, y + 8, 112, i18n_bi::tr("preview.expand", L"Enlarge"),
                   false, isHovered(HIT_EDITOR, EDIT_PREVIEW));
            pushHit({L, y, R, y + height}, HIT_EDITOR, EDIT_PREVIEW, nullptr);
        }
        eyebrow(type, L + 18, y + 16, fit < 0.999f
            ? wfmt(i18n_bi::trf("preview.scaled", L"PREVIEW · %.0f%% OF ACTUAL SIZE"), fit * 100.0)
            : std::wstring(i18n_bi::tr("preview.actual", L"PREVIEW · ACTUAL SIZE")));
        for (float dotY = y + 44; dotY < y + height - 10; dotY += 14)
            for (float dotX = L + 18; dotX < R - 12; dotX += 14)
                fillR(dotX, dotY, dotX + 1, dotY + 1, pal.border);
        float x = (L + R - panel.width * fit) / 2;
        float top = y + 36 + (height - 42 - panel.height * fit) / 2;
        strokeRR(x - 1, top - 1, x + panel.width * fit + 1, top + panel.height * fit + 1, 6, pal.borderStrong, 1);
        drawOverlayPreview(type, ov, ru, x, top, x + panel.width * fit, top + panel.height * fit);
        if (editorPage == EDIT_PREVIEW)
        {
            finish(y + height);
            return;
        }
        y += height + 12;
        if (editorPage == EDIT_STYLE)
        {
            txt(type->small, L, y, R, y + 30, pal.muted,
                i18n_bi::tr("editor.drag", L"Drag rows to reorder. Click a swatch to change graph color."));
            y += 38;
            std::array<std::wstring, HUD_M_COUNT> names;
            for (int g = GROUP_OVERLAY; g < GROUP_BEHAVIOR; ++g)
            {
                buildGroupRows(g, ov, ru, bi, rowScratch);
                for (const auto &row : rowScratch)
                {
                    if (row.metricId < 0 || !row.show || !*row.show) continue;
                    int id = row.metricId;
                    names[id] = std::wstring(GROUP_NAMES[g]) + L"   ·   " + row.label;
                    if (id == HUD_M_NETDOWN)
                    {
                        names[HUD_M_NETUP] = names[id] + L"   UP";
                        names[id] += L"   DW";
                    }
                }
            }
            for (int id : ov->hud.orderedIds())
            {
                if (names[id].empty()) continue;
                auto &m = ov->hud.metrics[id];
                bool hot = isHovered(HIT_DRAG, id) || id == dragMetric;
                fillRR(L, y, R, y + 40, 5, hot ? pal.border : pal.inset);
                for (int bar : {16, 20, 24})
                    line(L + 14, y + bar, L + 26, y + bar, pal.muted, 1);
                txt(type->value, L + 40, y, R - 60, y + 40, pal.text, names[id], align_bi::left, true);
                if (m.graph != HUD_G_NONE)
                {
                    int rgb = ov->style().colors[id];
                    fillRR(R - 42, y + 10, R - 14, y + 30, 4, rgb < 0 ? ov->resolveColor(m.color) : ink_bi(rgb));
                    strokeRR(R - 42, y + 10, R - 14, y + 30, 4, pal.borderStrong, 1);
                    pushHit({R - 54, y, R, y + 40}, HIT_COLOR, id, nullptr);
                }
                pushHit({L, y, R, y + 44}, HIT_DRAG, id, nullptr);
                if (dropMetric == id)
                    strokeRR(L, y, R, y + 40, 5, pal.text, 1);
                y += 44;
            }
            button(type, L, y + 8, R - L, i18n_bi::tr("editor.reset_order", L"Reset metric order"),
                   false, isHovered(HIT_RESETORDER, 0));
            pushHit({L, y + 8, R, y + 8 + BTN_H}, HIT_RESETORDER, 0, nullptr);
            finish(y + 8 + BTN_H);
            return;
        }
        if (!ov->show_on_screen_display)
        {
            txt(type->small, L + 10, y, R, y + 24, pal.faint,
                i18n_bi::tr("settings.overlay_off", L"Overlay hidden. Press Ctrl+Alt+H to show it in a game."));
            y += 32;
        }
        link(metrics, EDIT_METRICS);
        link(styleTitle, EDIT_STYLE);
        link(slots, EDIT_SLOTS);
        finish(y);
        return;
    }

    int groupCount = GROUP_BEHAVIOR;
    float segment = (R - L) / groupCount;
    for (int g = 0; g < groupCount; ++g)
    {
        float x = L + g * segment;
        bool on = g == settingsGroup;
        if (on || isHovered(HIT_RAIL, g))
            fillRR(x, y, x + segment, y + 36, 5, on ? pal.text : pal.inset);
        txt(type->small, x + 3, y, x + segment - 3, y + 36, on ? pal.bg : pal.muted,
            GROUP_NAMES[g], align_bi::center);
        pushHit({x, y, x + segment, y + 36}, HIT_RAIL, g, nullptr);
    }
    y += 48;
    txt(type->small, L, y, R, y + 24, pal.muted, GROUP_DESC[settingsGroup]);
    float paneY = y + 38;
    float PX = L, paneRight = R;
    if (settingsGroup == GROUP_FRAME && !frameOk && !processElevated)
    {
        float bannerH = 88.0f;
        fillRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, tint(pal.warn, 0.12f));
        strokeRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, pal.warn, 1.0f);

        txt(type->small, PX + 14.0f, paneY + 10.0f, paneRight - 14.0f, paneY + 28.0f,
            pal.warn, i18n_bi::tr("settings.frame_admin", L"Frame timing needs administrator rights"));
        txt(type->label, PX + 14.0f, paneY + 30.0f, paneRight - 14.0f, paneY + 46.0f,
            pal.muted, i18n_bi::tr("settings.frame_admin.desc",
                L"ETW session creation is refused for standard users."));

        fillRR(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 66.0f + 14.0f, BTN_R, pal.warn);
        txt(type->label, PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f,
            pal.bg, i18n_bi::tr("settings.restart_admin", L"Restart as admin"),
            align_bi::center);

        if (isHovered(HIT_ACTION, ACT_RESTART_ADMIN))
            hoverRing(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f, BTN_R);

        pushHit(rect_bi(PX + 14.0f, paneY + 50.0f, PX + 146.0f, paneY + 80.0f),
                HIT_ACTION, ACT_RESTART_ADMIN, nullptr);

        paneY += bannerH + CARD_GAP;
    }
    else if (settingsGroup == GROUP_FRAME && !frameOk)
    {
        float bannerH = 52.0f;
        fillRR(PX, paneY, paneRight, paneY + bannerH, 8.0f, pal.inset);

        txt(type->small, PX + 14.0f, paneY + 9.0f, paneRight - 14.0f, paneY + 27.0f,
            pal.text, i18n_bi::tr("settings.frame_wait",
                L"Frame timing is on \u2014 waiting for a full-screen app"));
        txt(type->label, PX + 14.0f, paneY + 28.0f, paneRight - 14.0f, paneY + 44.0f,
            pal.muted, i18n_bi::tr("settings.frame_wait.desc",
                L"Open a game or 3D app and its frame data appears here."));

        paneY += bannerH + CARD_GAP;
    }

    if (settingsGroup == GROUP_MEMORY && ru)
    {
        float uH = 46.0f;
        card(PX, paneY, paneRight, paneY + uH);
        txt(type->value, PX + 14.0f, paneY, PX + 220.0f, paneY + uH, pal.text,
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
                txt(type->micro, bx, segY, bx + segW, segY + segH,
                    pal.bg, unitLabels[u], align_bi::center);
            }
            else
            {
                if (hot)
                    hoverFill(bx, segY, bx + segW, segY + segH, BTN_R);
                strokeRR(bx, segY, bx + segW, segY + segH, BTN_R, hot ? pal.faint : pal.border, 1.0f);
                txt(type->micro, bx, segY, bx + segW, segY + segH, pal.text,
                    unitLabels[u], align_bi::center);
            }

            pushHit(rect_bi(bx, segY, bx + segW, segY + segH), HIT_MEMUNIT, u, nullptr);
        }

        paneY += uH + CARD_GAP;
    }

    int rowCount = buildGroupRows(settingsGroup, ov, ru, bi, rowScratch);
    auto extraHeight = [&](const row_bi &row) -> float {
        if (row.metricId < 0 || row.metricId != expandedMetric)
            return 0;
        return row.metricId == HUD_M_NETDOWN ? 90 : 50;
    };
    float cardH = 0;
    for (const auto &row : rowScratch)
        cardH += METRIC_ROW_H + extraHeight(row);
    card(PX, paneY, paneRight, paneY + cardH);
    for (int i = 0; i < rowCount; ++i)
    {
        const auto &row = rowScratch[i];
        float h = METRIC_ROW_H;
        float tx = R - TOGGLE_W - 18;
        float x = L + 20;
        if (i)
            line(x, paneY, R - 18, paneY, pal.border, 1);
        bool expand = row.metricId >= 0;
        bool open = extraHeight(row) > 0;
        if (expand)
        {
            float cy = paneY + h / 2;
            if (open)
            {
                line(x, cy - 2, x + 4, cy + 2, pal.muted, 1.5f);
                line(x + 4, cy + 2, x + 8, cy - 2, pal.muted, 1.5f);
            }
            else
            {
                line(x + 2, cy - 4, x + 6, cy, pal.muted, 1.5f);
                line(x + 6, cy, x + 2, cy + 4, pal.muted, 1.5f);
            }
            pushHit({L, paneY, tx - 15, paneY + h}, HIT_FORMAT, row.metricId, nullptr);
        }
        txt(type->value, x + 24, paneY + 10, tx - 16, paneY + 31,
            row.available ? pal.text : pal.faint, row.label, align_bi::left, true);
        txt(type->label, x + 24, paneY + 32, tx - 16, paneY + 50, pal.faint, row.desc, align_bi::left, true);
        toggle(tx, paneY + (h - TOGGLE_H) / 2, *row.show, false);
        pushHit({expand ? tx - 15 : L, paneY, R, paneY + h}, HIT_ROW_CHIP, i, row.show);
        paneY += h;
        if (!open)
            continue;
        int count = row.metricId == HUD_M_NETDOWN ? 2 : 1;
        for (int j = 0; j < count; ++j)
        {
            int id = row.metricId + j;
            auto &metric = ov->hud.metrics[id];
            float band = paneY + 40 * j;
            float pos = x + 24;
            if (count == 2)
            {
                txt(type->label, pos, band, pos + 40, band + CHIP_H, pal.faint, widen(metric.label));
                pos += 44;
            }
            auto option = [&](int kind, const wchar_t *title, bool *state, float width) {
                chip(type, pos, band, width, title, *state, false);
                pushHit({pos, band, pos + width, band + CHIP_H}, kind, id, state);
                pos += width + 8;
            };
            option(HIT_LABEL, i18n_bi::tr("settings.label", L"Label"), &metric.showLabel, 92);
            if (id != HUD_M_DISK)
                option(HIT_RANGE, i18n_bi::tr("settings.range", L"Min / max"), &metric.showRange, 92);
            if (row.graph)
                option(HIT_GRAPH_CHIP, i18n_bi::tr("settings.graph", L"Graph"), row.graph, 92);
            if (row.graph && *row.show)
            {
                bool before = true, up = false, down = false;
                for (int k = 0; k < HUD_M_COUNT; ++k)
                {
                    int other = ov->hud.metricOrder.empty() ? k : ov->hud.metricOrder[k];
                    auto &m = ov->hud.metrics[other];
                    if (other == id)
                        before = false;
                    else if (m.show && m.graph == metric.graph)
                        (before ? up : down) = true;
                }
                if (up || down)
                {
                    for (int direction : {0, 1})
                    {
                        float ax = R - 92 + 38 * direction;
                        bool enabled = direction ? down : up;
                        chip(type, ax, band, 32, direction ? L"↓" : L"↑", false, !enabled);
                        if (enabled)
                            pushHit({ax, band, ax + 32, band + CHIP_H},
                                    direction ? HIT_MOVEDOWN : HIT_MOVEUP, i, nullptr);
                    }
                }
            }
        }
        paneY += extraHeight(row);
    }
    if (settingsGroup == GROUP_CPU && !ru->cpuInfo.packagePowerAvailable)
    {
        txt(type->small, L, paneY + 6, R, paneY + 32, pal.faint,
            i18n_bi::tr("settings.no_package_power", L"Package power counter is not present on this machine."));
        paneY += 32;
    }
    if (!ov->hud.metricOrder.empty())
    {
        paneY += 12;
        button(type, L, paneY, 190, i18n_bi::tr("editor.reset_order", L"Reset metric order"),
               false, isHovered(HIT_RESETORDER, 0));
        pushHit({L, paneY, L + 190, paneY + BTN_H}, HIT_RESETORDER, 0, nullptr);
        paneY += BTN_H;
    }
    finish(paneY);
}

float draw_batteryinfo_bi::drawRunCard(typography_bi *type, float L, float R, float y,
                                       const capture_bi::summary_bi &s, const wchar_t *title)
{
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float IW = IR - IX;

    card(L, y, R, y + 232.0f);
    eyebrow(type, IX, y + 16.0f, title);

    txt(type->small, IR - 320.0f, y + 14.0f, IR, y + 30.0f, pal.muted,
        widen(s.process) + L" " +
            wfmt(i18n_bi::trf("capture.frames_meta", L"\u00B7 %.0f s \u00B7 %u frames"),
                 s.seconds, (unsigned)s.frames),
        align_bi::right, true);

    float colW = (IW - 32.0f) / 3.0f;
    float c1 = IX;
    float c2 = IX + colW + 16.0f;
    float c3 = IX + (colW + 16.0f) * 2.0f;
    float rowY = y + 44.0f;

    bool haveFrames = s.frames > 0;

    statCell(type, c1, rowY, colW, i18n_bi::tr("capture.avg", L"AVERAGE"),
             haveFrames ? wfmt(L"%.1f fps", s.avgFps) : L"\u2014", !haveFrames);
    statCell(type, c2, rowY, colW, i18n_bi::tr("capture.low1", L"1% LOW"),
             s.low1Valid ? wfmt(L"%.1f fps", s.low1Fps) : L"\u2014", !s.low1Valid);
    statCell(type, c3, rowY, colW, i18n_bi::tr("capture.low01", L"0.1% LOW"),
             s.low01Valid ? wfmt(L"%.1f fps", s.low01Fps) : L"\u2014", !s.low01Valid);

    rowY += 52.0f;

    statCell(type, c1, rowY, colW, i18n_bi::tr("capture.median", L"MEDIAN FRAME"),
             haveFrames ? wfmt(L"%.2f ms", s.medianMs) : L"\u2014", !haveFrames);
    statCell(type, c2, rowY, colW, i18n_bi::tr("capture.worst", L"WORST FRAME"),
             haveFrames ? wfmt(L"%.1f ms", s.maxMs) : L"\u2014", !haveFrames);
    statCell(type, c3, rowY, colW, i18n_bi::tr("capture.stutters", L"STUTTERS"),
             haveFrames ? wfmt(L"%u", s.stutters) : L"\u2014", !haveFrames);

    rowY += 52.0f;

    statCell(type, c1, rowY, colW, i18n_bi::tr("capture.cpu_package", L"CPU PACKAGE"),
             s.packageValid ? wfmt(L"%.1f W", s.avgPackageW) : L"\u2014", !s.packageValid);
    statCell(type, c2, rowY, colW, i18n_bi::tr("capture.energy", L"CPU ENERGY"),
             s.energyValid ? wfmt(L"%.2f Wh", s.energyWh) : L"\u2014", !s.energyValid);
    statCell(type, c3, rowY, colW, i18n_bi::tr("capture.battery_life", L"BATTERY LIFE"),
             s.projectionValid ? wfmt(L"%.1f h", s.projectedHours) : L"\u2014",
             !s.projectionValid);

    rowY += 46.0f;

    bool effOk = s.energyValid && s.energyWh > 0.0 && s.frames > 0;

    if (effOk)
    {
        txt(type->micro, IX, rowY, IR, rowY + 15.0f, pal.faint,
            wfmt(i18n_bi::trf("capture.per_wh", L"%.0f frames per watt-hour"),
                 (double)s.frames / s.energyWh));
    }
    else
    {
        txt(type->micro, IX, rowY, IR, rowY + 15.0f, pal.faint,
            i18n_bi::tr("capture.no_power",
                L"Package power was not readable, so energy could not be measured."));
    }

    return 232.0f;
}

void draw_batteryinfo_bi::drawCaptureTab(canvas_bi *target, typography_bi *type,
                                         const capture_view_bi &cap)
{
    beginFrame(target);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float shift = -scrollOffsetY;

    float y = headerHeight + PAD + shift;

    card(L, y, R, y + 172.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("capture.session", L"SESSION"));

    if (cap.recording)
    {
        int mins = (int)(cap.seconds / 60.0);
        int secs = (int)cap.seconds % 60;

        fillEl(IX + 5.0f, y + 47.0f, 5.0f, pal.bad);
        txt(type->display, IX + 18.0f, y + 26.0f, IX + 200.0f, y + 68.0f, pal.text,
            wfmt(L"%d:%02d", mins, secs));

        txt(type->small, IR - 260.0f, y + 32.0f, IR, y + 50.0f, pal.muted,
            wfmt(i18n_bi::trf("capture.frames", L"%u frames"), (unsigned)cap.frames),
            align_bi::right);
        txt(type->small, IR - 260.0f, y + 50.0f, IR, y + 68.0f, pal.muted,
            cap.liveLow1Valid
                ? wfmt(i18n_bi::trf("capture.fps_low", L"%.0f fps avg \u00B7 %.0f low"),
                       cap.liveFps, cap.liveLow1)
                : wfmt(i18n_bi::trf("capture.fps_avg", L"%.0f fps avg"), cap.liveFps),
            align_bi::right);

        button(type, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.stop_save", L"Stop and save"),
               true, isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }
    else if (cap.finalizing)
    {
        txt(type->strong, IX, y + 32.0f, IR, y + 52.0f, pal.text,
            i18n_bi::tr("capture.saving", L"Saving capture..."));
        txt(type->small, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.saving.desc",
                L"The frame CSV and summary are being written in the background."));

        button(type, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.wait", L"Please wait"),
               false, false);
    }
    else if (cap.finalizeFailed)
    {
        txt(type->strong, IX, y + 32.0f, IR, y + 52.0f, pal.bad,
            i18n_bi::tr("capture.failed", L"The last run could not be saved"));
        txt(type->small, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.failed.desc",
                L"Nothing reached the captures folder. kestrel.log records why."));

        button(type, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.start", L"Start recording"), true,
               isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }
    else
    {
        txt(type->strong, IX, y + 32.0f, IR, y + 52.0f, pal.text,
            i18n_bi::tr("capture.record_title", L"Record a run and measure it"));
        txt(type->small, IX, y + 54.0f, IR, y + 72.0f, pal.muted,
            i18n_bi::tr("capture.record_desc",
                L"Frame times, package power and what the run cost the battery."));

        button(type, IX, y + 80.0f, 160.0f, i18n_bi::tr("capture.start", L"Start recording"), true,
               isHovered(HIT_ACTION, ACT_TOGGLE_CAPTURE));
    }

    if (!cap.finalizing)
    {
        pushHit(rect_bi(IX, y + 80.0f, IX + 160.0f, y + 80.0f + BTN_H),
                HIT_ACTION, ACT_TOGGLE_CAPTURE, nullptr);
    }

    txt(type->micro, IX + 172.0f, y + 80.0f, IR, y + 112.0f, pal.faint,
        i18n_bi::tr("capture.hotkey", L"or press Ctrl+Alt+B anywhere"));

    txt(type->small, IX, y + 126, IR - 274, y + 126 + CHIP_H, pal.text,
        i18n_bi::tr("capture.duration", L"Duration"));
    float dx = IR - 270;
    for (int seconds : {0, 30, 60, 120})
    {
        float width = seconds ? 56 : 84;
        bool locked = cap.recording || cap.finalizing;
        chip(type, dx, y + 126, width,
             seconds ? wfmt(i18n_bi::trf("capture.seconds", L"%d s"), seconds)
                     : i18n_bi::tr("capture.manual", L"Manual"),
             duration == seconds, locked && duration != seconds);
        if (!locked)
            pushHit(rect_bi(dx, y + 126, dx + width, y + 126 + CHIP_H), HIT_DURATION, seconds, nullptr);
        dx += width + 6;
    }
    y += 172.0f + CARD_GAP;

    if (cap.hasLast)
        y += drawRunCard(type, L, R, y, cap.last, i18n_bi::tr("capture.last_run", L"LAST RUN")) + CARD_GAP;

    renderedFiles.clear();
    auto findRun = [&](std::string &file) -> const capture_bi::summary_bi * {
        if (!file.empty())
            for (const auto &run : cap.history)
                if (run.file == file)
                    return &run;
        file.clear();
        return nullptr;
    };
    if (cap.history.size() < 2)
        comparing = false;
    auto a = findRun(runA);
    auto b = findRun(runB);
    bool expandInline = findRun(selectedRun) != nullptr;
    compareOffset = y - shift - headerHeight - PAD;
    if (cap.history.size() >= 2 || !gameFilter.empty())
    {
        float compareH = !comparing ? 56 : a && b ? COMPARISON_H : 88;
        card(L, y, R, y + compareH);
        if (cap.history.size() >= 2)
        {
            const wchar_t *action = comparing ? i18n_bi::tr("compare.done", L"Done")
                                              : i18n_bi::tr("compare.title", L"Compare runs");
            button(type, IX, y + 12, 160, action, comparing, isHovered(HIT_COMPARE_MODE, 0));
            pushHit({IX, y + 12, IX + 160, y + 12 + BTN_H}, HIT_COMPARE_MODE, 0, nullptr);
        }
        std::wstring filter = gameFilter.empty() ? i18n_bi::tr("capture.filter", L"All games") : widen(gameFilter);
        if (filter.size() > 19)
        {
            filter.resize(IS_HIGH_SURROGATE(filter[17]) ? 17 : 18);
            filter += L"\u2026";
        }
        button(type, IR - 190, y + 12, 190, filter + L"  \u25BE", false, isHovered(HIT_ACTION, ACT_FILTER));
        pushHit(rect_bi(IR - 190, y + 12, IR, y + 12 + BTN_H), HIT_ACTION, ACT_FILTER, nullptr);
        if (comparing && (!a || !b))
        {
            txt(type->small, IX, y + 48, IR, y + 72, pal.muted,
                i18n_bi::tr("compare.hint", L"Choose A and B below to compare"));
        }
        else if (comparing)
        {
            using namespace capture_compare_bi;
            txt(type->small, IX, y + 50, IR, y + 70, pal.text,
                L"A    " + widen(a->label) + L"    " + widen(a->process), align_bi::left, true);
            txt(type->small, IX, y + 70, IR, y + 90, pal.text,
                L"B    " + widen(b->label) + L"    " + widen(b->process), align_bi::left, true);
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
                txt(type->micro, IX, y + 94, IX + 162, y + 118, pal.bad,
                    i18n_bi::tr("compare.unequal", L"Different durations"));
            for (int c = 0; c < 3; ++c)
            {
                float x = IR - (2 - c) * col;
                txt(type->strong, x - col, y + 94, x, y + 118, accentText(),
                    c == 0 ? L"A" : c == 1 ? L"B" : L"B \u2212 A", align_bi::right);
            }
            for (int i = 0; i < COUNT; ++i)
            {
                float top = y + 120 + i * 27;
                line(IX, top, IR, top, pal.border, 1);
                txt(type->small, IX, top, IX + 162, top + 27, pal.muted, names[i]);
                value cells[] = {va[i], vb[i], difference(va[i], vb[i])};
                int precision = i == CPU_WH ? 3 : i == EFFICIENCY ? 0 : 1;
                for (int c = 0; c < 3; ++c)
                {
                    float x = IR - (2 - c) * col;
                    std::wstring number = cells[c] ? wfmt(c == 2 ? L"%+.*f" : L"%.*f", precision, *cells[c])
                                                   : L"\u2014";
                    txt(type->small, x - col, top, x, top + 27, c == 2 ? accentText() : pal.text,
                        number, align_bi::right, true);
                }
            }
        }
        y += compareH + CARD_GAP;
    }

    float rowPitch = 40.0f;
    size_t historyRows = cap.history.size();

    float historyH = 66.0f + (float)historyRows * rowPitch;
    if (expandInline)
        historyH += 232.0f + CARD_GAP;
    if (cap.history.empty())
        historyH = 64.0f;

    card(L, y, R, y + historyH);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("capture.saved", L"SAVED RUNS"));

    if (cap.history.empty())
    {
        txt(type->small, IX, y + 34.0f, IR, y + 52.0f, pal.faint,
            i18n_bi::tr("capture.none", L"Nothing recorded yet."));
    }
    else
    {
        txt(type->micro, IR - 220.0f, y + 18.0f, IR, y + 32.0f, pal.faint,
            i18n_bi::tr("capture.click", L"Click a run to see its full stats"),
            align_bi::right);

        float listY = y + 40.0f;

        for (size_t i = 0; i < historyRows; ++i)
        {
            const capture_bi::summary_bi &h = cap.history[i];
            float ry = listY;

            renderedFiles.push_back(h.file);
            bool sel = !selectedRun.empty() && h.file == selectedRun;
            if (!sel && (ry + rowPitch <= headerHeight || ry >= viewHeight))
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

            float rowRight = comparing ? IR - 70 : IR;
            txt(type->value, IX + 18.0f, ry + 5.0f, rowRight - 170.0f, ry + 23.0f,
                pal.text, widen(h.process), align_bi::left, true);
            txt(type->micro, IX + 18.0f, ry + 22.0f, rowRight - 170.0f, ry + 37.0f,
                pal.faint, widen(h.label), align_bi::left, true);

            txt(type->value, rowRight - 165.0f, ry + 5.0f, rowRight - 26.0f, ry + 23.0f,
                pal.text, wfmt(L"%.0f fps", h.avgFps), align_bi::right);
            txt(type->micro, rowRight - 165.0f, ry + 22.0f, rowRight - 26.0f, ry + 37.0f,
                pal.muted,
                h.energyValid ? wfmt(L"%.0f s \u00B7 %.2f Wh", h.seconds, h.energyWh)
                              : wfmt(L"%.0f s", h.seconds),
                align_bi::right);

            float chev = rowRight - 14.0f;
            float chevY = ry + rowPitch * 0.5f;
            const ink_bi &chevC = sel ? accentText() : pal.faint;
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

            pushHit(rect_bi(IX - 4.0f, ry, rowRight, ry + rowPitch), HIT_CAPTURE_RUN, (int)i, nullptr);
            if (comparing)
            {
                chip(type, IR - 64, ry + 6, 29, L"A", a == &h, false);
                chip(type, IR - 29, ry + 6, 29, L"B", b == &h, false);
                pushHit(rect_bi(IR - 64, ry + 6, IR - 35, ry + 6 + CHIP_H), HIT_COMPARE_A, (int)i, nullptr);
                pushHit(rect_bi(IR - 29, ry + 6, IR, ry + 6 + CHIP_H), HIT_COMPARE_B, (int)i, nullptr);
            }

            listY += rowPitch;

            if (sel)
                listY += drawRunCard(type, IX - CARD_PAD + 10.0f, IR + CARD_PAD - 10.0f,
                                     listY, h, i18n_bi::tr("capture.run_detail", L"RUN DETAIL")) +
                         CARD_GAP;
        }
    }

    y += historyH + CARD_GAP;

    button(type, L, y, 150.0f, i18n_bi::tr("capture.open_folder", L"Open captures folder"),
           false, isHovered(HIT_ACTION, ACT_OPEN_CAPTURES));
    pushHit(rect_bi(L, y, L + 150.0f, y + BTN_H), HIT_ACTION, ACT_OPEN_CAPTURES, nullptr);

    y += BTN_H + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(type, i18n_bi::tr("capture.footer",
        L"Frame times are written as CSV, one row per frame."));
    drawScrollbar();
}

void draw_batteryinfo_bi::drawAppearanceTab(canvas_bi *target, typography_bi *type,
                                            overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi)
{
    beginFrame(target);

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

    ink_bi active = accentText();
    float y = headerHeight + PAD + shift;

    card(L, y, R, y + 60.0f);
    txt(type->strong, IX, y + 14, IR - 220, y + 46, pal.text,
        i18n_bi::tr("language.title", L"Interface language"));
    std::wstring language = i18n_bi::name(i18n_bi::language());
    if (language.empty())
        language = widen(i18n_bi::language());
    float langY = y + (60 - BTN_H) * 0.5f;
    button(type, IR - 206, langY, 206, language + L"   ▾", false, isHovered(HIT_ACTION, ACT_LANGUAGE));
    pushHit(rect_bi(IR - 206, langY, IR, langY + BTN_H), HIT_ACTION, ACT_LANGUAGE, nullptr);
    y += 60 + CARD_GAP;

    card(L, y, R, y + 122);
    eyebrow(type, IX, y + 16, i18n_bi::tr("appearance.theme", L"THEME"));
    float tile = (IW - 12) / 2;
    for (int i = 0; i < THEME_COUNT; ++i)
    {
        float x = IX + i * (tile + 12);
        float top = y + 40;
        bool selected = themeIndex == i;
        auto paper = ink_bi(i == THEME_DARK ? 0x090909 : 0xFAFAFA);
        auto ink = ink_bi(i == THEME_DARK ? 0xFAFAFA : 0x090909);
        fillRR(x, top, x + tile, top + 64, 5, paper);
        strokeRR(x, top, x + tile, top + 64, 5, selected ? pal.text : pal.borderStrong,
                 selected || isHovered(HIT_THEME, i) ? 2 : 1);
        txt(type->title, x + 16, top, x + 60, top + 64, ink, L"Aa");
        txt(type->strong, x + 70, top, x + tile - 36, top + 64, ink, themeName(i));
        float dot = x + tile - 21;
        fillEl(dot, top + 32, 7, ink);
        fillEl(dot, top + 32, 5.5f, paper);
        if (selected)
            fillEl(dot, top + 32, 3.5f, ink);
        pushHit({x, top, x + tile, top + 64}, HIT_THEME, i, nullptr);
    }
    y += 122 + CARD_GAP;

    card(L, y, R, y + 145.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("appearance.position", L"OVERLAY POSITION"));

    float boxY = y + 39.0f;
    float boxGap = 12.0f;
    float boxW = (IW - 3 * boxGap) / 4;
    float boxH = 68.0f;

    for (int i = 0; i < 4; ++i)
    {
        float bx = IX + i * (boxW + boxGap);
        bool selected = (ov && ov->positionX < 0 && (int)ov->corner == i);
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

        txt(type->micro, bx, boxY + boxH + 6.0f, bx + boxW, boxY + boxH + 20.0f,
            selected ? active : pal.faint, CORNER_NAMES[i], align_bi::center);

        pushHit(rect_bi(bx, boxY, bx + boxW, boxY + boxH + 20.0f), HIT_CORNER, i, nullptr);
    }

    y += 145.0f + CARD_GAP;

    // Graph height (moved here from the Settings tab). Draggable slider.
    card(L, y, R, y + 74.0f);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("appearance.graph_height", L"GRAPH HEIGHT"));
    txt(type->small, IR - 90.0f, y + 12.0f, IR, y + 30.0f, pal.text,
        wfmt(L"%.1fx", ov ? ov->graphHeightMultiplier : 1.0f), align_bi::right);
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

        graphSliderTrack = rect_bi(gsL, gsY, gsR, gsY + gsH);
        pushHit(rect_bi(gsL, gsY - 8.0f, gsR, gsY + gsH + 8.0f), HIT_GRAPHHEIGHT, 0, nullptr);
    }
    y += 74.0f + CARD_GAP;

    card(L, y, R, y + 246.0f);
    txt(type->value, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.refresh", L"Refresh rate"));
    txt(type->micro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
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
            txt(type->micro, bx, y + 21.0f, bx + 52.0f, y + 51.0f,
                pal.bg, wfmt(L"%d ms", RATES[i]),
                align_bi::center);
        }
        else
        {
            if (hot)
                hoverFill(bx, y + 21.0f, bx + 52.0f, y + 51.0f, BTN_R);

            strokeRR(bx, y + 21.0f, bx + 52.0f, y + 51.0f, BTN_R,
                     hot ? pal.faint : pal.border, 1.0f);
            txt(type->micro, bx, y + 21.0f, bx + 52.0f, y + 51.0f, pal.text,
                wfmt(L"%d ms", RATES[i]), align_bi::center);
        }

        pushHit(rect_bi(bx, y + 21.0f, bx + 52.0f, y + 51.0f), HIT_REFRESH,
                RATES[i], nullptr);
    }

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(type->value, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.scale", L"Overlay scale"));
    txt(type->micro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.scale.desc", L"Size of the in-game panel and its text"));

    float scStepY = y + 21.0f;
    float scMinusX = IR - 108.0f;
    float scPlusX = IR - 30.0f;

    if (isHovered(HIT_SCALE, -1))
        hoverFill(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f, BTN_R);

    strokeRR(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(scMinusX + 9.0f, scStepY + 15.0f, scMinusX + 21.0f, scStepY + 15.0f, pal.text, 1.6f);
    pushHit(rect_bi(scMinusX, scStepY, scMinusX + 30.0f, scStepY + 30.0f), HIT_SCALE, -1, nullptr);

    txt(type->small, IR - 74.0f, scStepY, IR - 32.0f, scStepY + 30.0f, pal.text,
        wfmt(L"%d%%", ov ? ov->getScale() : 100), align_bi::center);

    if (isHovered(HIT_SCALE, 1))
        hoverFill(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f, BTN_R);

    strokeRR(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(scPlusX + 9.0f, scStepY + 15.0f, scPlusX + 21.0f, scStepY + 15.0f, pal.text, 1.6f);
    line(scPlusX + 15.0f, scStepY + 9.0f, scPlusX + 15.0f, scStepY + 21.0f, pal.text, 1.6f);
    pushHit(rect_bi(scPlusX, scStepY, scPlusX + 30.0f, scStepY + 30.0f), HIT_SCALE, 1, nullptr);

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(type->value, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.margin", L"Overlay margin"));
    txt(type->micro, IX, y + 36.0f, IX + 320.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.margin.desc", L"Distance from the screen edge"));

    float stepY = y + 21.0f;
    float minusX = IR - 108.0f;
    float plusX = IR - 30.0f;

    if (isHovered(HIT_MARGIN, -1))
        hoverFill(minusX, stepY, minusX + 30.0f, stepY + 30.0f, BTN_R);

    strokeRR(minusX, stepY, minusX + 30.0f, stepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(minusX + 9.0f, stepY + 15.0f, minusX + 21.0f, stepY + 15.0f, pal.text, 1.6f);
    pushHit(rect_bi(minusX, stepY, minusX + 30.0f, stepY + 30.0f), HIT_MARGIN, -1, nullptr);

    txt(type->small, IR - 74.0f, stepY, IR - 32.0f, stepY + 30.0f, pal.text,
        wfmt(L"%d px", ov ? ov->margin : 0), align_bi::center);

    if (isHovered(HIT_MARGIN, 1))
        hoverFill(plusX, stepY, plusX + 30.0f, stepY + 30.0f, BTN_R);

    strokeRR(plusX, stepY, plusX + 30.0f, stepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(plusX + 9.0f, stepY + 15.0f, plusX + 21.0f, stepY + 15.0f, pal.text, 1.6f);
    line(plusX + 15.0f, stepY + 9.0f, plusX + 15.0f, stepY + 21.0f, pal.text, 1.6f);
    pushHit(rect_bi(plusX, stepY, plusX + 30.0f, stepY + 30.0f), HIT_MARGIN, 1, nullptr);

    line(IX, y + 66.0f, IR, y + 66.0f, pal.border, 1.0f);

    y += 58.0f;

    txt(type->value, IX, y + 16.0f, IX + 300.0f, y + 34.0f, pal.text,
        i18n_bi::tr("appearance.opacity", L"Overlay opacity"));
    txt(type->micro, IX, y + 36.0f, IX + 340.0f, y + 51.0f, pal.faint,
        i18n_bi::tr("appearance.opacity.desc", L"Transparency of the in-game panel"));

    float alStepY = y + 21.0f;
    float alMinusX = IR - 108.0f;
    float alPlusX = IR - 30.0f;

    if (isHovered(HIT_ALPHA, -1))
        hoverFill(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f, BTN_R);

    strokeRR(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(alMinusX + 9.0f, alStepY + 15.0f, alMinusX + 21.0f, alStepY + 15.0f, pal.text, 1.6f);
    pushHit(rect_bi(alMinusX, alStepY, alMinusX + 30.0f, alStepY + 30.0f), HIT_ALPHA, -1, nullptr);

    txt(type->small, IR - 74.0f, alStepY, IR - 32.0f, alStepY + 30.0f, pal.text,
        wfmt(L"%d%%", ov ? (ov->overlayAlpha * 100 / 255) : 100), align_bi::center);

    if (isHovered(HIT_ALPHA, 1))
        hoverFill(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f, BTN_R);

    strokeRR(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f, BTN_R, pal.border, 1.0f);
    line(alPlusX + 9.0f, alStepY + 15.0f, alPlusX + 21.0f, alStepY + 15.0f, pal.text, 1.6f);
    line(alPlusX + 15.0f, alStepY + 9.0f, alPlusX + 15.0f, alStepY + 21.0f, pal.text, 1.6f);
    pushHit(rect_bi(alPlusX, alStepY, alPlusX + 30.0f, alStepY + 30.0f), HIT_ALPHA, 1, nullptr);

    y += 72 + CARD_GAP;
    bool open = behaviorOpen;
    buildGroupRows(GROUP_BEHAVIOR, ov, ru, bi, rowScratch);
    float start = y + 64;
    float end = start + (open ? ROW_H * rowScratch.size() + 8 : 0);
    card(L, y, R, end);
    txt(type->strong, IX, y + 9, IR - 40, y + 33, pal.text,
        i18n_bi::tr("group.behavior", L"Behavior"));
    txt(type->small, IX, y + 32, IR - 40, y + 53, pal.faint,
        i18n_bi::tr("group.behavior.desc", L"Startup, tray and overlay behavior"));
    txt(type->header, IR - 30, y, IR, y + 64, pal.muted, open ? L"−" : L"+", align_bi::center);
    pushHit({L, y, R, y + 64}, HIT_BEHAVIOR, 0, nullptr);
    if (open)
    {
        int index = 0;
        for (const auto &row : rowScratch)
        {
            line(IX, start, IR, start, pal.border, 1);
            txt(type->value, IX, start + 5, IR - 65, start + 26, pal.text, row.label);
            txt(type->label, IX, start + 26, IR - 65, start + 45, pal.faint, row.desc);
            toggle(IR - TOGGLE_W, start + (ROW_H - TOGGLE_H) / 2,
                   row.show == &ov->clickable ? !*row.show : *row.show, false);
            pushHit({L, start, R, start + ROW_H}, HIT_TOGGLE, index++, row.show);
            start += ROW_H;
        }
    }
    y = end + PAD;

    contentHeight = y + scrollOffsetY;
    clampScroll();
    drawScrollbar();
}

void draw_batteryinfo_bi::drawAboutTab(canvas_bi *target, typography_bi *type,
                                       const diag_bi &diag, const update_view_bi &upd)
{
    beginFrame(target);

    float L = contentLeft();
    float R = contentRight();
    float IX = L + CARD_PAD;
    float IR = R - CARD_PAD;
    float shift = -scrollOffsetY;

    float y = headerHeight + PAD + shift;

    card(L, y, R, y + 176.0f);
    logoMark(IX, y + 20.0f, 48.0f);

    txt(type->title, IX + 64.0f, y + 21.0f, IX + 320.0f, y + 53.0f, pal.text, L"Kestrel");
    txt(type->label, IX + 64.0f, y + 54.0f, IX + 360.0f, y + 70.0f, pal.muted,
        wfmt(i18n_bi::trf("about.version", L"Version %d.%d.%d \u00B7 portable build"),
             APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH));

    txt(type->small, IX, y + 89.0f, IR, y + 107.0f, pal.muted,
        i18n_bi::tr("about.desc1",
            L"Battery health, CPU and GPU load, package power and real"));
    txt(type->small, IX, y + 107.0f, IR, y + 125.0f, pal.muted,
        i18n_bi::tr("about.desc2",
            L"per-application frame timing, in an always-on-top overlay."));

    button(type, IX, y + 137.0f, 96.0f, i18n_bi::tr("about.repository", L"Repository"),
           false, isHovered(HIT_ACTION, ACT_OPEN_REPO));
    pushHit(rect_bi(IX, y + 137.0f, IX + 96.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_REPO, nullptr);

    button(type, IX + 106.0f, y + 137.0f, 158.0f, i18n_bi::tr("about.issue", L"Report an issue"),
           false, isHovered(HIT_ACTION, ACT_OPEN_ISSUES));
    pushHit(rect_bi(IX + 106.0f, y + 137.0f, IX + 264.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_ISSUES, nullptr);

    button(type, IX + 274.0f, y + 137.0f, 90.0f, i18n_bi::tr("about.licence", L"Licence"),
           false, isHovered(HIT_ACTION, ACT_OPEN_LICENCE));
    pushHit(rect_bi(IX + 274.0f, y + 137.0f, IX + 364.0f, y + 137.0f + BTN_H),
            HIT_ACTION, ACT_OPEN_LICENCE, nullptr);

    y += 176.0f + CARD_GAP;

    float updateH = 116.0f;
    card(L, y, R, y + updateH);
    eyebrow(type, IX, y + 16.0f, i18n_bi::tr("about.updates", L"UPDATES"));

    std::wstring status;
    ink_bi statusColor = pal.muted;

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

    txt(type->small, IX, y + 34.0f, IR, y + 52.0f, statusColor, status);

    if (upd.state == 4)
    {
        float fraction = (float)upd.progress / 100.0f;
        bar(IX, y + 58.0f, IR - IX, 6.0f, fraction, accentColor);
    }

    float btnY = y + 74.0f;
    float primaryW = 168.0f;

    if (primaryEnabled)
    {
        button(type, IX, btnY, primaryW, primaryLabel, true,
               isHovered(HIT_ACTION, primaryAction));
        pushHit(rect_bi(IX, btnY, IX + primaryW, btnY + BTN_H),
                HIT_ACTION, primaryAction, nullptr);
    }
    else
    {
        fillRR(IX, btnY, IX + primaryW, btnY + BTN_H, BTN_R, pal.inset);
        txt(type->small, IX, btnY, IX + primaryW, btnY + BTN_H, pal.disabled,
            primaryLabel, align_bi::center);
    }

    if (upd.backupAvailable)
    {
        float rollX = IX + primaryW + 10.0f;
        float rollW = 158.0f;

        std::wstring rollLabel = upd.backupVersion.empty()
                                     ? i18n_bi::tr("about.rollback", L"Roll back")
                                     : wfmt(i18n_bi::trf("about.rollback_to", L"Roll back to %ls"),
                                            widen(upd.backupVersion).c_str());

        button(type, rollX, btnY, rollW, rollLabel, false, isHovered(HIT_ACTION, ACT_ROLLBACK));
        pushHit(rect_bi(rollX, btnY, rollX + rollW, btnY + BTN_H),
                HIT_ACTION, ACT_ROLLBACK, nullptr);
    }

    y += updateH + CARD_GAP;

    float diagH = 335.0f;
    card(L, y, R, y + diagH);
    eyebrow(type, IX, y + 16.0f,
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

        if (lines[i].ok)
            fillEl(IX + 5, ry + 20, 4, pal.text);
        else
            strokeRR(IX + 1, ry + 16, IX + 9, ry + 24, 4, pal.faint, 1);
        txt(type->value, IX + 20.0f, ry + 11.0f, IX + 240.0f, ry + 29.0f,
            pal.text, lines[i].label);
        txt(type->label, IX + 244.0f, ry + 11.0f, IR, ry + 29.0f,
            lines[i].ok ? pal.muted : pal.warn, lines[i].status,
            align_bi::right, true);
    }

    float logY = y + diagH - 46.0f;
    button(type, IX, logY - 1.0f, 110.0f, i18n_bi::tr("about.open_log", L"Open log file"),
           false, isHovered(HIT_ACTION, ACT_OPEN_LOG));
    pushHit(rect_bi(IX, logY - 1.0f, IX + 110.0f, logY + 31.0f),
            HIT_ACTION, ACT_OPEN_LOG, nullptr);

    y += diagH + PAD;

    contentHeight = y + scrollOffsetY + FOOTER_H;
    clampScroll();

    drawFooter(type, i18n_bi::tr("about.footer", L"MIT licence \u00B7 github.com/semiloker/Kestrel"));
    drawScrollbar();
}

draw_batteryinfo_bi::click_result_bi draw_batteryinfo_bi::handleClick(POINT cursorPos,
                                                                     overlay_bi *ov,
                                                                     resource_usage_bi *ru,
                                                                     batteryinfo_bi *bi)
{
    click_result_bi result;

    if (const auto *hit = findHit(cursorPos))
    {
        const hit_bi &h = *hit;
        result.handled = true;

        switch (h.kind)
        {
        case HIT_TAB:
            setTab((selected_option)h.index);
            break;

        case HIT_SHORTCUT:
            setTab(h.index == 0 ? SETTINGS : CAPTURE);
            scrollOffsetY = 0;
            break;

        case HIT_BEHAVIOR:
            behaviorOpen = !behaviorOpen;
            break;

        case HIT_EDITOR:
            editorPage = static_cast<editor_page_bi>(h.index);
            if (settingsGroup == GROUP_BEHAVIOR)
                settingsGroup = GROUP_FRAME;
            expandedMetric = -1;
            scrollOffsetY = 0;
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
            result.needsSave = true;
            break;

        case HIT_CORNER:
            if (ov)
            {
                ov->positionX = ov->positionY = -1;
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
                    order = ov->hud.orderedIds();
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

        case HIT_COLOR:
            colorTarget = h.index;
            result.action = ACT_COLOR;
            break;
        case HIT_RESETSTYLE:
        case HIT_FONT:
        case HIT_SPACING:
            if (ov)
            {
                auto style = ov->style();
                if (h.kind == HIT_RESETSTYLE) style = {};
                if (h.kind == HIT_FONT) style.font = std::clamp(style.font + 5 * h.index, 75, 150);
                if (h.kind == HIT_SPACING) style.spacing = std::clamp(style.spacing + h.index, 0, 12);
                ov->setStyle(style);
                result.needsSave = true;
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

        case HIT_COMPARE_MODE:
            comparing = !comparing;
            runA.clear();
            runB.clear();
            selectedRun.clear();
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
                     compareOffset - scrollOffsetY + headerHeight + PAD + COMPARISON_H > viewHeight - FOOTER_H))
                    scrollOffsetY = compareOffset;
            }
            break;

        case HIT_USERPRESET_APPLY:
            if (h.index >= 0 && h.index < 3 && !userPreset[h.index].empty())
            {
                applyLayout(userPreset[h.index], ov, ru, bi);
                editorPage = EDIT_LAYOUT;
                scrollOffsetY = 0;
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
    }

    return result;
}

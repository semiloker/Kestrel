#include "overlay_bi.h"
#include "app_identity_bi.h"
#include "logger_bi.h"

#include <vector>
#include <cmath>

static const char OVERLAY_CLASS_NAME[] = APP_OVERLAY_CLASS;

overlay_bi::overlay_bi() {}

overlay_bi::~overlay_bi()
{
    DestroyOverlayWindow();
}

LRESULT CALLBACK overlay_bi::StaticWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void overlay_bi::CreateOverlayWindow(HINSTANCE hInstance, HWND parentHwnd)
{
    (void)parentHwnd;

    if (g_hwnd != NULL && IsWindow(g_hwnd))
        return;

    hInst = hInstance;

    WNDCLASSA wc = {};
    wc.lpfnWndProc = StaticWindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = OVERLAY_CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;

    WNDCLASSA existing = {};
    if (!GetClassInfoA(hInstance, OVERLAY_CLASS_NAME, &existing))
        RegisterClassA(&wc);

    int w = (int)(layout.panelWidthFor(HUD_MIN_COLUMNS) + 0.5f);
    int h = (int)(layout.padTop + 6.0f * layout.lineHeight + layout.graphHeight * graphHeightMultiplier +
                  layout.padBottom + 0.5f);

    g_hwnd = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        OVERLAY_CLASS_NAME,
        APP_NAME " HUD",
        WS_POPUP,
        0, 0, w, h,
        NULL, NULL, hInstance, NULL);

    if (g_hwnd == NULL)
        return;

    BOOL disableTransitions = TRUE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                          &disableTransitions, sizeof(disableTransitions));

    BOOL disablePeek = TRUE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_DISALLOW_PEEK, &disablePeek, sizeof(disablePeek));

    updateClickThrough();

    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);

    Render();
}

void overlay_bi::DestroyOverlayWindow()
{
    displayed.clear();
    releaseSurface();

    if (g_hwnd && IsWindow(g_hwnd))
        DestroyWindow(g_hwnd);

    g_hwnd = NULL;
    emptyPanel = overlayAutoHidden = false;
}

void overlay_bi::updateClickThrough()
{
    if (!g_hwnd || !IsWindow(g_hwnd))
        return;

    LONG_PTR ex = GetWindowLongPtr(g_hwnd, GWL_EXSTYLE);
    if (clickable)
        ex &= ~WS_EX_TRANSPARENT;
    else
        ex |= WS_EX_TRANSPARENT;
    SetWindowLongPtr(g_hwnd, GWL_EXSTYLE, ex);
}

void overlay_bi::ForceTopMost()
{
    if (!g_hwnd || !IsWindow(g_hwnd))
        return;

    if (GetWindow(g_hwnd, GW_HWNDPREV) == NULL)
        return;

    DWORD now = GetTickCount();
    if (lastTopMostTick != 0 && (now - lastTopMostTick) < 500)
        return;

    lastTopMostTick = now;

    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
}

void overlay_bi::UpdatePosition()
{
    Render();
}

void overlay_bi::setTargetWindow(HWND target)
{
    if (!target || !IsWindow(target))
        return;

    HMONITOR monitor = MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);
    if (monitor)
        targetMonitor = monitor;
}

const ink_bi &overlay_bi::resolveColor(hud_color_bi c) const
{
    switch (c)
    {
    case HUD_COLOR_BLUE:
        return theme.blue;
    case HUD_COLOR_GREEN:
        return theme.green;
    case HUD_COLOR_ORANGE:
        return theme.orange;
    case HUD_COLOR_CYAN:
        return theme.cyan;
    case HUD_COLOR_MAGENTA:
        return theme.magenta;
    case HUD_COLOR_RED:
        return theme.red;
    default:
        return theme.white;
    }
}

void overlay_bi::setScale(int percent)
{
    if (percent == hudScale)
        return;
    if (percent < 50)
        percent = 50;
    if (percent > 250)
        percent = 250;

    displayed.clear();
    hudScale = percent;

    float s = (float)percent / 100.0f;

    layout.padLeft = 9.0f * s;
    layout.padRight = 9.0f * s;
    layout.padBottom = 9.0f * s;
    layout.padTop = 9.0f * s;
    layout.lineHeight = 16.4f * s;
    layout.cornerRadius = 5.0f * s;
    layout.graphHeight = 50.6f * s;
    layout.graphGap = 13.0f * s;
    layout.charAdvance = (223.0f / (float)HUD_MIN_COLUMNS) * s;
    layout.graphTopNudge = -1.0f * s;
    layout.axisStroke = 1.5f * s;
    layout.graphStroke = 1.0f * s;
    layout.gridStroke = 1.0f * s;

    releaseSurface();

    traceRenders = 4;
    log_bi::write("overlay scale set to %d%%", hudScale);
}

bool overlay_bi::ensureSurface(int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;

    panelW = width;
    panelH = height;

    int allocW = width + 32;
    int allocH = height + 64;

    if (memDC && dib && surfaceW >= width && surfaceH >= height &&
        surfaceW <= allocW * 2 && surfaceH <= allocH * 2)
    {
        return true;
    }

    releaseSurface();

    HDC screenDC = GetDC(NULL);
    if (!screenDC)
        return false;

    memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(NULL, screenDC);

    if (!memDC)
        return false;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = allocW;
    bmi.bmiHeader.biHeight = -allocH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    dib = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &dibBits, NULL, 0);
    if (!dib)
    {
        DeleteDC(memDC);
        memDC = NULL;
        return false;
    }

    oldBitmap = (HBITMAP)SelectObject(memDC, dib);
    surfaceW = allocW;
    surfaceH = allocH;

    panelW = width;
    panelH = height;

    return true;
}

void overlay_bi::releaseSurface()
{
    if (memDC)
    {
        if (oldBitmap)
        {
            SelectObject(memDC, oldBitmap);
            oldBitmap = NULL;
        }
        DeleteDC(memDC);
        memDC = NULL;
    }

    if (dib)
    {
        DeleteObject(dib);
        dib = NULL;
    }

    dibBits = nullptr;
    surfaceW = 0;
    surfaceH = 0;
    panelW = 0;
    panelH = 0;
}

float overlay_bi::measureLayout(const std::vector<hud_element_bi> &elements) const
{
    float y = layout.padTop;
    for (const auto &el : elements)
        y += el.kind == HUD_EL_ROW ? layout.lineHeight :
             layout.graphTopNudge + layout.graphHeight * graphHeightMultiplier + layout.graphGap;
    if (!elements.empty() && elements.back().kind == HUD_EL_GRAPH)
        y -= layout.graphGap;
    return y;
}

void overlay_bi::paintPanel(canvas_bi &canvas, const std::vector<hud_element_bi> &elements)
{
    int columns = hud.columnsFor(elements);
    float width = layout.panelWidthFor(columns);
    float left = layout.padLeft, right = width - layout.padRight;
    canvas.fill({0, 0, width, measureLayout(elements) + layout.padBottom},
                layout.cornerRadius, theme.panel);
    float y = layout.padTop;
    for (const auto &el : elements)
    {
        if (el.kind == HUD_EL_ROW)
        {
            canvas.hudText(left, y, layout.lineHeight, layout.charAdvance, el.row.left, resolveColor(el.row.color));
            float x = right - layout.charAdvance * hud_display_width(el.row.right);
            canvas.hudText((std::max)(x, left), y, layout.lineHeight, layout.charAdvance, el.row.right, theme.bracket);
            y += layout.lineHeight;
            continue;
        }

        float top = y + layout.graphTopNudge;
        float height = layout.graphHeight * graphHeightMultiplier;
        float bottom = top + height;
        for (int i = 0; i <= layout.gridDivisions; ++i)
        {
            float x = left + (right - left - 1) * i / layout.gridDivisions;
            canvas.line(x, top, x, bottom, layout.gridStroke, theme.grid);
        }
        canvas.line(left, bottom, right, bottom, layout.axisStroke, theme.axis);
        double ceiling = hud.graphScale(el.graph);
        for (int i = HUD_M_COUNT - 1; i >= 0; --i)
        {
            const auto &metric = hud.metrics[i];
            const auto &series = metric.series;
            if (metric.graph != el.graph || !metric.show || !metric.graphed || !metric.available ||
                series.size() < 2 || ceiling <= 0)
                continue;

            auto &curve = curves[i];
            if (curve.revision != series.revision() || curve.width != right - left ||
                curve.height != height || curve.ceiling != ceiling)
            {
                curve.points.clear();
                for (size_t j = 0; j < series.size(); ++j)
                {
                    double value = series.at(j);
                    if (series.connected(j) && series.connected(j + 1) &&
                        value == series.at(j - 1) && value == series.at(j + 1))
                        continue;
                    curve.points.push_back({series.position(j) * (right - left),
                        (float)std::clamp(value / ceiling, 0.0, 1.0) * height, series.connected(j)});
                }
                curve.revision = series.revision();
                curve.width = right - left;
                curve.height = height;
                curve.ceiling = ceiling;
            }
            for (size_t j = 1; j < curve.points.size(); ++j)
            {
                const auto &a = curve.points[j - 1];
                const auto &b = curve.points[j];
                if (b.join)
                    canvas.line(left + a.x, bottom - a.y, left + b.x, bottom - b.y,
                                layout.graphStroke, resolveColor(metric.color));
            }
        }
        y = bottom + layout.graphGap;
    }
}

void overlay_bi::Render()
{
    if (overlayAutoHidden || !show_on_screen_display)
        return;
    bool trace = traceRenders > 0;
    if (trace)
        --traceRenders;

    if (!g_hwnd || !IsWindow(g_hwnd))
    {
        if (trace)
            log_bi::write("overlay trace: no window");
        return;
    }

    hud.buildLayoutInto(layoutScratch);

    const std::vector<hud_element_bi> &elements = layoutScratch;
    if (elements.empty())
    {
        if (!emptyPanel)
        {
            ShowWindow(g_hwnd, SW_HIDE);
            emptyPanel = true;
            displayed.clear();
        }
        return;
    }

    int columns = hud.columnsFor(elements);

    curPanelW = layout.panelWidthFor(columns);
    curPanelH = measureLayout(elements) + layout.padBottom;

    int w = (int)(curPanelW + 0.5f);
    int h = (int)(curPanelH + 0.5f);

    if (trace)
        log_bi::write("overlay trace: scale=%d cols=%d panel=%dx%d", hudScale, columns, w, h);

    RECT bounds = {
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    MONITORINFO monitorInfo = {};
    monitorInfo.cbSize = sizeof(monitorInfo);

    HMONITOR monitor = targetMonitor;
    if (!monitor)
    {
        POINT origin = {0, 0};
        monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    }
    if (monitor && GetMonitorInfoW(monitor, &monitorInfo))
        bounds = monitorInfo.rcMonitor;

    POINT ptDst;
    ptDst.x = (corner == CORNER_TOP_RIGHT || corner == CORNER_BOTTOM_RIGHT)
                  ? bounds.right - w - margin
                  : bounds.left + margin;
    ptDst.y = (corner == CORNER_BOTTOM_LEFT || corner == CORNER_BOTTOM_RIGHT)
                  ? bounds.bottom - h - margin
                  : bounds.top + margin;

    frame_bi next;
    next.x = ptDst.x;
    next.y = ptDst.y;
    next.alpha = overlayAlpha;
    next.graphHeight = graphHeightMultiplier;
    for (int i = 0; i < HUD_M_COUNT; ++i)
    {
        const auto &m = hud.metrics[i];
        if (m.show && m.graphed && m.available && m.graph != HUD_G_NONE)
            next.curves[i] = m.series.revision();
    }
    if (previous == next && displayed == elements)
    {
        ForceTopMost();
        return;
    }

    if (!ensureSurface(w, h))
    {
        if (trace)
            log_bi::write("overlay trace: ensureSurface(%d,%d) failed", w, h);
        return;
    }

    // Areole paints straight into the top-down DIB. The Windows compositor
    // expects premultiplied BGRA. Covered text stays opaque while the black
    // backdrop transmits some of the game. Pixels outside the corners stay clear.
    GdiFlush();
    auto *bits = static_cast<ar_u32 *>(dibBits);
    canvas_bi canvas({bits, w, h, surfaceW}, 1);
    for (int y = 0; y < h; ++y)
        std::fill_n(bits + y * surfaceW, w, 0u);
    paintPanel(canvas, elements);
    for (int y = 0; y < h; ++y)
    {
        auto *row = bits + y * surfaceW;
        for (int x = 0; x < w; ++x)
        {
            if (row[x])
            {
                unsigned value = row[x] & 255u;
                unsigned alpha = 216 + (39 * value + 127) / 255;
                row[x] = (row[x] & 0xFFFFFFu) | (alpha << 24);
            }
        }
    }

    POINT ptSrc = {0, 0};
    SIZE size = {panelW, panelH};

    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = (BYTE)overlayAlpha;
    blend.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(NULL);
    if (screenDC)
    {
        BOOL ulwOk = UpdateLayeredWindow(g_hwnd, screenDC, &ptDst, &size,
                                         memDC, &ptSrc, 0, &blend, ULW_ALPHA);
        if (ulwOk)
        {
            displayed.swap(layoutScratch);
            previous = next;
            if (emptyPanel)
            {
                emptyPanel = false;
                ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
            }
        }
        if (trace)
            log_bi::write("overlay trace: ULW pos=%d,%d size=%dx%d ok=%d err=%lu",
                          (int)ptDst.x, (int)ptDst.y, (int)size.cx, (int)size.cy,
                          (int)ulwOk, (unsigned long)(ulwOk ? 0 : GetLastError()));
        ReleaseDC(NULL, screenDC);
    }
    else if (trace)
    {
        log_bi::write("overlay trace: GetDC(NULL) failed");
    }

    ForceTopMost();
}

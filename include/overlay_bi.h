#ifndef OVERLAY_BI_H
#define OVERLAY_BI_H

#include <windows.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <unordered_map>

#include "hud_bi.h"
#include "interfaces_bi.h"

struct hud_layout_bi
{
    float padLeft = 9.0f;
    float padRight = 9.0f;
    float padBottom = 16.0f;

    float padTop = 16.0f;

    float lineHeight = 16.4f;

    float cornerRadius = 10.0f;

    float graphHeight = 50.6f;
    float graphGap = 13.0f;
    float graphStroke = 1.0f;

    float axisStroke = 1.5f;
    float gridStroke = 1.0f;

    int gridDivisions = 10;

    float charAdvance = 223.0f / (float)HUD_MIN_COLUMNS;

    float panelWidthFor(int columns) const
    {
        int c = (std::max)(columns, 1);
        return padLeft + (float)c * charAdvance + padRight;
    }

    float contentWidthFor(int columns) const { return panelWidthFor(columns) - padLeft - padRight; }

    float graphTopNudge = -1.0f;
};

struct hud_theme_bi
{
    D2D1_COLOR_F panel = {0.00f, 0.00f, 0.00f, 0.85f};
    D2D1_COLOR_F white = {1.00f, 1.00f, 1.00f, 1.00f};
    D2D1_COLOR_F blue = {0.51f, 0.63f, 0.76f, 1.00f};
    D2D1_COLOR_F green = {0.64f, 0.75f, 0.55f, 1.00f};
    D2D1_COLOR_F orange = {0.85f, 0.71f, 0.52f, 1.00f};
    D2D1_COLOR_F cyan = {0.55f, 0.73f, 0.74f, 1.00f};
    D2D1_COLOR_F magenta = {0.75f, 0.60f, 0.75f, 1.00f};

    D2D1_COLOR_F red = {0.79f, 0.55f, 0.55f, 1.00f};

    D2D1_COLOR_F bracket = {0.55f, 0.55f, 0.55f, 1.00f};

    D2D1_COLOR_F axis = {0.55f, 0.55f, 0.55f, 1.00f};
    D2D1_COLOR_F grid = {0.34f, 0.34f, 0.34f, 1.00f};
};

class overlay_bi : public IOverlay
{
public:
    using corner_bi = IOverlay::corner_bi;

    overlay_bi();
    ~overlay_bi();
    overlay_bi(const overlay_bi &) = delete;
    overlay_bi &operator=(const overlay_bi &) = delete;

    HWND g_hwnd = NULL;

    bool show_on_screen_display = false;
    bool autoHideOverlay = false;
    bool overlayAutoHidden = false;
    bool clickable = false;
    void updateClickThrough() override;

    corner_bi corner = CORNER_TOP_RIGHT;
    int margin = 20;
    int refreshMs = HUD_SAMPLE_INTERVAL_MS;
    int overlayAlpha = 255;

    void setScale(int percent) override;
    int getScale() const override { return hudScale; }

    hud_bi hud;
    hud_layout_bi layout;
    hud_theme_bi theme;
    float graphHeightMultiplier = 1.0f;

    void CreateOverlayWindow(HINSTANCE hInstance, HWND parentHwnd = NULL) override;
    void DestroyOverlayWindow() override;

    void Render() override;
    float measureLayout(const std::vector<hud_element_bi> &elements) const;

    void UpdatePosition() override;
    void setTargetWindow(HWND target);
    void ForceTopMost() override;

    const D2D1_COLOR_F &resolveColor(hud_color_bi c) const;

    static LRESULT CALLBACK StaticWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

private:
    bool compactTarget = false;
    bool ensureGraphics(bool compact);
    void releaseGraphics();
    bool ensureSurface(int width, int height);
    void releaseSurface();
    bool setupFont();

    void drawLine(const std::string &text, float startColumn, float y, const D2D1_COLOR_F &color);

    void drawOneGraph(hud_graph_id_bi group, float top, float axisY);
    void drawSeries(int index, const hud_series_bi &series, double scaleMax,
                    float top, float axisY, const D2D1_COLOR_F &color);

    ID2D1Factory *pFactory = nullptr;
    ID2D1DCRenderTarget *pRT = nullptr;
    IDWriteFactory *pDWrite = nullptr;
    IDWriteTextFormat *pTextFormat = nullptr;
    ID2D1SolidColorBrush *pBrush = nullptr;

    int hudScale = 100;
    int traceRenders = 0;

    float fontSize = 13.8f;
    float glyphTopOffset = 0.0f;
    float capHeightPx = 0.0f;

    float curPanelW = 241.0f;
    float curPanelH = 181.0f;

    HDC memDC = NULL;
    HBITMAP dib = NULL;
    HBITMAP oldBitmap = NULL;
    void *dibBits = nullptr;
    struct frame_bi
    {
        int x = 0, y = 0, alpha = 0;
        float graphHeight = 0;
        std::array<ULONGLONG, HUD_M_COUNT> curves{};
        bool operator==(const frame_bi &) const = default;
    };
    struct curve_bi
    {
        ULONGLONG revision = 0;
        float right = 0, top = 0, axis = 0;
        double scale = 0;
        ID2D1PathGeometry *path = nullptr;
    };
    void clearCaches();
    std::array<curve_bi, HUD_M_COUNT> curves{};
    std::unordered_map<std::string, IDWriteTextLayout *> textCache;
    std::vector<hud_element_bi> layoutScratch, displayed;
    frame_bi previous;
    bool emptyPanel = false;

    int surfaceW = 0;
    int surfaceH = 0;
    int panelW = 0;
    int panelH = 0;

    DWORD lastTopMostTick = 0;
    HMONITOR targetMonitor = NULL;

    HINSTANCE hInst = NULL;
};

#endif

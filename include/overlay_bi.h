#ifndef OVERLAY_BI_H
#define OVERLAY_BI_H

#include <windows.h>
#include <dwmapi.h>
#include "canvas_bi.h"
#include <string>
#include <vector>
#include <algorithm>
#include <array>

#include "hud_bi.h"
#include "interfaces_bi.h"
#include "editor_bi.h"

struct hud_layout_bi
{
    float padLeft = 9.0f;
    float padRight = 9.0f;
    float padBottom = 9.0f;

    float padTop = 9.0f;

    float lineHeight = 16.4f;

    float cornerRadius = 5.0f;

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
    ink_bi panel{0x000000}, white{0xFFFFFF}, bracket{0xA8A8A8};
    ink_bi blue{0xFAFAFA}, green{0xA3A3A3}, orange{0xDADADA};
    ink_bi cyan{0xC4C4C4}, magenta{0x909090}, red{0xFFFFFF};
    ink_bi axis{0x666666}, grid{0x303030};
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
    int positionX = -1, positionY = -1;
    static constexpr UINT positionSaved = WM_APP + 171;
    void editPosition(bool enabled);
    bool editingPosition() const { return positioning; }
    void setStyle(const editor_bi::style &next);
    const editor_bi::style &style() const { return appearance; }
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

    const ink_bi &resolveColor(hud_color_bi c) const;
    void paintPanel(canvas_bi &canvas, const std::vector<hud_element_bi> &elements);

    static LRESULT CALLBACK StaticWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

private:
    bool ensureSurface(int width, int height);
    void releaseSurface();

    editor_bi::style appearance;
    HWND owner = nullptr;
    bool positioning = false, dragging = false;
    POINT grab{};
    int hudScale = 100;
    int traceRenders = 0;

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
    struct point_bi { float x, y; bool join; };
    struct curve_bi
    {
        ULONGLONG revision = 0;
        float width = 0, height = 0;
        double ceiling = 0;
        std::vector<point_bi> points;
    };
    std::array<curve_bi, HUD_M_COUNT> curves{};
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

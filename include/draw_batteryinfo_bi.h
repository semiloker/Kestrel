#ifndef DRAW_BATTERYINFO_H
#define DRAW_BATTERYINFO_H

#include "canvas_bi.h"
#include <string>
#include <vector>

#include "BatteryInfo.h"
#include "capture_bi.h"
#include "overlay_bi.h"
#include "resource_usage_bi.h"

class draw_batteryinfo_bi
{
public:
    draw_batteryinfo_bi();
    ~draw_batteryinfo_bi() = default;

    draw_batteryinfo_bi(const draw_batteryinfo_bi &) = delete;
    draw_batteryinfo_bi &operator=(const draw_batteryinfo_bi &) = delete;

    enum selected_option
    {
        BATTERY_INFO = 0,
        SETTINGS,
        CAPTURE,
        APPEARANCE,
        ABOUT_ME,
        TAB_COUNT
    };

    enum hit_kind_bi
    {
        HIT_NONE = 0,
        HIT_TAB,
        HIT_SHORTCUT,
        HIT_EDITOR,
        HIT_BEHAVIOR,
        HIT_TOGGLE,
        HIT_ROW_CHIP,
        HIT_GRAPH_CHIP,
        HIT_FORMAT,
        HIT_LABEL,
        HIT_RANGE,
        HIT_RAIL,
        HIT_PRESET,
        HIT_THEME,
        HIT_CORNER,
        HIT_MARGIN,
        HIT_REFRESH,
        HIT_SCALE,
        HIT_MEMUNIT,
        HIT_ALPHA,
        HIT_AUTOHIDE,
        HIT_CAPTURE_RUN,
        HIT_DURATION,
        HIT_COMPARE_MODE,
        HIT_COMPARE_A,
        HIT_COMPARE_B,
        HIT_USERPRESET_APPLY,
        HIT_USERPRESET_SAVE,
        HIT_ACTION,
        HIT_MOVEUP,
        HIT_MOVEDOWN,
        HIT_GRAPHHEIGHT,
        HIT_DRAG, HIT_FONT, HIT_SPACING, HIT_COLOR, HIT_RESETSTYLE,
        HIT_RESETORDER
    };

    enum action_bi
    {
        ACT_NONE = 0,
        ACT_RESTART_ADMIN,
        ACT_OPEN_REPO,
        ACT_OPEN_ISSUES,
        ACT_OPEN_LICENCE,
        ACT_OPEN_LOG,
        ACT_CHECK_UPDATE,
        ACT_DOWNLOAD_UPDATE,
        ACT_INSTALL_UPDATE,
        ACT_ROLLBACK,
        ACT_TOGGLE_CAPTURE,
        ACT_OPEN_CAPTURES,
        ACT_FILTER,
        ACT_LANGUAGE,
        ACT_PROFILES,
        ACT_POSITION, ACT_IMPORT, ACT_EXPORT, ACT_COLOR,
        ACT_SAVE_PROFILE
    };

    struct capture_view_bi
    {
        bool recording = false;
        bool finalizing = false;
        double seconds = 0.0;
        size_t frames = 0;
        double liveFps = 0.0;
        double liveLow1 = 0.0;
        bool liveLow1Valid = false;
        bool hasLast = false;
        bool finalizeFailed = false;
        capture_bi::summary_bi last;
        std::vector<capture_bi::summary_bi> history;
    };

    struct update_view_bi
    {
        int state = 0;
        std::string version;
        std::string message;
        int progress = 0;
        bool backupAvailable = false;
        std::string backupVersion;
    };

    enum settings_group_bi
    {
        GROUP_OVERLAY = 0,
        GROUP_FRAME,
        GROUP_GPU,
        GROUP_CPU,
        GROUP_BATTERY,
        GROUP_MEMORY,
        GROUP_BEHAVIOR,
        GROUP_COUNT
    };

    struct diag_bi
    {
        bool frameTiming = false;
        std::wstring frameReason;
        std::string process;
        bool cpuPower = false;
        std::string gpuName;
        bool battery = false;
        std::string chemistry;
        int threads = 0;
        bool hotkeys = true;
        std::string hotkeyReason;
    };

    struct click_result_bi
    {
        bool handled = false;
        bool needsSave = false;
        bool toggledAutostart = false;
        bool toggledAdmin = false;
        bool refreshChanged = false;
        int action = ACT_NONE;
    };

    struct hit_bi
    {
        rect_bi rect;
        int kind;
        int index;
        bool *state;
    };

    void setTab(selected_option tab);
    bool backToOverlay();
    void profileChanged(const std::string &name, const std::string &game)
    {
        editingProfile = name;
        targetExe = game;
        settingsDirty = true;
    }
    void clampScroll();
    void scrollBy(float amount);

    void clearBackground(canvas_bi *target);

    void sampleOverview(const resource_usage_bi &ru);
    void drawBatteryTab(canvas_bi *target, typography_bi *type, batteryinfo_bi *bi);
    void drawSettingsTab(canvas_bi *target, typography_bi *type,
                         overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi);
    void drawCaptureTab(canvas_bi *target, typography_bi *type,
                        const capture_view_bi &cap);
    float drawRunCard(typography_bi *type, float L, float R, float y,
                      const capture_bi::summary_bi &s, const wchar_t *title);
    void drawAppearanceTab(canvas_bi *target, typography_bi *type, overlay_bi *ov,
                           resource_usage_bi *ru, batteryinfo_bi *bi);
    void drawAboutTab(canvas_bi *target, typography_bi *type, const diag_bi &diag,
                      const update_view_bi &upd);
    void drawTabBar(canvas_bi *target, typography_bi *type, overlay_bi *ov);

    click_result_bi handleClick(POINT cursorPos, overlay_bi *ov,
                                resource_usage_bi *ru, batteryinfo_bi *bi);

    void applyPresetExternal(int preset, overlay_bi *ov, resource_usage_bi *ru,
                             batteryinfo_bi *bi)
    {
        applyPreset(preset, ov, ru, bi);
        settingsDirty = true;
    }

    bool setHover(POINT cursorPos);
    bool clearHover();
    bool isOverInteractive(POINT cursorPos) const;

    bool beginScrollDrag(POINT cursorPos);
    void updateScrollDrag(POINT cursorPos);
    void endScrollDrag();
    bool isScrollDragging() const { return scrollDragging; }

    bool beginGraphHeightDrag(POINT cursorPos, overlay_bi *ov);
    void updateGraphHeightDrag(POINT cursorPos, overlay_bi *ov);
    void endGraphHeightDrag() { graphHeightDragging = false; }
    bool isGraphHeightDragging() const { return graphHeightDragging; }

    bool getNightMode() const { return nightMode; }
    void setNightMode(bool on) { setTheme(on ? THEME_DARK : THEME_LIGHT); }

    enum theme_bi { THEME_DARK, THEME_LIGHT, THEME_COUNT };
    int getTheme() const { return themeIndex; }
    void setTheme(int index);
    static const wchar_t *themeName(int index);

    int getSettingsGroup() const { return settingsGroup; }
    void setSettingsGroup(int g);

    selected_option selectedTab = BATTERY_INFO;

    bool processElevated = true;

    float compareOffset = 0;
    int duration = 0;
    std::string gameFilter;
    bool comparing = false;
    std::string runA, runB, selectedRun;
    std::vector<std::string> renderedFiles;

    std::string userPreset[3];

    std::string captureLayout(overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi) const;
    int colorTarget = -1;
    bool beginMetricDrag(POINT pt);
    bool isMetricDragging() const { return dragMetric >= 0; }
    void updateMetricDrag(POINT pt);
    bool endMetricDrag(overlay_bi *ov);
    bool applyLayout(const std::string &s, overlay_bi *ov, resource_usage_bi *ru,
                     batteryinfo_bi *bi);

    float scrollOffsetY = 0.0f;
    float contentHeight = 0.0f;
    float viewHeight = 0.0f;

    float tabScroll[TAB_COUNT] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};


    struct palette_bi
    {
        ink_bi bg;
        ink_bi surface;
        ink_bi inset;
        ink_bi border;
        ink_bi borderStrong;
        ink_bi text;
        ink_bi muted;
        ink_bi faint;
        ink_bi disabled;
        ink_bi trackOff;
        ink_bi knob;
        ink_bi ok;
        ink_bi warn;
        ink_bi bad;
    };

private:
    struct row_bi
    {
        const wchar_t *label;
        bool *show;
        bool *graph;
        int color;
        bool available;
        const wchar_t *desc;
        int metricId = -1;
    };

    void fillR(float l, float t, float r, float b, const ink_bi &c);
    void fillRR(float l, float t, float r, float b, float radius, const ink_bi &c);
    void strokeRR(float l, float t, float r, float b, float radius,
                  const ink_bi &c, float width);
    void fillEl(float cx, float cy, float radius, const ink_bi &c);
    void line(float x1, float y1, float x2, float y2, const ink_bi &c, float width);
    void txt(font_bi f, float l, float t, float r, float b,
             const ink_bi &c, const std::wstring &s,
             align_bi align = align_bi::left,
             bool clip = false);

    void bar(float l, float t, float w, float h, float fraction, const ink_bi &c);
    void card(float l, float t, float r, float b);
    void eyebrow(typography_bi *type, float x, float y, const std::wstring &s);
    void statCell(typography_bi *type, float x, float y, float w,
                  const std::wstring &label, const std::wstring &value, bool missing);
    void toggle(float x, float y, bool on, bool dimmed);
    void chip(typography_bi *type, float x, float y, float w,
              const std::wstring &label, bool on, bool dimmed);
    void button(typography_bi *type, float x, float y, float w,
                const std::wstring &label, bool primary, bool hot);
    void logoMark(float x, float y, float size);
    void hoverRing(float l, float t, float r, float b, float radius);
    void hoverFill(float l, float t, float r, float b, float radius);

    void pushHit(const rect_bi &rect, int kind, int index, bool *state);
    bool isHovered(int kind, int index) const;
    const hit_bi *findHit(POINT cursorPos) const;

    void beginFrame(canvas_bi *target);
    float contentLeft() const;
    float contentRight() const;

    ink_bi accentText() const;
    ink_bi tint(const ink_bi &c, float alpha) const;
    void navIcon(int page, float x, float y, ink_bi ink);
    float sidebar() const;
    float drawOverview(typography_bi *type, float left, float right, float y);
    hud_series_bi overview[3];
    float headerHeight = 78;
    enum editor_page_bi { EDIT_LAYOUT, EDIT_METRICS, EDIT_SLOTS, EDIT_PREVIEW, EDIT_STYLE };
    editor_page_bi editorPage = EDIT_LAYOUT;
    bool behaviorOpen = false;

    int buildGroupRows(int group, overlay_bi *ov, resource_usage_bi *ru,
                       batteryinfo_bi *bi, std::vector<row_bi> &out) const;
    void applyPreset(int preset, overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi);
    int detectPreset(overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi);
    void snapshotRows(overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi,
                      std::vector<bool> &out) const;
    void restoreRows(overlay_bi *ov, resource_usage_bi *ru, batteryinfo_bi *bi,
                     const std::vector<bool> &in) const;

    void drawOverlayPreview(typography_bi *type, overlay_bi *ov, resource_usage_bi *ru,
                            float l, float t, float r, float b);
    size_bi measureOverlayPanel(overlay_bi *ov) const;
    void drawFooter(typography_bi *type, const std::wstring &text);
    void drawScrollbar();

    ink_bi accentColor;
    palette_bi pal;
    bool nightMode;
    int themeIndex = THEME_DARK;

    int settingsGroup = GROUP_OVERLAY;

    std::string editingProfile, targetExe;
    int expandedMetric = -1;
    int cachedPreset = -1;
    int dragMetric = -1, dropMetric = -1;
    bool settingsDirty = true;
    mutable std::vector<row_bi> rowScratch;
    mutable std::vector<hud_element_bi> panelScratch;
    float previewScale = 1.0f;

    canvas_bi *rt = nullptr;

    float viewWidth = 0.0f;

    int hoverKind = HIT_NONE;
    int hoverIndex = -1;

    rect_bi scrollThumbRect{};
    float scrollTrackTop = 0.0f;
    float scrollTrackHeight = 0.0f;
    float scrollThumbHeight = 0.0f;
    bool footerActive = false;
    bool scrollActive = false;
    bool scrollDragging = false;
    bool graphHeightDragging = false;
    rect_bi graphSliderTrack = {0.0f, 0.0f, 0.0f, 0.0f};
    float dragStartY = 0.0f;
    float dragStartOffset = 0.0f;

    std::vector<hit_bi> hits;
};

#endif

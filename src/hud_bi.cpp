#include "hud_bi.h"

#include <dwmapi.h>
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <cmath>

bool hud_parseMetricOrder(const std::string &text, std::vector<int> &out)
{
    out.clear();
    if (text.empty())
        return true;

    bool seen[HUD_M_COUNT] = {};
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t comma = text.find(',', pos);
        std::string token = (comma == std::string::npos)
            ? text.substr(pos) : text.substr(pos, comma - pos);

        while (!token.empty() && std::isspace((unsigned char)token.front()))
            token.erase(token.begin());
        while (!token.empty() && std::isspace((unsigned char)token.back()))
            token.pop_back();

        int id = -1;
        std::from_chars_result parsed = std::from_chars(
            token.data(), token.data() + token.size(), id);
        if (token.empty() || parsed.ec != std::errc() ||
            parsed.ptr != token.data() + token.size() ||
            id < 0 || id >= HUD_M_COUNT || seen[id])
        {
            out.clear();
            return false;
        }

        seen[id] = true;
        out.push_back(id);
        if (comma == std::string::npos)
            break;
        pos = comma + 1;
    }

    for (int id = 0; id < HUD_M_COUNT; ++id)
    {
        if (!seen[id])
            out.push_back(id);
    }
    return true;
}

hud_series_bi::hud_series_bi(size_t capacity)
    : data(capacity > 0 ? capacity : 1),
      head(0),
      count(0),
      curValue(0.0),
      minValue(0.0),
      maxValue(0.0)
{
    scratch.reserve(data.size());
}

void hud_series_bi::reset()
{
    head = 0;
    count = 0;
    sampled = gap = false;
    ++version;
    curValue = 0.0;
    minValue = 0.0;
    maxValue = 0.0;
}

size_t hud_series_bi::slot(size_t i) const
{
    return (head + data.size() - count + i) % data.size();
}

void hud_series_bi::recompute()
{
    minValue = maxValue = curValue = count ? at(count - 1) : 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        double v = at(i);
        minValue = (std::min)(minValue, v);
        maxValue = (std::max)(maxValue, v);
    }
}

void hud_series_bi::advance(ULONGLONG now, unsigned interval)
{
    if (now < clock)
        reset();
    if (count && now != clock)
    {
        gap = gap || !sampled || now - clock > 2ull * interval + 50;
        ++version;
    }
    sampled = false;
    clock = now;
    timed = true;
    bool expired = false;
    while (count && now - data[slot(0)].tick >= HUD_WINDOW_MS)
    {
        const double v = at(0);
        expired |= v == minValue || v == maxValue;
        --count;
    }
    if (expired)
        recompute();
}

void hud_series_bi::push(double value)
{
    if (!std::isfinite(value))
        return;
    // Coalesce clicks and timer messages sharing the same sampling interval.
    bool replace = timed && count && !gap && clock - data[slot(count - 1)].tick < 25;
    size_t index = replace ? slot(count - 1) : head;
    bool rescan = (replace || count == data.size()) &&
                  (data[index].value == minValue || data[index].value == maxValue);
    bool join = replace ? data[index].join : !gap;
    data[index] = {value, clock, join};
    gap = false;
    sampled = true;
    ++version;
    if (!replace)
    {
        head = (head + 1) % data.size();
        if (count < data.size())
            ++count;
    }
    curValue = value;
    if (rescan || count == 1)
        recompute();
    else
    {
        minValue = (std::min)(minValue, value);
        maxValue = (std::max)(maxValue, value);
    }
}

float hud_series_bi::position(size_t i) const
{
    return 1.0f - (float)(clock - data[slot(i)].tick) / HUD_WINDOW_MS;
}

bool hud_series_bi::connected(size_t i) const
{
    return i > 0 && i < count && data[slot(i)].join;
}

void hud_bi::beginTick(ULONGLONG now, unsigned interval)
{
    for (auto &m : metrics)
        m.series.advance(now, interval);
}

void hud_bi::resetFrames()
{
    for (int i : {HUD_M_FPS, HUD_M_PRE, HUD_M_GPUMS})
    {
        metrics[i].series.reset();
        metrics[i].available = false;
    }
    low1Valid = low01Valid = efficiencyValid = false;
    bottleneck = BOUND_UNKNOWN;
}

double hud_series_bi::percentile(double p) const
{
    if (count == 0)
        return 0.0;

    scratch.resize(count);
    for (size_t i = 0; i < count; ++i)
        scratch[i] = at(i);

    if (p < 0.0)
        p = 0.0;
    if (p > 1.0)
        p = 1.0;

    size_t idx = (size_t)(p * (double)(count - 1));

    std::nth_element(scratch.begin(), scratch.begin() + idx, scratch.end());
    return scratch[idx];
}

double hud_series_bi::at(size_t i) const
{
    if (i >= count)
        return 0.0;

    return data[slot(i)].value;
}

size_t hud_display_width(const std::string &utf8)
{
    size_t cells = 0;
    for (size_t i = 0; i < utf8.size(); ++i)
        if (((unsigned char)utf8[i] & 0xC0) != 0x80)
            ++cells;
    return cells;
}

// std::format pads to a byte count, which under-pads any field holding a
// multi-byte character such as the degree sign.
static std::string padCells(const std::string &text, size_t cells)
{
    size_t width = hud_display_width(text);
    if (width >= cells)
        return text;
    return text + std::string(cells - width, ' ');
}

hud_bi::hud_bi()
    : deviceName("Unknown GPU"),
      resolution("[0x0]"),
      scaleLine("1.0x"),
      refreshLine("60Hz"),
      apiLabel("-"),
      memUsedGB(0.0),
      memTotalGB(0.0)
{
    metrics[HUD_M_FPS].label = "FPS:";
    metrics[HUD_M_FPS].unit = "";
    metrics[HUD_M_FPS].color = HUD_COLOR_WHITE;
    metrics[HUD_M_FPS].graph = HUD_G_FPS;
    metrics[HUD_M_FPS].show = true;
    metrics[HUD_M_FPS].graphed = true;

    metrics[HUD_M_PRE].label = "PRE:";
    metrics[HUD_M_PRE].unit = "ms";
    metrics[HUD_M_PRE].color = HUD_COLOR_BLUE;
    metrics[HUD_M_PRE].graph = HUD_G_MS;
    metrics[HUD_M_PRE].show = true;
    metrics[HUD_M_PRE].graphed = true;

    metrics[HUD_M_GPUMS].label = "GPU:";
    metrics[HUD_M_GPUMS].unit = "ms";
    metrics[HUD_M_GPUMS].color = HUD_COLOR_RED;
    metrics[HUD_M_GPUMS].graph = HUD_G_MS;
    metrics[HUD_M_GPUMS].show = true;
    metrics[HUD_M_GPUMS].graphed = true;

    metrics[HUD_M_CPU].label = "CPU:";
    metrics[HUD_M_CPU].unit = "%";
    metrics[HUD_M_CPU].color = HUD_COLOR_BLUE;
    metrics[HUD_M_CPU].graph = HUD_G_PERCENT;
    metrics[HUD_M_CPU].graphed = true;

    metrics[HUD_M_GPU].label = "GPU:";
    metrics[HUD_M_GPU].unit = "%";
    metrics[HUD_M_GPU].color = HUD_COLOR_GREEN;
    metrics[HUD_M_GPU].graph = HUD_G_PERCENT;
    metrics[HUD_M_GPU].graphed = true;

    metrics[HUD_M_RAM].label = "RAM:";
    metrics[HUD_M_RAM].unit = "%";
    metrics[HUD_M_RAM].color = HUD_COLOR_MAGENTA;
    metrics[HUD_M_RAM].graph = HUD_G_MEMORY;
    metrics[HUD_M_RAM].graphed = true;

    metrics[HUD_M_CPUW].label = "CPU:";
    metrics[HUD_M_CPUW].unit = "W";
    metrics[HUD_M_CPUW].color = HUD_COLOR_ORANGE;
    metrics[HUD_M_CPUW].graph = HUD_G_POWER;
    metrics[HUD_M_CPUW].show = true;

    metrics[HUD_M_GPUW].label = "GPU:";
    metrics[HUD_M_GPUW].unit = "W";
    metrics[HUD_M_GPUW].color = HUD_COLOR_CYAN;
    metrics[HUD_M_GPUW].graph = HUD_G_POWER;
    metrics[HUD_M_GPUW].show = false;

    metrics[HUD_M_COMMIT].label = "CMT:";
    metrics[HUD_M_COMMIT].unit = "%";
    metrics[HUD_M_COMMIT].color = HUD_COLOR_GREEN;
    metrics[HUD_M_COMMIT].graph = HUD_G_MEMORY;
    metrics[HUD_M_COMMIT].graphed = true;

    metrics[HUD_M_BATTERYD].label = "BAT:";
    metrics[HUD_M_BATTERYD].unit = "W";
    metrics[HUD_M_BATTERYD].color = HUD_COLOR_CYAN;
    metrics[HUD_M_BATTERYD].graph = HUD_G_BATTERY;
    metrics[HUD_M_BATTERYD].show = false;
    metrics[HUD_M_BATTERYD].graphed = true;

    metrics[HUD_M_NETDOWN].label = "DW:";
    metrics[HUD_M_NETDOWN].unit = "KB/s";
    metrics[HUD_M_NETDOWN].color = HUD_COLOR_CYAN;
    metrics[HUD_M_NETDOWN].graph = HUD_G_NONE;
    metrics[HUD_M_NETDOWN].show = false;

    metrics[HUD_M_NETUP].label = "UP:";
    metrics[HUD_M_NETUP].unit = "KB/s";
    metrics[HUD_M_NETUP].color = HUD_COLOR_MAGENTA;
    metrics[HUD_M_NETUP].graph = HUD_G_NONE;
    metrics[HUD_M_NETUP].show = false;

    metrics[HUD_M_DISK].label = "DSK:";
    metrics[HUD_M_DISK].unit = "%";
    metrics[HUD_M_DISK].color = HUD_COLOR_ORANGE;
    metrics[HUD_M_DISK].graph = HUD_G_NONE;
    metrics[HUD_M_DISK].show = false;

    metrics[HUD_M_CPUTEMP].label = "CPU:";
    metrics[HUD_M_CPUTEMP].unit = "°C";
    metrics[HUD_M_CPUTEMP].color = HUD_COLOR_ORANGE;
    metrics[HUD_M_CPUTEMP].graph = HUD_G_TEMP;
    metrics[HUD_M_CPUTEMP].show = false;
    metrics[HUD_M_CPUTEMP].graphed = true;

    metrics[HUD_M_GPUTEMP].label = "GPU:";
    metrics[HUD_M_GPUTEMP].unit = "°C";
    metrics[HUD_M_GPUTEMP].color = HUD_COLOR_RED;
    metrics[HUD_M_GPUTEMP].graph = HUD_G_TEMP;
    metrics[HUD_M_GPUTEMP].show = false;
    metrics[HUD_M_GPUTEMP].graphed = true;

    metrics[HUD_M_BATTEMP].label = "BAT:";
    metrics[HUD_M_BATTEMP].unit = "°C";
    metrics[HUD_M_BATTEMP].color = HUD_COLOR_GREEN;
    metrics[HUD_M_BATTEMP].graph = HUD_G_TEMP;
    metrics[HUD_M_BATTEMP].show = false;
    metrics[HUD_M_BATTEMP].graphed = true;

    metrics[HUD_M_GPUFAN].label = "GPU:";
    metrics[HUD_M_GPUFAN].unit = "RPM";
    metrics[HUD_M_GPUFAN].color = HUD_COLOR_WHITE;
    metrics[HUD_M_GPUFAN].graph = HUD_G_NONE;
    metrics[HUD_M_GPUFAN].show = false;
}

void hud_bi::initStaticInfo(const std::string &adapterName)
{
    deviceName = adapterName.empty() ? "Unknown GPU" : adapterName;

    size_t maxName = 0;
    if (resolution.size() + 1 < HUD_MAX_COLUMNS)
        maxName = HUD_MAX_COLUMNS - resolution.size() - 1;

    if (deviceName.size() > maxName)
        deviceName.resize(maxName);
}

void hud_bi::setApi(const char *name)
{
    apiLabel = (name && *name) ? name : "-";
}

void hud_bi::updateForeground(HWND foreground)
{
    HMONITOR mon = MonitorFromWindow(foreground ? foreground : GetDesktopWindow(),
                                     MONITOR_DEFAULTTOPRIMARY);

    DWORD now = GetTickCount();
    bool monitorStale = (mon != cachedMonitor) || (cachedMonitorTick == 0) ||
                        ((now - cachedMonitorTick) > 2000);

    if (monitorStale)
    {
        cachedMonitor = mon;
        cachedMonitorTick = now;

        MONITORINFOEXA mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);

        cachedMonW = GetSystemMetrics(SM_CXSCREEN);
        cachedMonH = GetSystemMetrics(SM_CYSCREEN);

        if (mon && GetMonitorInfoA(mon, &mi))
        {
            cachedMonW = mi.rcMonitor.right - mi.rcMonitor.left;
            cachedMonH = mi.rcMonitor.bottom - mi.rcMonitor.top;
        }

        BOOL dwmOn = FALSE;
        cachedDwmOn = SUCCEEDED(DwmIsCompositionEnabled(&dwmOn)) && dwmOn;

        DEVMODEA dm;
        ZeroMemory(&dm, sizeof(dm));
        dm.dmSize = sizeof(dm);

        const char *deviceForMode = (mon && mi.szDevice[0]) ? mi.szDevice : NULL;

        unsigned long hz = 60;
        if (EnumDisplaySettingsA(deviceForMode, ENUM_CURRENT_SETTINGS, &dm) &&
            dm.dmDisplayFrequency > 1)
        {
            hz = (unsigned long)dm.dmDisplayFrequency;
        }

        if (hz != cachedHz || refreshLine.empty())
        {
            cachedHz = hz;
            refreshLine = std::format("[{}Hz]", hz);
        }
    }

    long monW = cachedMonW;
    long monH = cachedMonH;

    long winW = monW;
    long winH = monH;

    RECT client;
    if (foreground && GetClientRect(foreground, &client))
    {
        long w = client.right - client.left;
        long h = client.bottom - client.top;
        if (w > 0 && h > 0)
        {
            winW = w;
            winH = h;
        }
    }

    bool composited = cachedDwmOn;

    if (composited && foreground)
    {
        RECT wr;
        if (GetWindowRect(foreground, &wr) &&
            (wr.right - wr.left) >= monW && (wr.bottom - wr.top) >= monH)
        {
            composited = false;
        }
    }

    if (winW != cachedWinW || winH != cachedWinH)
    {
        cachedWinW = winW;
        cachedWinH = winH;

        resolution = std::format("[{}x{}]", winW, winH);
    }

    double scale = (monW > 0) ? (double)winW / (double)monW : 1.0;

    if (scale != cachedScale || composited != cachedComposited ||
        apiLabel != cachedApiLabel || scaleLine.empty())
    {
        cachedScale = scale;
        cachedComposited = composited;
        cachedApiLabel = apiLabel;

        scaleLine = std::format("{:.2f}x {} {}",
                                scale,
                                composited ? "Composited" : "Direct",
                                apiLabel);
    }
}

void hud_bi::setMemory(double usedGB, double totalGB)
{
    memUsedGB = usedGB;
    memTotalGB = totalGB;
}

void hud_bi::clearExtraRows()
{
    extraRows.clear();
}

void hud_bi::addExtraRow(const std::string &label, const std::string &value)
{
    extra_row_bi row;
    row.left = label.substr(0, HUD_MAX_COLUMNS);

    size_t used = hud_display_width(row.left);
    size_t room = (used + 1 < HUD_MAX_COLUMNS) ? (HUD_MAX_COLUMNS - used - 1) : 0;
    row.right = value.substr(0, room);

    extraRows.push_back(row);
}

bool hud_bi::graphHasContent(hud_graph_id_bi g) const
{
    for (int i = 0; i < HUD_M_COUNT; ++i)
    {
        const hud_metric_bi &m = metrics[i];
        if (m.graph == g && m.show && m.graphed && m.series.size() > 0)
            return true;
    }
    return false;
}

double hud_bi::graphScale(hud_graph_id_bi group) const
{
    if (group == HUD_G_PERCENT || group == HUD_G_MEMORY)
        return 100.0;
    double peak = 0;
    for (const auto &m : metrics)
        if (m.graph == group && m.show && m.graphed && m.available)
            peak = (std::max)(peak, m.series.maximum());
    if (group == HUD_G_TEMP && peak <= 100)
        return 100.0;
    double headroom = (std::max)(1.0, peak * 1.2);
    double step = std::pow(10.0, std::floor(std::log10(headroom)));
    return std::ceil(headroom / step) * step;
}

int hud_bi::columns() const
{
    std::vector<hud_element_bi> layout;
    buildLayoutInto(layout);
    return columnsFor(layout);
}

int hud_bi::columnsFor(const std::vector<hud_element_bi> &layout) const
{
    // Reserve enough digits for 999.99 even while FPS is missing.
    size_t widest = 6;
    for (const auto &el : layout)
        if (el.kind == HUD_EL_GRAPH)
            widest = HUD_MIN_COLUMNS;

    for (size_t i = 0; i < layout.size(); ++i)
    {
        if (layout[i].kind != HUD_EL_ROW)
            continue;

        const hud_row_bi &r = layout[i].row;
        size_t need = hud_display_width(r.left) + hud_display_width(r.right);

        if (!r.left.empty() && !r.right.empty())
            need += 1;

        if (need > widest)
            widest = need;
    }

    if (widest > HUD_MAX_COLUMNS)
        widest = HUD_MAX_COLUMNS;

    return (int)widest;
}

static std::string formatFixed(double value, int decimals)
{
    double v = value;

    if (decimals <= 0)
        return std::format("{:.0f}", v);
    if (decimals == 1)
        return std::format("{:.1f}", v);
    return std::format("{:.2f}", v);
}

static std::string fmtLeft(const char *label, const char *value, const char *unit)
{
    return std::format("{:<4} {:>6} {}", label, value, padCells(unit, 2));
}

static std::string fmtLeftNum(const char *label, double value, int decimals, const char *unit)
{
    return fmtLeft(label, formatFixed(value, decimals).c_str(), unit);
}

static std::string fmtRight(const char *a, const char *b)
{
    return std::format("[{:>6} {:>6}]", a, b);
}

static std::string fmtRightPhrase(const char *phrase)
{
    return std::format("[{:>13}]", phrase);
}

static std::string fmtRightTotalPct(double total, int decimals, double percent)
{
    std::string text = formatFixed(total, decimals);

    if (percent > 999.9)
        percent = 999.9;
    if (percent < 0.0)
        percent = 0.0;

    return std::format("[{:>6} {:5.1f}%]", text, percent);
}

static std::string metricNumber(const hud_metric_bi &m, double value)
{
    if (!m.available || !m.series.size())
        return "-";
    std::string_view unit(m.unit);
    int digits = unit == "RPM" ? 0 : (unit == "KB/s" || unit == "°C") ? 1 : 2;
    return formatFixed(value, digits);
}

static std::string formatMetricLeft(const hud_metric_bi &m)
{
    auto value = metricNumber(m, m.series.current());
    if (!m.showLabel)
        return *m.unit ? value + " " + m.unit : value;
    return fmtLeft(m.label, value.c_str(), m.unit);
}

static std::string formatMetricRight(const hud_metric_bi &m)
{
    if (!m.showRange)
        return {};
    return fmtRight(metricNumber(m, m.series.minimum()).c_str(), metricNumber(m, m.series.maximum()).c_str());
}

static hud_element_bi &nextElement(std::vector<hud_element_bi> &out, size_t &n)
{
    if (n >= out.size())
        out.resize(n + 1);

    return out[n++];
}

static void pushRow(std::vector<hud_element_bi> &out, size_t &n, const std::string &left,
                    const std::string &right, hud_color_bi color)
{
    hud_element_bi &el = nextElement(out, n);
    el.kind = HUD_EL_ROW;
    el.row.left = left;
    el.row.right = right;
    el.row.color = color;
}

std::vector<hud_element_bi> hud_bi::buildLayout() const
{
    std::vector<hud_element_bi> out;
    buildLayoutInto(out);
    return out;
}

std::vector<int> hud_bi::orderedIds() const
{
    if (!metricOrder.empty()) return metricOrder;
    std::vector<int> ids;
    ids.reserve(HUD_M_COUNT);
    for (int group = 0; group < HUD_G_COUNT; ++group)
        for (int i = 0; i < HUD_M_COUNT; ++i)
            if (metrics[i].graph == group) ids.push_back(i);
    for (int i = 0; i < HUD_M_COUNT; ++i)
        if (metrics[i].graph == HUD_G_NONE) ids.push_back(i);
    return ids;
}

void hud_bi::buildLayoutInto(std::vector<hud_element_bi> &out) const
{
    size_t n = 0;

    // Build the natural order once. A dragged metric may cross graph groups.
    static const auto natural = hud_bi().orderedIds();
    const auto &ids = metricOrder.empty() ? natural : metricOrder;
    int last[HUD_G_COUNT]{};
    for (int i : ids)
        if (i >= 0 && i < HUD_M_COUNT && metrics[i].show && metrics[i].graph != HUD_G_NONE)
            last[metrics[i].graph] = i;

    if (capturing)
    {
        int mins = (int)(captureSeconds / 60.0);
        int secs = (int)captureSeconds % 60;

        std::string clock = std::format("{}:{:02d}", mins, secs);
        std::string frames = std::format("{}", (unsigned)captureFrames);

        pushRow(out, n, fmtLeft("REC:", clock.c_str(), ""),
                fmtRight(frames.c_str(), "frames"), HUD_COLOR_RED);
    }

    if (showCpuName && !cpuName.empty())
        pushRow(out, n, cpuName, "", HUD_COLOR_WHITE);

    if (showCpuArch && !cpuArch.empty())
        pushRow(out, n, "ARCH: " + cpuArch, "", HUD_COLOR_WHITE);

    if (showDevice)
        pushRow(out, n, deviceName, resolution, HUD_COLOR_WHITE);

    if (showDisplay)
        pushRow(out, n, scaleLine, refreshLine, HUD_COLOR_WHITE);

    for (int i : ids)
    {
        if (i < 0 || i >= HUD_M_COUNT) continue;
        const auto &m = metrics[i];
        auto group = m.graph;
        if (i == HUD_M_DISK)
        {
            if (showDisk && diskAvailable)
            {
                const char *label = metrics[HUD_M_DISK].showLabel ? "DSK:" : "";
                if (diskTotalGB > 0.0)
                    pushRow(out, n, fmtLeftNum(label, diskUsedGB, 1, "GB"),
                            fmtRightTotalPct(diskTotalGB, 1, (diskUsedGB / diskTotalGB) * 100.0),
                            HUD_COLOR_ORANGE);
                else
                    pushRow(out, n, fmtLeftNum(label, diskUsedGB, 1, "GB"),
                            fmtRight("-", "-"), HUD_COLOR_ORANGE);
            }
            continue;
        }
        if ((i == HUD_M_NETDOWN || i == HUD_M_NETUP) ? !showNetwork : !m.show)
            continue;

        {
            pushRow(out, n, formatMetricLeft(m), formatMetricRight(m), m.color);

            if (i == HUD_M_FPS && showLows)
            {
                std::string one = (m.available && low1Valid)
                    ? formatFixed(low1PercentFps, 1) : "-";

                std::string tenth = (m.available && low01Valid)
                    ? formatFixed(low01PercentFps, 1) : "-";

                pushRow(out, n, fmtLeft("LOW:", "1/0.1", "%"),
                        fmtRight(one.c_str(), tenth.c_str()), HUD_COLOR_WHITE);
            }

            if (i == HUD_M_FPS && showBottleneck)
            {
                bool known = m.available && bottleneck != BOUND_UNKNOWN;
                hud_color_bi tone = HUD_COLOR_WHITE;
                const char *phrase = "-";

                switch (bottleneck)
                {
                case BOUND_GPU:
                    phrase = "GPU bound";
                    tone = HUD_COLOR_GREEN;
                    break;
                case BOUND_CPU:
                    phrase = "CPU bound";
                    tone = HUD_COLOR_BLUE;
                    break;
                case BOUND_MIXED:
                    phrase = "balanced";
                    break;
                default:
                    break;
                }

                if (known)
                    pushRow(out, n, fmtLeftNum("BND:", bottleneckRatio * 100.0, 0, "%"),
                            fmtRightPhrase(phrase), tone);
                else
                    pushRow(out, n, fmtLeft("BND:", "-", ""),
                            fmtRightPhrase(phrase), HUD_COLOR_WHITE);
            }

            if (i == HUD_M_CPUW && showEfficiency)
            {
                std::string left = efficiencyValid
                    ? fmtLeftNum("EFF:", efficiencyFpsPerWatt, 2, "")
                    : fmtLeft("EFF:", "-", "");

                pushRow(out, n, left, fmtRightPhrase("frames per W"), HUD_COLOR_ORANGE);
            }
        }

        if (group != HUD_G_NONE && i == last[group] && graphHasContent(group))
        {
            hud_element_bi &el = nextElement(out, n);
            el.kind = HUD_EL_GRAPH;
            el.graph = group;
            el.row.left.clear();
            el.row.right.clear();
        }
    }

    if (showMem)
    {
        if (memTotalGB > 0.0)
            pushRow(out, n, fmtLeftNum("MEM:", memUsedGB, 2, "GB"),
                    fmtRightTotalPct(memTotalGB, 2, (memUsedGB / memTotalGB) * 100.0),
                    HUD_COLOR_WHITE);
        else
            pushRow(out, n, fmtLeftNum("MEM:", memUsedGB, 2, "GB"),
                    fmtRight("-", "-"), HUD_COLOR_WHITE);
    }

    if (showVram)
    {
        if (vramAvailable)
        {
            if (vramTotalMB > 0.0)
                pushRow(out, n, fmtLeftNum("VRM:", vramUsedMB, 0, "MB"),
                        fmtRightTotalPct(vramTotalMB, 0,
                                         (vramUsedMB / vramTotalMB) * 100.0),
                        HUD_COLOR_GREEN);
            else
                pushRow(out, n, fmtLeftNum("VRM:", vramUsedMB, 0, "MB"),
                        fmtRight("-", "-"), HUD_COLOR_GREEN);
        }
        else
        {
            pushRow(out, n, fmtLeft("VRM:", "-", "MB"),
                    fmtRight("-", "-"), HUD_COLOR_GREEN);
        }
    }

    if (showChargerDeficit && chargerDeficit)
    {
        pushRow(out, n, fmtLeftNum("CHG:", chargerDeficitW, 1, "W"),
                fmtRightPhrase("charger short"), HUD_COLOR_RED);
    }

    for (size_t i = 0; i < extraRows.size(); ++i)
        pushRow(out, n, extraRows[i].left, extraRows[i].right, HUD_COLOR_WHITE);

    out.resize(n);
}

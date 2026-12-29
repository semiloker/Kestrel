#ifndef CAPTURE_COMPARE_BI_H
#define CAPTURE_COMPARE_BI_H

#include "capture_bi.h"
#include <array>
#include <cmath>
#include <optional>

namespace capture_compare_bi
{
    using value = std::optional<double>;
    enum metric { SECONDS, FPS, LOW1, LOW01, STUTTERS, CPU_W, CPU_WH, EFFICIENCY, BATTERY_W, COUNT };
    using values = std::array<value, COUNT>;

    inline values metrics(const capture_bi::summary_bi &s)
    {
        values out{};
        if (s.seconds > 0)
            out[SECONDS] = s.seconds;
        if (s.frames && s.avgFps > 0)
            out[FPS] = s.avgFps;
        if (s.low1Valid)
            out[LOW1] = s.low1Fps;
        if (s.low01Valid)
            out[LOW01] = s.low01Fps;
        if (s.frames > 1 && s.seconds > 0)
            out[STUTTERS] = s.stutters * 60.0 / s.seconds;
        if (s.packageValid)
            out[CPU_W] = s.avgPackageW;
        if (s.energyValid && s.energyWh > 0)
        {
            out[CPU_WH] = s.energyWh;
            if (s.frames)
                out[EFFICIENCY] = s.frames / s.energyWh;
        }
        if (s.batteryDrawW > 0)
            out[BATTERY_W] = s.batteryDrawW;
        for (auto &v : out)
            if (v && !std::isfinite(*v))
                v.reset();
        return out;
    }

    inline value difference(value a, value b)
    {
        if (!a || !b || !std::isfinite(*b - *a))
            return {};
        return *b - *a;
    }
}

#endif

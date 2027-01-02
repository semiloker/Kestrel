#pragma once

#include <algorithm>

namespace sampling_bi
{
    enum sensor : unsigned
    {
        cpu = 1, gpu = 2, power = 4, ram = 8, vram = 16,
        thermal = 32, disk = 64, network = 128, all = 255
    };

    struct plan
    {
        unsigned sensors;
        int sampleMs;
        int refreshMs;
    };

    inline plan schedule(unsigned hud, int requested, bool visible, bool preview,
                         bool overview, bool diagnostics, bool recording)
    {
        unsigned sensors = visible || preview ? hud : 0u;
        if (overview) sensors |= cpu | gpu | ram;
        if (diagnostics) sensors |= cpu | gpu | power | thermal;
        if (preview) sensors |= thermal | power;
        if (recording) sensors = all;
        int interval = requested;
        if (!visible && !recording)
            interval = (std::max)(requested, preview ? 150 : 500);
        return {sensors, visible || preview || recording ? 250 : 1000, interval};
    }
}

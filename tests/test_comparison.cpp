#include <catch2/catch_test_macros.hpp>
#include "capture_compare_bi.h"

TEST_CASE("Comparison keeps CPU and battery measurements separate", "[comparison]")
{
    using namespace capture_compare_bi;
    capture_bi::summary_bi s;
    s.seconds = 30;
    s.stutters = 3;
    s.frames = 1800;
    s.avgFps = 60;
    s.avgPackageW = 15;
    s.packageValid = true;
    s.energyWh = 0.125;
    s.energyValid = true;
    s.batteryDrawW = 28;
    auto a = metrics(s);
    CHECK(a[STUTTERS] == 6);
    CHECK(a[CPU_W] == 15);
    CHECK(a[BATTERY_W] == 28);
    CHECK(a[EFFICIENCY] == 14400);
    s.seconds = 60;
    s.stutters = 0;
    s.frames = 3000;
    s.avgFps = 50;
    auto b = metrics(s);
    CHECK(difference(a[STUTTERS], b[STUTTERS]) == -6);
    CHECK(difference(a[FPS], b[FPS]) == -10);
    CHECK_FALSE(difference(a[LOW1], b[LOW1]));
}

TEST_CASE("Incomplete captures do not manufacture data", "[comparison]")
{
    using namespace capture_compare_bi;
    capture_bi::summary_bi s;
    s.frames = 200;
    s.energyValid = true;
    auto result = metrics(s);
    CHECK_FALSE(result[LOW01]);
    CHECK_FALSE(result[EFFICIENCY]);
    CHECK_FALSE(result[STUTTERS]);
    CHECK_FALSE(result[BATTERY_W]);
}

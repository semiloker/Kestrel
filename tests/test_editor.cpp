#include <catch2/catch_test_macros.hpp>
#include "editor_bi.h"
#include "sampling_bi.h"

TEST_CASE("Dragging crosses unit groups and leaves a single plot per group", "[editor]")
{
    hud_bi hud;
    hud.showLows = hud.showDevice = hud.showDisplay = hud.showMem = false;
    for (auto &m : hud.metrics) m.show = false;
    for (int id : {HUD_M_FPS, HUD_M_CPU, HUD_M_GPU})
    {
        hud.metrics[id].show = hud.metrics[id].graphed = true;
        hud.push((hud_metric_id_bi)id, 40);
    }
    auto order = hud.orderedIds();
    REQUIRE(editor_bi::move(order, HUD_M_GPU, HUD_M_FPS));
    CHECK_FALSE(editor_bi::move(order, -1, HUD_M_CPU));
    hud.metricOrder = order;
    auto layout = hud.buildLayout();
    REQUIRE(layout.size() >= 5);
    CHECK(layout[0].row.left.find("GPU") != std::string::npos);
    CHECK(layout[1].row.left.find("FPS") != std::string::npos);
    CHECK(layout[2].graph == HUD_G_FPS);
    CHECK(layout[3].row.left.find("CPU") != std::string::npos);
    CHECK(layout[4].graph == HUD_G_PERCENT);
}

TEST_CASE("A preset validates all fields before changing the active layout", "[editor]")
{
    editor_bi::preset a, b;
    a.flags = std::vector<bool>(90);
    a.flags[4] = true;
    a.appearance.spacing = 6;
    a.appearance.font = 130;
    a.appearance.colors[3] = 0xbeef01;
    a.order = hud_bi().orderedIds();
    std::string data = a.encode();
    REQUIRE(b.parse(data, 90));
    CHECK(b.flags == a.flags);
    CHECK(b.appearance == a.appearance);
    CHECK(b.order == a.order);
    CHECK_FALSE(b.parse(data + ",1", 90));
    CHECK_FALSE(b.parse(data.substr(0, data.size() - 1), 90));
    CHECK_FALSE(b.parse("999999999999999:1", 90));
    CHECK_FALSE(b.parse("3:01x", 3));
    CHECK_FALSE(b.parse("3:011|150,8|", 3));
    CHECK_FALSE(b.parse(std::string(4100, '1'), 90));
    CHECK(b.encode() == data);
    REQUIRE(b.parse("3:010", 3));
    CHECK_FALSE(b.extended);
    REQUIRE(b.parse("3:101", 3 + 2 * HUD_M_COUNT));
    CHECK_FALSE(b.extended);
}

TEST_CASE("Relative positions clamp edges and oversized windows", "[editor]")
{
    using namespace editor_bi;
    CHECK(offset(-25, -1, true, 20) == 0);
    CHECK(offset(250, 5000, false, 30) == 125);
    CHECK(-1920 + offset(1600, 10000, false, 30) == -320);
    CHECK(offset(250, -1, true, 30) == 220);
    CHECK(fraction(-40, 800) == 0);
    CHECK(fraction(850, 800) == 10000);
    CHECK(fraction(40, 0) == 0);
}

TEST_CASE("Sampling demand separates preview, idle, game and capture", "[performance]")
{
    using namespace sampling_bi;
    auto idle = schedule(all, 50, false, false, false, false, false);
    CHECK(idle.sensors == 0);
    CHECK(idle.refreshMs == 500);
    CHECK(schedule(0, 50, false, false, true, false, false).sensors == (cpu | gpu | ram));
    CHECK(schedule(0, 50, true, false, false, false, false).sensors == 0);
    CHECK(schedule(gpu, 50, true, false, false, false, false).sensors == gpu);
    CHECK(schedule(0, 50, false, true, false, false, false).refreshMs == 150);
    auto capture = schedule(0, 50, false, false, false, false, true);
    CHECK(capture.sensors == all);
    CHECK(capture.sampleMs == 250);
    CHECK(capture.refreshMs == 50);
}

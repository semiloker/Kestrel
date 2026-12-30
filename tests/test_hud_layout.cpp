#include <catch2/catch_test_macros.hpp>
#include "hud_bi.h"

static hud_bi blank()
{
    hud_bi h;
    for (auto &m : h.metrics)
        m.show = false;
    h.showDevice = h.showDisplay = h.showMem = h.showLows = false;
    return h;
}

TEST_CASE("Each sensor has one row and a range in the same units", "[hud]")
{
    auto h = blank();
    h.metrics[HUD_M_GPUFAN].show = true;
    h.push(HUD_M_GPUFAN, 1850);
    auto rows = h.buildLayout();
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].row.left.find("1850 RPM") != std::string::npos);
    CHECK(rows[0].row.right.find("1850") != std::string::npos);
    h.metrics[HUD_M_GPUFAN].show = false;
    h.showNetwork = true;
    h.push(HUD_M_NETDOWN, 12500);
    rows = h.buildLayout();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].row.left.find("12500.0") != std::string::npos);
    h.metrics[HUD_M_NETDOWN].show = true;
    CHECK(h.buildLayout().size() == 2);
    h.showNetwork = false;
    h.metrics[HUD_M_BATTERYD].show = true;
    h.push(HUD_M_BATTERYD, 18.5);
    rows = h.buildLayout();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].kind == HUD_EL_ROW);
    CHECK(rows[1].kind == HUD_EL_GRAPH);
}

TEST_CASE("Graphs use 24 seconds of elapsed time at every UI rate", "[hud]")
{
    for (unsigned dt : {30, 50, 100, 250, 500, 2000})
    {
        hud_series_bi s;
        for (unsigned t = 0; t <= HUD_WINDOW_MS; t += dt)
        {
            s.advance(t, dt);
            s.push(t);
        }
        CHECK(s.minimum() == dt);
        CHECK(s.maximum() == HUD_WINDOW_MS);
        CHECK(s.position(0) < 0.09f);
        s.advance(24000 + dt, dt);
        s.advance(24000 + 2 * dt, dt);
        s.push(50);
        CHECK_FALSE(s.connected(s.size() - 1));
        s.advance(60000, dt);
        CHECK(s.size() == 0);
    }
}

TEST_CASE("A target switch clears frame data without dropping system data", "[hud]")
{
    auto h = blank();
    h.push(HUD_M_FPS, 144);
    h.push(HUD_M_GPUMS, 5);
    h.push(HUD_M_CPU, 82);
    h.resetFrames();
    CHECK(h.metrics[HUD_M_FPS].series.size() == 0);
    CHECK_FALSE(h.metrics[HUD_M_GPUMS].available);
    CHECK(h.metrics[HUD_M_CPU].series.current() == 82);
}

TEST_CASE("Labels and ranges are independent and FPS alone has stable width", "[hud]")
{
    auto h = blank();
    auto &fps = h.metrics[HUD_M_FPS];
    fps.show = true;
    fps.graphed = false;
    h.push(HUD_M_FPS, 59.94);
    for (bool label : {false, true})
        for (bool range : {false, true})
        {
            fps.showLabel = label;
            fps.showRange = range;
            auto rows = h.buildLayout();
            REQUIRE(rows.size() == 1);
            CHECK(rows[0].row.left.starts_with("FPS:") == label);
            CHECK(rows[0].row.right.empty() == !range);
        }
    fps.showLabel = fps.showRange = false;
    CHECK(h.buildLayout().at(0).row.left == "59.94");
    CHECK(h.columns() == 6);
    h.push(HUD_M_FPS, 120);
    CHECK(h.columns() == 6);
    h.metrics[HUD_M_CPU].show = true;
    CHECK(h.buildLayout().at(1).row.left.starts_with("CPU:"));
    CHECK(h.graphScale(HUD_G_PERCENT) == 100);
}

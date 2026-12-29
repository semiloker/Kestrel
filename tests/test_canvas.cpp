#include <catch2/catch_test_macros.hpp>
#include "canvas_bi.h"

TEST_CASE("Scaled overlay previews respect the clip and row stride", "[canvas]")
{
    constexpr int stride = 68, height = 48;
    constexpr ar_u32 guard = 0xff112233;
    std::vector<ar_u32> pixels(stride * (height + 2), guard);
    canvas_bi root({pixels.data() + stride, 64, height, stride}, 2);
    CHECK(root.size().width == 32);
    CHECK(root.size().height == 24);

    auto preview = root.view({3, 2, 28, 20}, 0.5f);
    preview.clear(ink_bi(0));
    const ink_bi white(0xffffff);
    preview.line(-20, -20, 70, 38, 1.5f, white);
    preview.line(5, 80, 5, -4, 2, white);
    preview.fill({-3, -3, 80, 50}, 5, white, 1);
    preview.mark(-4, -5, 24, white);
    preview.text({1, 5, 90, 22}, L"FPS · Кадры · 帧率", {12}, white);
    preview.view({-5, -5, 4, 4}, 1).clear(white);

    bool outsideIntact = true;
    for (int y = -1; y <= height; ++y)
        for (int x = 0; x < stride; ++x)
            if (y < 4 || y >= 40 || x < 6 || x >= 56)
                outsideIntact &= pixels[(y + 1) * stride + x] == guard;
    CHECK(outsideIntact);
    CHECK(pixels[5 * stride + 6] == white.packed());
    CHECK(pixels[8 * stride + 9] == white.packed());
}

TEST_CASE("Areole measures and draws localized UI text", "[canvas]")
{
    std::vector<ar_u32> pixels(300 * 40);
    canvas_bi canvas({pixels.data(), 300, 40, 300}, 1);
    for (const auto *label : {L"Overview", L"Настройки", L"界面语言"})
    {
        canvas.clear(ink_bi(0));
        CHECK(canvas.measure(label, {16}) > 0);
        canvas.text({0, 0, 300, 40}, label, {16}, ink_bi(0xffffff));
        bool drew = false;
        for (auto pixel : pixels)
            drew |= pixel != ink_bi(0).packed();
        CHECK(drew);
    }
}

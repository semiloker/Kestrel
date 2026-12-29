#include <catch2/catch_test_macros.hpp>
#include "i18n_bi.h"

TEST_CASE("Embedded packs survive repeated language switches without loose files", "[i18n]")
{
    for (int i = 0; i < 10; ++i)
    {
        i18n_bi::load("ru", false);
        CHECK(std::wstring(i18n_bi::tr("tab.settings", L"Overlay")) == L"Оверлей");
        CHECK(std::wstring(i18n_bi::trf("capture.frames", L"%u frames")) == L"Кадров — %u");
        i18n_bi::load("zh", false);
        CHECK(std::wstring(i18n_bi::tr("language.title", L"Interface language")) == L"界面语言");
        CHECK(std::wstring(i18n_bi::tr("tab.appearance", L"Settings")) == L"设置");
        i18n_bi::load("en", false);
        CHECK(std::wstring(i18n_bi::tr("tab.settings", L"Overlay")) == L"Overlay");
    }
}

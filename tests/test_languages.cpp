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

TEST_CASE("All registered packs contain localized UI and compatible format strings", "[i18n]")
{
    auto choices = i18n_bi::available(false);
    REQUIRE(choices.size() >= 14);
    for (const auto &option : choices)
    {
        if (option.code == "auto" || option.code == "en")
            continue;
        CAPTURE(option.code);
        i18n_bi::load(option.code, false);
        CHECK_FALSE(option.title.empty());
        CHECK(*i18n_bi::tr("language.title", L"") != 0);
        CHECK(std::wstring(i18n_bi::trf("capture.frames", L"%u")) != L"%u");
        CHECK(*i18n_bi::tr("editor.style", L"") != 0);
    }
    i18n_bi::load("en");
}

TEST_CASE("Windows locale matching respects script, region and priority", "[i18n]")
{
    CHECK(i18n_bi::matchLocale("uk-UA") == "uk");
    CHECK(i18n_bi::matchLocale("pt_BR") == "pt-BR");
    CHECK(i18n_bi::matchLocale("es-MX") == "es");
    CHECK(i18n_bi::matchLocale("zh-Hans-CN") == "zh");
    CHECK(i18n_bi::matchLocale("zh-Hant-TW").empty());
    CHECK(i18n_bi::matchLocale("en-GB") == "en");
    CHECK(i18n_bi::matchLocale("xx").empty());
}

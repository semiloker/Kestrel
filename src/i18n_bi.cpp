#include "i18n_bi.h"
#include "paths_bi.h"
#include "logger_bi.h"

#include <windows.h>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <map>
#include <cstdio>

namespace
{
    std::map<std::string, std::wstring> g_table;
    std::string g_lang = "en";

    struct pack { int id; const char *code; const wchar_t *title; };
    constexpr pack builtins[] = {
#define KESTREL_LANG(id, code, title, file) {id, code, title},
#include "languages.def"
#undef KESTREL_LANG
    };

    bool validLanguageTag(const std::string &tag)
    {
        if (tag.empty() || tag.size() > 32)
            return false;

        for (unsigned char c : tag)
        {
            bool allowed = (c >= 'a' && c <= 'z') ||
                           (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') ||
                           c == '-' || c == '_';
            if (!allowed)
                return false;
        }
        return true;
    }

    void trim(std::string &s)
    {
        size_t b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) { s.clear(); return; }
        size_t e = s.find_last_not_of(" \t\r\n");
        s = s.substr(b, e - b + 1);
    }

    // \n -> newline, \\ -> \  (values are single-line in the file but multi-line
    // in the UI, e.g. command-link buttons).
    std::string unescape(const std::string &s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '\\' && i + 1 < s.size())
            {
                char n = s[++i];
                out += (n == 'n') ? '\n' : n;
            }
            else
                out += s[i];
        }
        return out;
    }

    void parse(std::istream &input)
    {
        std::string s;
        while (std::getline(input, s))
        {
            if (s.starts_with("\xEF\xBB\xBF"))
                s.erase(0, 3);
            trim(s);
            if (s.empty() || s[0] == '#')
                continue;
            size_t eq = s.find('=');
            if (eq == std::string::npos)
                continue;
            std::string key = s.substr(0, eq);
            std::string val = s.substr(eq + 1);
            trim(key);
            trim(val);
            if (!key.empty())
                g_table[key] = paths_bi::utf8ToWide(unescape(val));
        }
    }

    bool parseFile(const std::wstring &path)
    {
        FILE *f = _wfopen(path.c_str(), L"rb");
        if (!f)
            return false;
        std::string bytes(512 * 1024 + 1, '\0');
        size_t n = fread(bytes.data(), 1, bytes.size(), f);
        bool ok = n < bytes.size() && !ferror(f);
        fclose(f);
        if (!ok)
            return false;
        bytes.resize(n);
        std::istringstream input(std::move(bytes));
        parse(input);
        return true;
    }

    bool embedded(int id)
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
        if (!res)
            return false;
        HGLOBAL handle = LoadResource(nullptr, res);
        auto bytes = handle ? static_cast<const char *>(LockResource(handle)) : nullptr;
        if (!bytes)
            return false;
        std::istringstream input(std::string(bytes, SizeofResource(nullptr, res)));
        parse(input);
        return !g_table.empty();
    }

    std::string windowsLanguage()
    {
        ULONG count = 0, length = 0;
        GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &length);
        std::wstring names(length, L'\0');
        if (length && GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names.data(), &length))
        {
            for (const wchar_t *p = names.c_str(); *p; p += wcslen(p) + 1)
            {
                auto code = i18n_bi::matchLocale(paths_bi::wideToUtf8(p));
                if (!code.empty())
                    return code;
            }
        }
        return "en";
    }
}

std::string i18n_bi::matchLocale(std::string tag)
{
    std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) {
        return c == '_' ? '-' : (char)std::tolower(c);
    });
    auto primary = tag.substr(0, tag.find('-'));
    if (primary == "en") return primary;
    if (primary == "pt") return "pt-BR";
    if (primary == "zh" && tag != "zh" && tag != "zh-cn" && tag != "zh-sg" &&
        tag != "zh-hans" && !tag.starts_with("zh-hans-"))
        return {};
    for (const auto &entry : builtins)
        if (primary == entry.code)
            return entry.code;
    return {};
}

std::vector<i18n_bi::choice> i18n_bi::available(bool allowExternal)
{
    std::vector<choice> result{{"auto", name("auto")}, {"en", name("en")}};
    for (const auto &entry : builtins)
        result.push_back({entry.code, entry.title});
    if (allowExternal)
    {
        auto exe = paths_bi::exePathWide();
        auto dir = exe.substr(0, exe.find_last_of(L"\\/") + 1);
        for (const auto &pattern : {dir + L"*.lang", paths_bi::inDataDirWide(L"*.lang")})
        {
            WIN32_FIND_DATAW info{};
            HANDLE file = FindFirstFileW(pattern.c_str(), &info);
            if (file == INVALID_HANDLE_VALUE)
                continue;
            do
            {
                std::wstring title(info.cFileName);
                if (title.size() <= 5 || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                    info.nFileSizeHigh || info.nFileSizeLow > 512 * 1024)
                    continue;
                title.resize(title.size() - 5);
                auto code = paths_bi::wideToUtf8(title);
                if (validLanguageTag(code) && _stricmp(code.c_str(), "example") != 0 &&
                    std::none_of(result.begin(), result.end(), [&](const choice &c) {
                        return _stricmp(c.code.c_str(), code.c_str()) == 0;
                    }))
                    result.push_back({code, title});
            } while (FindNextFileW(file, &info));
            FindClose(file);
        }
    }
    std::sort(result.begin() + 2, result.end(), [](auto &a, auto &b) { return a.code < b.code; });
    return result;
}

void i18n_bi::load(const std::string &lang, bool allowExternal)
{
    g_table.clear();
    g_lang = lang.empty() ? "en" : lang;

    if (!validLanguageTag(g_lang))
    {
        log_bi::write("i18n: rejected invalid language tag");
        g_lang = "en";
    }

    std::string code = g_lang == "auto" ? windowsLanguage() : g_lang;
    if (code == "en")
        return;  // inline fallbacks

    std::string file = code + ".lang";
    std::wstring wideFile = paths_bi::utf8ToWide(file);
    if (wideFile.empty())
    {
        log_bi::write("i18n: language tag is not valid UTF-8");
        g_lang = "en";
        return;
    }

    // Do not let the old ZIP's loose zh.lang shadow the updated pack.
    // User overrides for built-ins belong in the data directory.
    for (const auto &entry : builtins)
    {
        if (code != entry.code || !embedded(entry.id))
            continue;
        if (allowExternal)
            parseFile(paths_bi::inDataDirWide(wideFile.c_str()));
        return;
    }

    if (!allowExternal)
        return;
    std::wstring exe = paths_bi::exePathWide();
    size_t slash = exe.find_last_of(L"\\/");
    bool loaded = false;
    if (slash != std::wstring::npos)
        loaded = parseFile(exe.substr(0, slash + 1) + wideFile);

    if (!loaded)
        loaded = parseFile(paths_bi::inDataDirWide(wideFile.c_str()));

    if (loaded)
        log_bi::write("i18n: loaded language '%s' (%u strings)",
                      g_lang.c_str(), (unsigned)g_table.size());
    else
        log_bi::write("i18n: no '%s' file found, using English", file.c_str());
}

const std::string &i18n_bi::language()
{
    return g_lang;
}

const wchar_t *i18n_bi::name(const std::string &code)
{
    if (code == "auto") return i18n_bi::tr("language.auto", L"Use Windows language");
    for (const auto &entry : builtins)
        if (code == entry.code)
            return entry.title;
    if (code == "en") return L"English";
    return L"";
}

const wchar_t *i18n_bi::tr(const char *key, const wchar_t *fallback)
{
    std::map<std::string, std::wstring>::const_iterator it = g_table.find(key);
    if (it != g_table.end() && !it->second.empty())
        return it->second.c_str();
    return fallback;
}

const wchar_t *i18n_bi::trf(const char *key, const wchar_t *fallback)
{
    std::map<std::string, std::wstring>::iterator it = g_table.find(key);
    if (it == g_table.end() || it->second.empty())
        return fallback;
    if (formatCompatible(it->second.c_str(), fallback))
        return it->second.c_str();

    // Erased so a bad entry logs once instead of once per frame.
    log_bi::write("i18n: '%s' does not match the English format, using English", key);
    g_table.erase(it);
    return fallback;
}

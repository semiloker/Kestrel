#include "i18n_bi.h"
#include "paths_bi.h"
#include "logger_bi.h"

#include <windows.h>
#include <sstream>
#include "resource_bi.h"
#include <map>
#include <cstdio>

namespace
{
    std::map<std::string, std::wstring> g_table;
    std::string g_lang = "en";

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
                std::wstring_view tag(p);
                if (tag == L"ru" || tag.starts_with(L"ru-"))
                    return "ru";
                if (tag == L"zh" || tag == L"zh-CN" || tag == L"zh-SG" || tag.starts_with(L"zh-Hans"))
                    return "zh";
                if (tag == L"en" || tag.starts_with(L"en-"))
                    break;
            }
        }
        return "en";
    }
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
    if ((code == "zh" && embedded(IDR_LANG_ZH)) || (code == "ru" && embedded(IDR_LANG_RU)))
    {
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
    if (code == "ru") return L"Русский";
    if (code == "zh") return L"简体中文";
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

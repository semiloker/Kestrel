#include "language_picker_bi.h"
#include "canvas_bi.h"
#include "dpi_bi.h"
#include "i18n_bi.h"
#include "paths_bi.h"

#include <algorithm>
#include <windowsx.h>
#include <shlwapi.h>
#include <commctrl.h>

namespace
{
    struct picker
    {
        std::vector<i18n_bi::choice> all = i18n_bi::available();
        std::vector<int> rows;
        std::wstring query;
        std::string result;
        window_buffer_bi buffer;
        int selected = 0, top = 0, visible = 8;
        HWND search = nullptr;
        HFONT font = nullptr;
        HBRUSH field = nullptr;
        ~picker()
        {
            if (font) DeleteObject(font);
            if (field) DeleteObject(field);
        }
        bool dark = true;
        float scale = 1;

        void filter()
        {
            rows.clear();
            selected = top = 0;
            for (int i = 0; i < (int)all.size(); ++i)
            {
                const auto &item = all[i];
                wchar_t english[128]{};
                auto code = paths_bi::utf8ToWide(item.code);
                GetLocaleInfoEx(code.c_str(), LOCALE_SENGLISHLANGUAGENAME, english, 128);
                auto label = item.title + L" " + code + L" " + english;
                if (query.empty() || StrStrIW(label.c_str(), query.c_str()))
                {
                    if (query.empty() && item.code == i18n_bi::language())
                        selected = (int)rows.size();
                    rows.push_back(i);
                }
            }
            move(0);
        }

        void move(int delta)
        {
            selected = std::clamp(selected + delta, 0, (std::max)(0, (int)rows.size() - 1));
            top = std::clamp(top, selected - visible + 1, selected);
        }

        void paint(HWND window)
        {
            PAINTSTRUCT ps{};
            auto dc = BeginPaint(window, &ps);
            if (buffer.resize(window))
            {
                auto c = buffer.canvas(scale);
                float right = c.size().width - 12;
                typography_bi font;
                ink_bi bg(dark ? 0x101010 : 0xffffff), fg(dark ? 0xfafafa : 0x101010);
                ink_bi muted(dark ? 0xaaaaaa : 0x555555);
                c.clear(bg);
                c.fill({12, 12, right, 48}, 6, muted, 1);
                for (int i = top; i < (int)rows.size() && i < top + visible; ++i)
                {
                    float y = 56.f + (i - top) * 34;
                    const auto &item = all[rows[i]];
                    if (i == selected)
                        c.fill({12, y, right, y + 33}, 5, fg);
                    c.text({22, y, right - 82, y + 33}, item.title, font.strong,
                           i == selected ? bg : fg, align_bi::left, true);
                    c.text({right - 80, y, right - 10, y + 33}, paths_bi::utf8ToWide(item.code),
                           font.small, i == selected ? bg : muted, align_bi::right, true);
                }
                if ((int)rows.size() > visible)
                {
                    float unit = 34.f * visible / (float)rows.size();
                    c.fill({right + 4, 56 + unit * top, right + 7, 56 + unit * (top + visible)}, 1, muted);
                }
                buffer.present(dc);
            }
            EndPaint(window, &ps);
        }

        static LRESULT CALLBACK keys(HWND window, UINT msg, WPARAM key, LPARAM param, UINT_PTR, DWORD_PTR)
        {
            if (msg == WM_KEYDOWN && (key == VK_UP || key == VK_DOWN))
                return SendMessageW(GetParent(window), msg, key, param);
            if (msg == WM_GETDLGCODE && (key == VK_UP || key == VK_DOWN))
                return DLGC_WANTALLKEYS;
            return DefSubclassProc(window, msg, key, param);
        }

        static INT_PTR CALLBACK events(HWND window, UINT msg, WPARAM key, LPARAM param)
        {
            auto self = reinterpret_cast<picker *>(GetWindowLongPtrW(window, DWLP_USER));
            if (msg == WM_INITDIALOG)
            {
                self = reinterpret_cast<picker *>(param);
                SetWindowLongPtrW(window, DWLP_USER, param);
                SetWindowTextW(window, i18n_bi::tr("language.title", L"Interface language"));
                self->scale = dpi_bi::scaleForWindow(window);
                RECT owner{}, client{}, outer{};
                GetWindowRect(GetParent(window), &owner);
                GetClientRect(window, &client);
                GetWindowRect(window, &outer);
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                GetMonitorInfoW(MonitorFromWindow(GetParent(window), MONITOR_DEFAULTTONEAREST), &mi);
                auto r = mi.rcWork;
                int dy = outer.bottom - outer.top - client.bottom;
                self->visible = std::clamp((int)(((r.bottom - r.top - dy) / self->scale - 68) / 34), 1, 10);
                int w = (int)(360 * self->scale) + outer.right - outer.left - client.right;
                int h = (int)((68 + 34 * self->visible) * self->scale) + dy;
                int x = (owner.left + owner.right - w) / 2, y = (owner.top + owner.bottom - h) / 2;
                SetWindowPos(window, nullptr, (std::max)(r.left, (std::min)((LONG)x, r.right - w)),
                             (std::max)(r.top, (std::min)((LONG)y, r.bottom - h)), w, h, SWP_NOZORDER);
                // Use a focused edit control for IME composition, paste and
                // accessibility. Areole draws the filtered choices.
                float s = self->scale;
                self->field = CreateSolidBrush(self->dark ? RGB(16, 16, 16) : RGB(255, 255, 255));
                self->search = CreateWindowExW(0, L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_TABSTOP |
                    ES_AUTOHSCROLL, (int)(23 * s), (int)(20 * s), (int)(314 * s), (int)(22 * s),
                    window, (HMENU)101, GetModuleHandleW(nullptr), nullptr);
                self->font = CreateFontW((int)(-15 * s), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                SendMessageW(self->search, WM_SETFONT, (WPARAM)self->font, TRUE);
                SendMessageW(self->search, EM_SETLIMITTEXT, 64, 0);
                SendMessageW(self->search, EM_SETCUEBANNER, TRUE, (LPARAM)i18n_bi::tr("language.search", L"Search languages"));
                SetWindowSubclass(self->search, keys, 1, 0);
                self->filter();
                SetFocus(self->search);
                return FALSE;
            }
            if (!self) return FALSE;
            switch (msg)
            {
            case WM_ERASEBKGND: return TRUE;
            case WM_PAINT: self->paint(window); return TRUE;
            case WM_CTLCOLOREDIT:
                SetTextColor((HDC)key, self->dark ? RGB(250, 250, 250) : RGB(16, 16, 16));
                SetBkColor((HDC)key, self->dark ? RGB(16, 16, 16) : RGB(255, 255, 255));
                return (INT_PTR)self->field;
            case WM_MOUSEWHEEL:
                self->move(GET_WHEEL_DELTA_WPARAM(key) > 0 ? -3 : 3);
                break;
            case WM_LBUTTONDOWN:
            {
                int y = (int)(GET_Y_LPARAM(param) / self->scale) - 56;
                int index = self->top + y / 34;
                if (y < 0 || y >= self->visible * 34 || index >= (int)self->rows.size())
                    return TRUE;
                self->selected = index;
                self->result = self->all[self->rows[index]].code;
                EndDialog(window, IDOK);
                return TRUE;
            }
            case WM_KEYDOWN:
                if (key == VK_UP || key == VK_DOWN)
                    self->move(key == VK_UP ? -1 : 1);
                else if (key == VK_ESCAPE || key == VK_RETURN)
                    SendMessageW(window, WM_COMMAND, key == VK_RETURN ? IDOK : IDCANCEL, 0);
                else return FALSE;
                break;
            case WM_COMMAND:
                if (LOWORD(key) == 101 && HIWORD(key) == EN_CHANGE)
                {
                    wchar_t input[65]{};
                    GetWindowTextW(self->search, input, 65);
                    self->query = input;
                    self->filter();
                    break;
                }
                if (LOWORD(key) == IDOK && !self->rows.empty())
                    self->result = self->all[self->rows[self->selected]].code;
                else if (LOWORD(key) != IDCANCEL)
                    return FALSE;
                EndDialog(window, LOWORD(key));
                return TRUE;
            default: return FALSE;
            }
            InvalidateRect(window, nullptr, FALSE);
            return TRUE;
        }
    };
}

std::string chooseLanguage(HWND parent, bool dark)
{
    struct alignas(4) { DLGTEMPLATE dlg; WORD menu, cls, title; } layout{};
    layout.dlg.style = WS_POPUP | WS_CLIPCHILDREN | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
    layout.dlg.cx = 200;
    layout.dlg.cy = 200;
    picker p;
    p.dark = dark;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &layout.dlg, parent, picker::events,
                            reinterpret_cast<LPARAM>(&p));
    return p.result;
}

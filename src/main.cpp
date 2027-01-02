#include "main.h"
#include "resource_bi.h"
#include "autostart_bi.h"
#include "logger_bi.h"
#include "paths_bi.h"
#include "dpi_bi.h"
#include "app_identity_bi.h"
#include "settings_bi.h"
#include "i18n_bi.h"
#include "language_picker_bi.h"

#include <commctrl.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <cmath>
#include <cwchar>
#include <format>
#include <set>

const char win_bi::szClassName[] = APP_WINDOW_CLASS;

#define WINDOW_DIP_W 550
#define WINDOW_DIP_H 460

namespace
{
    bool commandLineHasFlag(const wchar_t *flag)
    {
        int argc = 0;
        LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!argv)
            return false;

        bool found = false;
        for (int i = 1; i < argc; ++i)
        {
            if (wcscmp(argv[i], flag) == 0)
            {
                found = true;
                break;
            }
        }
        LocalFree(argv);
        return found;
    }

    bool primaryInstanceIsRunning()
    {
        HANDLE mutex = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE,
                                  APP_MUTEX_NAME_WIDE);
        if (!mutex)
            return false;

        DWORD wait = WaitForSingleObject(mutex, 0);
        bool running = wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED;
        if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            ReleaseMutex(mutex);
        CloseHandle(mutex);
        return running;
    }

    bool waitForRestartParent(int *exitCode)
    {
        int argc = 0;
        LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!argv)
        {
            log_bi::writeErr(GetLastError(), "restart: cannot parse command line");
            *exitCode = 2;
            return false;
        }

        DWORD parentPid = 0;
        bool found = false;
        bool valid = true;

        for (int i = 1; i < argc; ++i)
        {
            if (wcscmp(argv[i], APP_RESTART_WAIT_ARG_WIDE) != 0)
                continue;

            if (found || i + 1 >= argc || !argv[i + 1][0])
            {
                valid = false;
                break;
            }

            unsigned long long parsed = 0;
            const wchar_t *value = argv[++i];
            for (const wchar_t *p = value; *p; ++p)
            {
                if (*p < L'0' || *p > L'9')
                {
                    valid = false;
                    break;
                }
                parsed = parsed * 10 + static_cast<unsigned long long>(*p - L'0');
                if (parsed > MAXDWORD)
                {
                    valid = false;
                    break;
                }
            }

            if (!valid || parsed == 0)
                break;

            parentPid = static_cast<DWORD>(parsed);
            found = true;
        }

        LocalFree(argv);

        if (!valid)
        {
            log_bi::write("restart: invalid --wait-for-pid argument");
            *exitCode = 2;
            return false;
        }
        if (!found)
            return true;

        HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, parentPid);
        if (!parent)
        {
            DWORD error = GetLastError();
            if (error == ERROR_INVALID_PARAMETER)
                return true;  // The previous process already exited.

            log_bi::writeErr(error, "restart: cannot open previous process");
            *exitCode = 3;
            return false;
        }

        log_bi::write("restart: waiting for process %lu to exit",
                      static_cast<unsigned long>(parentPid));
        DWORD wait = WaitForSingleObject(parent, 60000);
        CloseHandle(parent);

        if (wait != WAIT_OBJECT_0)
        {
            if (wait == WAIT_FAILED)
                log_bi::writeErr(GetLastError(), "restart: wait failed");
            else
                log_bi::write("restart: previous process did not exit in time");
            *exitCode = 3;
            return false;
        }

        return true;
    }

    bool handleSettingsCommandLine(int *exitCode)
    {
        int argc = 0;
        LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!argv)
            return false;

        bool handled = false;
        int result = 0;

        for (int i = 1; i < argc; ++i)
        {
            bool exporting = wcscmp(argv[i], L"--export-settings") == 0;
            bool importing = wcscmp(argv[i], L"--import-settings") == 0;
            if (!exporting && !importing)
                continue;

            handled = true;
            if (i + 1 >= argc || !argv[i + 1][0])
            {
                log_bi::write("settings: command requires a file path");
                result = 2;
                break;
            }

            if (importing && primaryInstanceIsRunning())
            {
                log_bi::write(
                    "settings: close the running Kestrel instance before importing");
                result = 3;
                break;
            }

            settings_bi settings;
            bool ok = false;

            if (exporting)
            {
                if (auto load = settings.load(); !load.ok())
                {
                    log_bi::write("settings: %s", load.error().c_str());
                }
                else
                {
                    ok = settings.exportJson(argv[i + 1]);
                }
            }
            else
            {
                ok = settings.importJson(argv[i + 1]);
                if (ok)
                {
                    auto save = settings.save();
                    ok = save.ok();
                    if (!ok)
                        log_bi::write("settings: %s", save.error().c_str());
                }
            }

            log_bi::write("settings %s: %s",
                          exporting ? "export" : "import",
                          ok ? "OK" : "FAILED");
            result = ok ? 0 : 1;
            break;
        }

        LocalFree(argv);
        if (handled)
            *exitCode = result;
        return handled;
    }

    bool launchReplacement(const std::wstring &exe)
    {
        if (exe.empty())
            return false;

        std::wstring commandLine = L"\"" + exe + L"\"";
        std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back(L'\0');

        STARTUPINFOW startup = {};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process = {};
        BOOL created = CreateProcessW(
            exe.c_str(), mutableCommand.data(), NULL, NULL, FALSE, 0,
            NULL, NULL, &startup, &process);
        if (!created)
            return false;

        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    }

    bool restoreAfterLaunchFailure(win_bi::restart_request_bi request,
                                   const std::wstring &exe)
    {
        std::wstring staged = update_bi::stagedPath();
        std::wstring backup = update_bi::backupPath();
        if (exe.empty() || staged.empty() || backup.empty())
            return false;

        if (request == win_bi::RESTART_UPDATED)
        {
            if (!MoveFileExW(exe.c_str(), staged.c_str(),
                             MOVEFILE_REPLACE_EXISTING))
            {
                return false;
            }
            if (!MoveFileExW(backup.c_str(), exe.c_str(),
                             MOVEFILE_REPLACE_EXISTING))
            {
                MoveFileExW(staged.c_str(), exe.c_str(),
                            MOVEFILE_REPLACE_EXISTING);
                return false;
            }
            return true;
        }

        if (request == win_bi::RESTART_ROLLED_BACK)
        {
            if (!MoveFileExW(exe.c_str(), backup.c_str(),
                             MOVEFILE_REPLACE_EXISTING))
            {
                return false;
            }
            if (!MoveFileExW(staged.c_str(), exe.c_str(),
                             MOVEFILE_REPLACE_EXISTING))
            {
                MoveFileExW(backup.c_str(), exe.c_str(),
                            MOVEFILE_REPLACE_EXISTING);
                return false;
            }
            return true;
        }

        return false;
    }
}

win_bi::win_bi(HINSTANCE hInstance) : hInstance(hInstance), hwnd(NULL)
{
}

win_bi::~win_bi()
{
    if (restartGuard != INVALID_HANDLE_VALUE)
    {
        CloseHandle(restartGuard);
        restartGuard = INVALID_HANDLE_VALUE;
    }
}

HANDLE win_bi::takeRestartGuard()
{
    HANDLE guard = restartGuard;
    restartGuard = INVALID_HANDLE_VALUE;
    return guard;
}

bool win_bi::Register()
{
    hAppIcon = (HICON)LoadImageA(hInstance, MAKEINTRESOURCEA(IDI_APPICON),
                                 IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    hAppIconSmall = (HICON)LoadImageA(hInstance, MAKEINTRESOURCEA(IDI_APPICON),
                                      IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);

    if (!hAppIcon)
    {
        log_bi::writeErr(GetLastError(), "icon: LoadImage from resources failed");
        hAppIcon = LoadIcon(NULL, IDI_APPLICATION);
    }
    if (!hAppIconSmall)
        hAppIconSmall = hAppIcon;

    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = 0;
    wc.lpfnWndProc = win_bi::WndProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = hAppIcon;
    wc.hIconSm = hAppIconSmall;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszMenuName = NULL;
    wc.lpszClassName = szClassName;

    return RegisterClassEx(&wc) != 0;
}

bool win_bi::Create(int nCmdShow, bool startInTray)
{
    bi_bi.reset(new batteryinfo_bi());
    draw_bibi_bi.reset(new draw_batteryinfo_bi());
    ru_bi.reset(new resource_usage_bi());
    ov_bi.reset(new overlay_bi());

    ov_bi->hud.initStaticInfo(ru_bi->gpuInfo.gpuName);

    // First run == no settings file yet (load() does not create one).
    std::wstring settingsPath = paths_bi::inDataDirWide(L"settings.ini");
    firstRun_ = !settingsPath.empty() &&
                GetFileAttributesW(settingsPath.c_str()) == INVALID_FILE_ATTRIBUTES;

    if (auto r = settings.load(); !r.ok())
        log_bi::write("settings: %s", r.error().c_str());
    settings.applyTo(ru_bi.get(), ov_bi.get(), draw_bibi_bi.get(), bi_bi.get());

    // Fill global defaults once, before applying sparse overrides from older INIs.
    settings.collectFrom(ru_bi.get(), ov_bi.get(), draw_bibi_bi.get(), bi_bi.get());
    i18n_bi::load(settings.getString("ui.language", firstRun_ ? "auto" : "en"));

    draw_bibi_bi->duration = capture_bi::validDuration(settings.getInt("capture.duration", 0));
    batteryHistory.setEnabled(settings.getBool("battery.history", true));
    batteryHistory.setIntervalMinutes(settings.getInt("battery.historyMinutes", 5));

    updater.reset(new update_bi());

    etwTrace.reset(new etw_bi());

    int fbProv = settings.getInt("etw.fallbackProvider", -1);
    int fbId = settings.getInt("etw.fallbackEventId", 0);
    if (fbProv >= 0 && fbProv < etw_bi::PROV_COUNT && fbId > 0)
        etwTrace->setFallbackSource((etw_bi::provider_bi)fbProv, (unsigned)fbId);

    etwTrace->setDeepCensus(settings.getBool("etw.deepCensus", false));

    etwTrace->start();

    bool frameDataOk = etwTrace->running();
    ov_bi->hud.metrics[HUD_M_FPS].available = frameDataOk;
    ov_bi->hud.metrics[HUD_M_PRE].available = frameDataOk;
    ov_bi->hud.metrics[HUD_M_GPUMS].available = frameDataOk;

    if (!frameDataOk)
        log_bi::write("frame metrics disabled: %s", etwTrace->lastError());

    float scale = (float)dpi_bi::forSystem() / 96.0f;

    RECT frame = {0, 0,
                  (LONG)(960 * scale + 0.5f),
                  (LONG)(768 * scale + 0.5f)};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);

    int windowWidth = frame.right - frame.left;
    int windowHeight = frame.bottom - frame.top;

    RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    windowWidth = (std::min)(windowWidth, (int)(work.right - work.left));
    windowHeight = (std::min)(windowHeight, (int)(work.bottom - work.top));
    int x = work.left + (work.right - work.left - windowWidth) / 2;
    int y = work.top + (work.bottom - work.top - windowHeight) / 2;

    hwnd = CreateWindowEx(
        0, szClassName, szClassName, WS_OVERLAPPEDWINDOW,
        x, y, windowWidth, windowHeight,
        NULL, NULL, hInstance, this);

    if (!hwnd)
    {
        log_bi::writeErr(GetLastError(), "CreateWindowEx failed");
        MessageBoxW(NULL, i18n_bi::tr("msg.window_failed", L"Could not create a window!"),
                    L"Kestrel", MB_ICONEXCLAMATION | MB_OK);
        return false;
    }

    if (startInTray && ru_bi && ru_bi->minimize_To_Tray && AddTrayIcon())
    {
        log_bi::write("autostart: launched into the tray");
    }
    else
    {
        ShowWindow(hwnd, nCmdShow);
        UpdateWindow(hwnd);
    }

    if (firstRun_)
    {
        RunAction(draw_batteryinfo_bi::ACT_LANGUAGE);
        RunStartupWizard();
    }

    return true;
}

WPARAM win_bi::RunMessageLoop()
{
    MSG Msg;
    while (GetMessage(&Msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&Msg);
        DispatchMessage(&Msg);
    }
    return Msg.wParam;
}

LRESULT CALLBACK win_bi::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    win_bi *pThis = nullptr;

    if (msg == WM_NCCREATE)
    {
        CREATESTRUCT *pCreate = (CREATESTRUCT *)lParam;
        pThis = (win_bi *)pCreate->lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
    }
    else
    {
        pThis = (win_bi *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }

    if (!pThis)
    {
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }

    if (pThis->destroyed && msg != WM_DESTROY)
    {
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }

    // Registered messages have no compile-time value, so they cannot sit in the
    // switch below.
    if (msg == tray_icon_bi::taskbarCreatedMessage())
    {
        pThis->OnTaskbarCreated();
        return 0;
    }

    switch (msg)
    {
    case overlay_bi::positionSaved:
        pThis->SaveSettings();
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case WM_CAPTURECHANGED:
        if (pThis->draw_bibi_bi && pThis->draw_bibi_bi->isMetricDragging())
        {
            pThis->draw_bibi_bi->endMetricDrag(nullptr);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_COMMAND:
        pThis->OnCommand(wParam);
        break;
    case WM_GETMINMAXINFO:
        pThis->OnGetMinMaxInfo(lParam);
        break;
    case WM_CREATE:
        pThis->OnCreate(hwnd);
        break;
    case WM_SIZE:
        pThis->OnResize(wParam);
        break;
    case WM_PAINT:
        pThis->OnPaint(hwnd);
        break;
    case WM_DPICHANGED:
        pThis->OnDpiChanged(wParam, lParam);
        break;
    case WM_HOTKEY:
        pThis->OnHotKey(wParam);
        break;
    case WM_KEYDOWN:
        pThis->OnKeyDown(wParam);
        break;
    case WM_KEYUP:
        pThis->OnKeyUp(wParam);
        break;
    case WM_MOUSEMOVE:
        pThis->OnMouseMove(wParam, lParam);
        break;
    case WM_MOUSEWHEEL:
        pThis->OnMouseWheel(wParam, lParam);
        break;
    case WM_LBUTTONDOWN:
        pThis->OnLeftButtonDown(wParam, lParam);
        break;
    case WM_LBUTTONUP:
        pThis->OnLeftButtonUp(wParam, lParam);
        break;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT && pThis->OnSetCursor())
            return TRUE;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_APP_UPDATE:
        pThis->OnUpdateNotify();
        break;
    case WM_MOUSELEAVE:
        if (pThis->draw_bibi_bi && pThis->draw_bibi_bi->clearHover())
            InvalidateRect(hwnd, NULL, FALSE);
        break;
    case WM_RBUTTONDOWN:
        pThis->OnRightButtonDown(wParam, lParam);
        break;
    case WM_TIMER:
        pThis->OnTimer(wParam);
        break;
    case WM_SETFOCUS:
        pThis->OnSetFocus(hwnd);
        break;
    case WM_KILLFOCUS:
        pThis->OnKillFocus(hwnd);
        break;
    case WM_SYSCOMMAND:
        pThis->OnSysCommand(wParam, lParam);
        break;
    case WM_CLOSE:
        pThis->OnClose();
        break;
    case WM_USER + 1:
        switch (lParam)
        {
        case WM_LBUTTONDBLCLK:
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            pThis->RemoveTrayIcon();
            break;

        case WM_RBUTTONUP:
            pThis->ShowTrayMenu();
            break;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        pThis->OnDestroy();
        break;
    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

void win_bi::OnPaint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    if (dc && buffer.resize(hwnd))
    {
        auto canvas = buffer.canvas(dpi_bi::scaleForWindow(hwnd));
        draw_bibi_bi->clearBackground(&canvas);

        if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::BATTERY_INFO)
        {
            draw_bibi_bi->drawBatteryTab(&canvas, &typography, bi_bi.get());
        }
        else if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::SETTINGS)
        {
            draw_bibi_bi->drawSettingsTab(&canvas, &typography,
                                          ov_bi.get(), ru_bi.get(), bi_bi.get());
        }
        else if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::CAPTURE)
        {
            draw_bibi_bi->drawCaptureTab(&canvas, &typography,
                                         BuildCaptureView());
        }
        else if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::APPEARANCE)
        {
            draw_bibi_bi->drawAppearanceTab(&canvas, &typography, ov_bi.get(), ru_bi.get(), bi_bi.get());
        }
        else if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::ABOUT_ME)
        {
            draw_batteryinfo_bi::update_view_bi view;
            view.state = (int)updater->state();
            view.version = updater->latestVersion();
            view.message = updater->message();
            view.progress = updater->progressPercent();
            view.backupAvailable = updater->backupExists();

            if (view.backupAvailable && !backupVersionLoaded)
            {
                cachedBackupVersion = updater->backupVersion();
                backupVersionLoaded = true;
            }

            view.backupVersion = view.backupAvailable ? cachedBackupVersion : std::string();

            draw_bibi_bi->drawAboutTab(&canvas, &typography,
                                       BuildDiagnostics(), view);
        }

        draw_bibi_bi->drawTabBar(&canvas, &typography, ov_bi.get());

        if (ov_bi)
        {
            if (ov_bi->show_on_screen_display)
                ov_bi->CreateOverlayWindow(hInstance, hwnd);
            else
                ov_bi->DestroyOverlayWindow();
        }

        if (!buffer.blendTransition()) KillTimer(hwnd, 4);
        buffer.present(dc);
    }
    EndPaint(hwnd, &ps);
}

void win_bi::OnDpiChanged(WPARAM wParam, LPARAM lParam)
{
    RECT *suggested = (RECT *)lParam;
    if (suggested)
    {
        SetWindowPos(hwnd, NULL,
                     suggested->left, suggested->top,
                     suggested->right - suggested->left,
                     suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }

    InvalidateRect(hwnd, NULL, TRUE);

    if (ov_bi && ov_bi->show_on_screen_display)
    {
        ov_bi->setScale(ov_bi->getScale());
        ov_bi->UpdatePosition();
    }

    log_bi::write("dpi changed to %u", (unsigned)HIWORD(wParam));
}

void win_bi::OnHotKey(WPARAM wParam)
{
    HotkeyManager::Action a = hotkeys.identify(wParam);

    // A hotkey can arrive before the first timer tick after Alt+Tab.
    // Resolve the editing scope before changing a game's presentation.
    if (!captureMgr.active() && a != HotkeyManager::ACTION_CAPTURE)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid && pid != GetCurrentProcessId() && pid != lastProfilePid)
            UpdateOverlayHud();
    }

    switch (a)
    {
    case HotkeyManager::ACTION_TOGGLE_HUD:
        ToggleOverlay();
        break;

    case HotkeyManager::ACTION_PRESET_MINIMAL:
    case HotkeyManager::ACTION_PRESET_GAMING:
    case HotkeyManager::ACTION_PRESET_EVERYTHING:
        draw_bibi_bi->applyPresetExternal(hotkeys.presetIndex(a),
                                          ov_bi.get(), ru_bi.get(), bi_bi.get());
        SaveSettings();
        UpdateOverlayHud();
        InvalidateRect(hwnd, NULL, TRUE);
        break;

    case HotkeyManager::ACTION_CAPTURE:
        ToggleCapture();
        break;

    default:
        break;
    }
}

void win_bi::ToggleOverlay()
{
    if (!ov_bi)
        return;

    ov_bi->show_on_screen_display = !ov_bi->show_on_screen_display;

    if (ov_bi->show_on_screen_display)
    {
        ov_bi->CreateOverlayWindow(hInstance, hwnd);
        UpdateOverlayHud();
    }
    else
    {
        ov_bi->DestroyOverlayWindow();
    }
    SaveSettings();
    InvalidateRect(hwnd, NULL, TRUE);
}

void win_bi::ToggleCapture()
{
    if (captureMgr.finalizing())
        return;

    bool stopping = captureMgr.active();
    if (stopping)
    {
        collectFrames();
    }
    else
    {
        // The HUD timer may have been idle since the last foreground change.
        UpdateOverlayHud();
        if (hudTargetPid == 0 || !etwTrace || !etwTrace->running())
        {
            MessageBoxW(
                hwnd,
                i18n_bi::tr("msg.no_foreground",
                    L"No measurable foreground process is available. Focus the "
                    L"application you want to capture and make sure frame tracing "
                    L"is running."),
                L"Kestrel", MB_ICONINFORMATION | MB_OK);
            return;
        }

        etwTrace->setTarget(hudTargetPid);
        etwTrace->discardFrames();
        frameStats.reset();
        lastFrameDataTick = 0;
    }

    if (!stopping || captureMgr.active())
    {
        captureMgr.toggle(etw_bi::processName(hudTargetPid), hudTargetPid);
        if (captureMgr.active())
            captureMgr.getCapture().limitDuration(draw_bibi_bi->duration);
        captureLowValid = false;
    }
    draw_bibi_bi->setTab(draw_batteryinfo_bi::CAPTURE);
    if (ov_bi && (ov_bi->show_on_screen_display || captureMgr.active()))
        UpdateOverlayHud();
    InvalidateRect(hwnd, NULL, TRUE);
}

bool win_bi::AddTrayIcon()
{
    if (!trayIcon.add(hwnd, hAppIcon))
        return false;

    UpdateTrayTooltip();
    return true;
}

void win_bi::OnTaskbarCreated()
{
    if (trayIcon.restore())
    {
        UpdateTrayTooltip();
        log_bi::write("tray: icon re-added after an explorer restart");
    }
}

void win_bi::UpdateTrayTooltip()
{
    if (!trayIcon.visible() || !bi_bi)
        return;

    const auto &info = bi_bi->info_1s;
    std::wstring tooltip = info.onLine ? i18n_bi::tr("batt.on_mains", L"On mains")
                                       : i18n_bi::tr("batt.on_battery", L"On battery");
    tooltip += L"\n" + std::wstring(i18n_bi::tr("tray.charge", L"Charge")) + L"  " + paths_bi::utf8ToWide(info.ChargeLevel);
    tooltip += L"\n" + std::wstring(i18n_bi::tr("tray.voltage", L"Voltage")) + L"  " + paths_bi::utf8ToWide(info.Voltage);
    if (!bi_bi->present)
        tooltip = i18n_bi::tr("batt.none", L"No battery detected");

    trayIcon.updateTooltip(tooltip);
}

void win_bi::RemoveTrayIcon()
{
    trayIcon.remove();
}

void win_bi::ShowTrayMenu()
{
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    if (hMenu)
    {
        std::wstring overlayItem = ov_bi && ov_bi->show_on_screen_display
                                       ? i18n_bi::tr("tray.hide_overlay", L"Hide overlay")
                                       : i18n_bi::tr("tray.show_overlay", L"Show overlay");
        overlayItem += L"\tCtrl+Alt+H";

        InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, 1, i18n_bi::tr("tray.open", L"Open"));
        InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, 3, overlayItem.c_str());
        InsertMenu(hMenu, -1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
        InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, 2, i18n_bi::tr("tray.exit", L"Exit"));

        SetForegroundWindow(hwnd);
        SendMessage(hwnd, WM_NULL, 0, 0);

        int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_BOTTOMALIGN | TPM_LEFTALIGN,
                                 pt.x, pt.y, 0, hwnd, NULL);
        DestroyMenu(hMenu);

        switch (cmd)
        {
        case 1:
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            RemoveTrayIcon();
            break;
        case 2:
            DestroyWindow(hwnd);
            break;
        case 3:
            ToggleOverlay();
            break;
        }
    }
}

void win_bi::OnCreate(HWND hwnd)
{
    this->hwnd = hwnd;

    // When we run elevated, UIPI drops explorer's TaskbarCreated broadcast
    // unless the message is allowed through explicitly - without this the tray
    // icon never comes back after an explorer restart in admin mode.
    ChangeWindowMessageFilterEx(hwnd, tray_icon_bi::taskbarCreatedMessage(),
                                MSGFLT_ALLOW, NULL);

    SetTimer(hwnd, 1, 1000, NULL);
    SetTimer(hwnd, 2, 10000, NULL);

    refreshTimerMs = ov_bi ? ov_bi->refreshMs : HUD_SAMPLE_INTERVAL_MS;
    SetTimer(hwnd, 3, (UINT)refreshTimerMs, NULL);

    hotkeys.registerAll(hwnd);

    bool batteryOk = bi_bi->Initialize();
    ru_bi->updateRam();

    ru_bi->startSampler(250);

    if (!batteryOk)
        log_bi::write("no battery present, or the driver refused the IOCTL");

    draw_bibi_bi->processElevated = autostart_bi::isElevated();

    UpdateOverlayHud();
    draw_bibi_bi->sampleOverview(*ru_bi);
}

void win_bi::OnCommand([[maybe_unused]] WPARAM wParam)
{
}

void win_bi::OnResize(WPARAM wParam)
{
    InvalidateRect(hwnd, nullptr, FALSE);

    if (wParam == SIZE_MINIMIZED)
    {
        // Same ordering rule as OnClose: if the icon fails, stay minimised on
        // the taskbar rather than disappearing entirely.
        if (ru_bi && ru_bi->minimize_To_Tray && AddTrayIcon())
            ShowWindow(hwnd, SW_HIDE);
    }
}

void win_bi::collectFrames()
{
    if (!etwTrace || !ov_bi)
        return;

    if (frameScratch.size() < 4096)
        frameScratch.resize(4096);

    size_t taken = 0;
    bool captureLimitReached = false;

    do
    {
        taken = etwTrace->drainFrames(&frameScratch[0], frameScratch.size());

        for (size_t i = 0; i < taken; ++i)
        {
            frameStats.push(frameScratch[i].intervalMs, frameScratch[i].time100ns);
            if (!captureMgr.getCapture().addFrame(
                    frameScratch[i].intervalMs, frameScratch[i].time100ns))
            {
                captureLimitReached = true;
            }
        }
    } while (taken == frameScratch.size());

    if (captureLimitReached)
    {
        log_bi::write("capture: stopped at the %u-frame safety limit",
                      (unsigned)capture_bi::MAX_CAPTURE_FRAMES);
        captureMgr.stopActive();
    }

    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    LONGLONG now = ((LONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;

    frameStats.trimToWindow(now, 20.0);

    ULONGLONG nowMs = GetTickCount64();
    if (!ov_bi->hud.showLows || nowMs - lastStatsTick < 250 ||
        ((!ov_bi->show_on_screen_display || ov_bi->overlayAutoHidden) && !IsWindowVisible(hwnd)))
        return;
    lastStatsTick = nowMs;
    ov_bi->hud.low1Valid = frameStats.hasEnoughFor(0.01);
    ov_bi->hud.low01Valid = frameStats.hasEnoughFor(0.001);
    ov_bi->hud.low1PercentFps = frameStats.lowFps(0.01);
    ov_bi->hud.low01PercentFps = frameStats.lowFps(0.001);
}

void win_bi::UpdateDerivedMetrics()
{
    if (!ov_bi || !ru_bi || !bi_bi)
        return;

    hud_bi &hud = ov_bi->hud;

    double fps = hud.metrics[HUD_M_FPS].series.current();
    bool fpsUsable = hud.metrics[HUD_M_FPS].available && fps > 0.5;

    hud.efficiencyValid = false;
    if (fpsUsable && snapCpu.packagePowerAvailable && snapCpu.packagePowerW > 0.5)
    {
        hud.efficiencyFpsPerWatt = fps / snapCpu.packagePowerW;
        hud.efficiencyValid = true;
    }

    hud.bottleneck = hud_bi::BOUND_UNKNOWN;
    hud.bottleneckRatio = 0.0;

    double frameMs = frameStats.empty() ? 0.0 : frameStats.averageMs();

    if (fpsUsable && haveGpuMs && frameMs > 0.1 && lastGpuMsPerFrame > 0.0)
    {
        double ratio = lastGpuMsPerFrame / frameMs;
        if (ratio > 1.5)
            ratio = 1.5;

        hud.bottleneckRatio = ratio;

        if (ratio >= 0.95)
            hud.bottleneck = hud_bi::BOUND_GPU;
        else if (ratio < 0.70)
            hud.bottleneck = hud_bi::BOUND_CPU;
        else
            hud.bottleneck = hud_bi::BOUND_MIXED;
    }

    hud.chargerDeficit = false;
    hud.chargerDeficitW = 0.0;

    if (bi_bi->present && bi_bi->info_1s.onLine && bi_bi->info_1s.discharging &&
        bi_bi->info_1s.rateValid && bi_bi->info_1s.rateW < -0.5)
    {
        hud.chargerDeficit = true;
        hud.chargerDeficitW = bi_bi->info_1s.rateW;
    }

    hud.capturing = captureMgr.getCapture().active();
    hud.captureSeconds = hud.capturing ? captureMgr.getCapture().elapsedSeconds() : 0.0;
    hud.captureFrames = captureMgr.getCapture().frameCount();
}

void win_bi::collectPower()
{
    if (captureMgr.getCapture().active())
    {
        bool powerAccepted =
            captureMgr.getCapture().addPowerSample(
                snapCpu.packagePowerW,
                snapCpu.packagePowerAvailable,
                bi_bi->info_1s.chargePercent,
                bi_bi->present && bi_bi->info_1s.chargeValid,
                bi_bi->info_1s.rateW,
                bi_bi->present && bi_bi->info_1s.rateValid,
                bi_bi->info_static.capacityValid
                    ? bi_bi->info_static.fullChargedWh
                    : 0.0);
        if (!powerAccepted)
        {
            log_bi::write("capture: stopped at the six-hour safety limit");
            captureMgr.stopActive();
        }
    }
}

draw_batteryinfo_bi::capture_view_bi win_bi::BuildCaptureView()
{
    draw_batteryinfo_bi::capture_view_bi view;

    captureMgr.pollFinalize();
    view.recording = captureMgr.getCapture().active();
    view.finalizing = captureMgr.finalizing();
    view.seconds = captureMgr.getCapture().elapsedSeconds();
    view.frames = captureMgr.getCapture().frameCount();
    view.liveFps = captureMgr.getCapture().liveAverageFps();
    view.liveLow1 = captureLow;
    view.liveLow1Valid = captureLowValid;

    view.hasLast = captureMgr.hasLastSummary();
    view.finalizeFailed = captureMgr.finalizeFailed();
    view.last = captureMgr.lastSummary();

    captureMgr.loadHistory();
    for (const auto &run : captureMgr.history())
        if (draw_bibi_bi->gameFilter.empty() || run.process == draw_bibi_bi->gameFilter)
            view.history.push_back(run);

    return view;
}

void win_bi::UpdateOverlayHud()
{
    if (!ov_bi)
        return;

    ++hudTick;
    ov_bi->hud.beginTick(GetTickCount64(), ov_bi->refreshMs);

    std::vector<resource_usage_bi::AdapterInfo> snapAdapters;
    ru_bi->readSnapshot(&snapCpu, &snapRam, &snapGpu, &snapGpuBusyMs, &snapGpuBusyValid, &snapAdapters);

    HWND foreground = GetForegroundWindow();
    DWORD fgPid = 0;
    if (foreground)
        GetWindowThreadProcessId(foreground, &fgPid);

    // A capture represents one process and one presentation profile. Keep the
    // HUD target, monitor, and profile pinned until that capture is finalized.
    if (!captureMgr.active() &&
        fgPid != 0 && fgPid != GetCurrentProcessId())
    {
        hudTargetPid = fgPid;
        ov_bi->hud.updateForeground(foreground);
        ov_bi->setTargetWindow(foreground);
    }

    if (hudTargetPid != lastProfilePid)
    {
        lastProfilePid = hudTargetPid;
        ov_bi->hud.resetFrames();
        haveGpuMs = false;
        frameStats.reset();
        lastFrameDataTick = 0;
        if (etwTrace)
            etwTrace->discardFrames();

        std::string exe = etw_bi::processName(hudTargetPid);
        if (exe == "?" || exe == "<access denied>" || exe == "<unknown>")
            exe.clear();

        currentProfileExe = exe;
        SelectProfile(settings.hasProfile(exe) ? exe : "");
    }

    etw_bi::sample_bi s;

    if (etwTrace)
    {
        // ponytail: 3s cooldown so a persistently failing session doesn't
        // re-StartTrace every tick (spams logs, wastes cycles).
        if (etwTrace->hasFailed() &&
            (GetTickCount() - lastEtwRestartTick) > 3000)
        {
            lastEtwRestartTick = GetTickCount();
            log_bi::write("etw: restarting failed trace session");
            etwTrace->stop();
            if (etwTrace->start())
                log_bi::write("etw: auto-restarted successfully");
        }

        DWORD etwTargetPid = captureMgr.active()
            ? captureMgr.getCapture().targetProcessId()
            : hudTargetPid;
        etwTrace->setTarget(etwTargetPid);

        if (etwTrace->running())
        {
            s = captureMgr.active()
                    ? etwTrace->sampleTargetOnly()
                    : etwTrace->sample();
        }
    }

    DWORD fallbackPid = captureMgr.active()
        ? captureMgr.getCapture().targetProcessId()
        : hudTargetPid;
    DWORD measuredPid = fallbackPid;
    if (!captureMgr.active() && s.valid && s.pid != 0)
        measuredPid = s.pid;

    if (etwTrace)
    {
        if (measuredPid != hudApiPid)
        {
            frameStats.reset();
            etwTrace->discardFrames();
            lastFrameDataTick = 0;
            haveGpuMs = false;
            ov_bi->hud.resetFrames();
            hudApiPid = measuredPid;
            measuredExe = etw_bi::processName(measuredPid);
            etw_bi::api_bi detected = etw_bi::detectApi(measuredPid);
            hudApiName = etw_bi::apiName(detected);
            etwTrace->autoConfigForApi(detected);
        }

        ov_bi->hud.setApi(hudApiName);
    }

    ru_bi->setSamplerTarget(measuredPid);

    double gpuBusyMs = snapGpuBusyMs;
    bool gpuTimeOk = snapGpuBusyValid && snapGpu.busyPid == measuredPid &&
                     snapGpu.busyIntervalMs > 0.5;
    if (!gpuTimeOk)
        haveGpuMs = false;

    collectFrames();
    collectPower();
    if (captureMgr.getCapture().expired())
    {
        captureMgr.stopActive();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Recording keeps the ETW target and power sampler live independently
    // of both the HUD and the settings preview.
    bool inspecting = IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
                      (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::SETTINGS ||
                       draw_bibi_bi->selectedTab == draw_batteryinfo_bi::ABOUT_ME);
    if (captureMgr.active() && !inspecting && (!ov_bi->show_on_screen_display || ov_bi->overlayAutoHidden))
        return;

    if (etwTrace && etwTrace->running())
    {
        if (s.valid)
            lastFrameDataTick = GetTickCount();

        bool frameDataFresh = (lastFrameDataTick != 0) &&
                              ((GetTickCount() - lastFrameDataTick) < 5000);

        ov_bi->hud.metrics[HUD_M_FPS].available = frameDataFresh;
        ov_bi->hud.metrics[HUD_M_PRE].available = frameDataFresh;

        if (s.valid)
        {
            ov_bi->hud.push(HUD_M_FPS, s.fps);
            ov_bi->hud.push(HUD_M_PRE, s.frameIntervalMs);

            if (gpuTimeOk)
            {
                double window = snapGpu.busyIntervalMs / 1000.0;
                double framesThisWindow = s.fps * window;

                if (framesThisWindow > 0.01)
                {
                    lastGpuMsPerFrame = gpuBusyMs / framesThisWindow;
                    haveGpuMs = true;
                }
            }

            if (haveGpuMs)
                ov_bi->hud.push(HUD_M_GPUMS, lastGpuMsPerFrame);
        }
        ov_bi->hud.metrics[HUD_M_GPUMS].available = frameDataFresh && haveGpuMs;
    }
    else
    {
        ov_bi->hud.resetFrames();
        haveGpuMs = false;
        lastFrameDataTick = 0;
    }

    ov_bi->hud.metrics[HUD_M_CPUW].available = snapCpu.packagePowerAvailable;
    if (snapCpu.packagePowerAvailable)
        ov_bi->hud.push(HUD_M_CPUW, snapCpu.packagePowerW);

    ov_bi->hud.metrics[HUD_M_GPUW].available = snapGpu.gpuPowerAvailable;
    if (snapGpu.gpuPowerAvailable)
        ov_bi->hud.push(HUD_M_GPUW, snapGpu.gpuPowerW);

    ov_bi->hud.metrics[HUD_M_BATTERYD].available = bi_bi->present && bi_bi->info_1s.rateValid;
    if (bi_bi->present && bi_bi->info_1s.rateValid)
        ov_bi->hud.push(HUD_M_BATTERYD, fabs(bi_bi->info_1s.rateW));

    ov_bi->hud.metrics[HUD_M_CPUTEMP].available = ru_bi->cpuInfo.cpuTempAvailable;
    if (ru_bi->cpuInfo.cpuTempAvailable)
        ov_bi->hud.push(HUD_M_CPUTEMP, ru_bi->cpuInfo.cpuTempC);

    ov_bi->hud.metrics[HUD_M_GPUTEMP].available = ru_bi->gpuInfo.gpuTempAvailable;
    if (ru_bi->gpuInfo.gpuTempAvailable)
        ov_bi->hud.push(HUD_M_GPUTEMP, ru_bi->gpuInfo.gpuTempC);

    ov_bi->hud.metrics[HUD_M_BATTEMP].available =
        bi_bi->present && bi_bi->info_1s.tempValid;
    if (bi_bi->present && bi_bi->info_1s.tempValid)
        ov_bi->hud.push(HUD_M_BATTEMP, bi_bi->info_1s.tempC);

    ov_bi->hud.metrics[HUD_M_GPUFAN].available = ru_bi->gpuInfo.gpuFanAvailable;
    if (ru_bi->gpuInfo.gpuFanAvailable)
        ov_bi->hud.push(HUD_M_GPUFAN, ru_bi->gpuInfo.gpuFanRpm);

    ov_bi->hud.push(HUD_M_CPU, snapCpu.UsageValue);
    ov_bi->hud.push(HUD_M_GPU, snapGpu.gpuLoadValue);
    ov_bi->hud.push(HUD_M_RAM, snapRam.loadValue);
    ov_bi->hud.push(HUD_M_COMMIT, snapRam.commitValue);

    ov_bi->hud.setMemory(snapRam.usedGB, snapRam.totalGB);

    ov_bi->hud.metrics[HUD_M_CPU].show = ru_bi->cpuInfo.show_UsagePercent;
    ov_bi->hud.metrics[HUD_M_GPU].show = ru_bi->gpuInfo.show_gpuLoad;
    ov_bi->hud.metrics[HUD_M_RAM].show = ru_bi->ramInfo.show_dwMemoryLoad;
    ov_bi->hud.metrics[HUD_M_COMMIT].show = ru_bi->ramInfo.show_ullTotalPageFile;
    ov_bi->hud.metrics[HUD_M_CPUW].show = ru_bi->cpuInfo.show_packagePower;
    ov_bi->hud.metrics[HUD_M_GPUW].show = ru_bi->gpuInfo.show_gpuPower;
    ov_bi->hud.metrics[HUD_M_CPUTEMP].show = ru_bi->cpuInfo.show_cpuTemp;
    ov_bi->hud.metrics[HUD_M_GPUTEMP].show = ru_bi->gpuInfo.show_gpuTemp;
    ov_bi->hud.metrics[HUD_M_GPUFAN].show = ru_bi->gpuInfo.show_gpuFan;
    ov_bi->hud.showDevice = ru_bi->gpuInfo.show_gpuName;
    ov_bi->hud.showMem = ru_bi->ramInfo.show_ullTotalPhys;

    ov_bi->hud.showVram = ru_bi->gpuInfo.show_vram;
    ov_bi->hud.vramAvailable = snapGpu.vramAvailable;
    ov_bi->hud.vramUsedMB = snapGpu.vramUsedMB;
    ov_bi->hud.vramTotalMB = snapGpu.vramTotalMB;

    UpdateDerivedMetrics();

    ov_bi->hud.showCpuName = ru_bi->cpuInfo.show_cpuName;
    ov_bi->hud.showCpuArch = ru_bi->cpuInfo.show_architecture;
    ov_bi->hud.cpuName = snapCpu.cpuName;
    ov_bi->hud.cpuArch = snapCpu.architecture;

    // showNetwork/showDisk come from settings (hud.network / hud.disk); do NOT
    // rebind them to unrelated CPU/RAM toggles.
    if (ov_bi->hud.showNetwork)
    {
        // An interface with no previous sample formats as "-", and running
        // that back through atof() produced a confident 0.0 KB/s for a speed
        // nobody had measured - exactly the plausible-looking zero the README
        // promises never to print. Sum only interfaces that actually measured.
        double totalDown = 0.0, totalUp = 0.0;
        bool anyMeasured = false;
        for (size_t i = 0; i < ru_bi->networkInfo.size(); ++i)
        {
            if (!ru_bi->networkInfo[i].speedValid)
                continue;
            totalDown += ru_bi->networkInfo[i].downKBs;
            totalUp += ru_bi->networkInfo[i].upKBs;
            anyMeasured = true;
        }

        if (anyMeasured)
        {
            ov_bi->hud.netDownKBs = totalDown;
            ov_bi->hud.netUpKBs = totalUp;
            ov_bi->hud.push(HUD_M_NETDOWN, totalDown);
            ov_bi->hud.push(HUD_M_NETUP, totalUp);
        }
        ov_bi->hud.metrics[HUD_M_NETDOWN].available = anyMeasured;
        ov_bi->hud.metrics[HUD_M_NETUP].available = anyMeasured;
    }

    if (ov_bi->hud.showDisk && !ru_bi->disksInfo.empty())
    {
        const resource_usage_bi::DiskInfo &disk = ru_bi->disksInfo[0];
        ov_bi->hud.diskAvailable = true;
        double totalMB = atof(disk.totalSpace.c_str());
        double usedMB = atof(disk.usedSpace.c_str());
        ov_bi->hud.diskTotalGB = totalMB / 1024.0;
        ov_bi->hud.diskUsedGB = usedMB / 1024.0;
        ov_bi->hud.push(HUD_M_DISK, usedMB / (totalMB > 0.0 ? totalMB : 1.0) * 100.0);
    }
    else
    {
        ov_bi->hud.diskAvailable = false;
    }

    ov_bi->hud.clearExtraRows();

    if (ru_bi->cpuInfo.show_CoreUsagePercents)
    {
        for (size_t i = 0; i < snapCpu.CoreUsagePercents.size(); ++i)
            ov_bi->hud.addExtraRow("Core " + std::to_string(i + 1),
                                   snapCpu.CoreUsagePercents[i]);
    }

    if (ru_bi->ramInfo.show_ullAvailPhys)
        ov_bi->hud.addExtraRow("Avail RAM", snapRam.ullAvailPhys);
    if (ru_bi->ramInfo.show_ullAvailPageFile)
        ov_bi->hud.addExtraRow("Avail Page", snapRam.ullAvailPageFile);
    if (ru_bi->ramInfo.show_ullTotalVirtual)
        ov_bi->hud.addExtraRow("Total Virt", snapRam.ullTotalVirtual);
    if (ru_bi->ramInfo.show_ullAvailVirtual)
        ov_bi->hud.addExtraRow("Avail Virt", snapRam.ullAvailVirtual);
    if (ru_bi->ramInfo.show_ullAvailExtendedVirtual)
        ov_bi->hud.addExtraRow("Ext Virt", snapRam.ullAvailExtendedVirtual);

    if (bi_bi->info_1s.Voltage_)
        ov_bi->hud.addExtraRow("Voltage", bi_bi->info_1s.Voltage);
    if (bi_bi->info_1s.Rate_)
        ov_bi->hud.addExtraRow("Rate", bi_bi->info_1s.Rate);
    if (bi_bi->info_1s.PowerState_)
        ov_bi->hud.addExtraRow("Power", bi_bi->info_1s.PowerState);
    if (bi_bi->info_1s.RemainingCapacity_)
        ov_bi->hud.addExtraRow("Remaining", bi_bi->info_1s.RemainingCapacity);
    if (bi_bi->info_1s.ChargeLevel_)
        ov_bi->hud.addExtraRow("Charge", bi_bi->info_1s.ChargeLevel);
    if (bi_bi->info_10s.TimeRemaining_)
        ov_bi->hud.addExtraRow("Time Left", bi_bi->info_10s.TimeRemaining);

    if (ru_bi->gpuInfo.show_adapters && snapAdapters.size() > 1)
    {
        for (size_t i = 0; i < snapAdapters.size(); ++i)
        {
            const auto &a = snapAdapters[i];
            if (!a.available)
                continue;

            bool useGb = (ru_bi->memUnit == resource_usage_bi::MEM_UNIT_GB) ||
                         (ru_bi->memUnit == resource_usage_bi::MEM_UNIT_AUTO &&
                          a.totalVramMB >= 1024.0);

            std::string label = "GPU " + std::to_string(i);
            if (!a.adapterName.empty())
                label += " " + a.adapterName;

            std::string row;
            if (useGb)
                row = std::format("{:.2f} GB / {:.2f} GB", a.usedVramMB / 1024.0, a.totalVramMB / 1024.0);
            else
                row = std::format("{:.0f} MB / {:.0f} MB", a.usedVramMB, a.totalVramMB);

            ov_bi->hud.addExtraRow(label, row);
        }
    }

    if (ov_bi->show_on_screen_display && !ov_bi->overlayAutoHidden)
        ov_bi->Render();
}

void win_bi::OnKeyDown(WPARAM wParam)
{
    if (wParam != VK_ESCAPE)
        return;
    if (ov_bi && ov_bi->editingPosition())
        ov_bi->editPosition(false);
    else if (draw_bibi_bi->backToOverlay())
        InvalidateRect(hwnd, nullptr, FALSE);
    else if (ru_bi->exit_on_key_esc)
        SendMessage(hwnd, WM_CLOSE, 0, 0);
}

void win_bi::OnKeyUp([[maybe_unused]] WPARAM wParam)
{
}

POINT win_bi::ClientToDip(LPARAM lParam) const
{
    POINT p;
    p.x = GET_X_LPARAM(lParam);
    p.y = GET_Y_LPARAM(lParam);

    float scale = dpi_bi::scaleForWindow(hwnd);
    if (scale > 0.01f)
    {
        p.x = (LONG)((float)p.x / scale + 0.5f);
        p.y = (LONG)((float)p.y / scale + 0.5f);
    }

    return p;
}

void win_bi::OnMouseMove([[maybe_unused]] WPARAM wParam, LPARAM lParam)
{
    if (!draw_bibi_bi)
        return;

    pt = ClientToDip(lParam);
    if (draw_bibi_bi->isMetricDragging())
    {
        draw_bibi_bi->updateMetricDrag(pt);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    if (draw_bibi_bi->isScrollDragging())
    {
        draw_bibi_bi->updateScrollDrag(pt);
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (draw_bibi_bi->isGraphHeightDragging())
    {
        draw_bibi_bi->updateGraphHeightDrag(pt, ov_bi.get());
        if (ov_bi && ov_bi->show_on_screen_display)
            UpdateOverlayHud();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    TRACKMOUSEEVENT track = {};
    track.cbSize = sizeof(track);
    track.dwFlags = TME_LEAVE;
    track.hwndTrack = hwnd;
    TrackMouseEvent(&track);

    if (draw_bibi_bi->setHover(pt))
        InvalidateRect(hwnd, NULL, FALSE);
}

bool win_bi::OnSetCursor()
{
    if (!draw_bibi_bi)
        return false;

    POINT local;
    GetCursorPos(&local);
    ScreenToClient(hwnd, &local);

    float scale = dpi_bi::scaleForWindow(hwnd);
    if (scale > 0.01f)
    {
        local.x = (LONG)((float)local.x / scale + 0.5f);
        local.y = (LONG)((float)local.y / scale + 0.5f);
    }

    if (draw_bibi_bi->isOverInteractive(local))
    {
        SetCursor(LoadCursor(NULL, IDC_HAND));
        return true;
    }

    return false;
}

void win_bi::OnUpdateNotify()
{
    if (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::ABOUT_ME)
        InvalidateRect(hwnd, NULL, FALSE);
}

void win_bi::OnMouseWheel(WPARAM wParam, [[maybe_unused]] LPARAM lParam)
{
    short delta = GET_WHEEL_DELTA_WPARAM(wParam);

    draw_bibi_bi->scrollBy(-delta * 0.4f);

    InvalidateRect(hwnd, NULL, TRUE);
}

void win_bi::OnLeftButtonUp([[maybe_unused]] WPARAM wParam, [[maybe_unused]] LPARAM lParam)
{
    if (draw_bibi_bi->isMetricDragging())
    {
        draw_bibi_bi->updateMetricDrag(ClientToDip(lParam));
        if (draw_bibi_bi->endMetricDrag(ov_bi.get()))
        {
            SaveSettings();
            UpdateOverlayHud();
        }
        ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (draw_bibi_bi->isScrollDragging())
    {
        draw_bibi_bi->endScrollDrag();
        ReleaseCapture();
        InvalidateRect(hwnd, NULL, FALSE);
    }

    if (draw_bibi_bi->isGraphHeightDragging())
    {
        draw_bibi_bi->endGraphHeightDrag();
        ReleaseCapture();
        SaveSettings();
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

void win_bi::OnLeftButtonDown([[maybe_unused]] WPARAM wParam, LPARAM lParam)
{
    POINT click = ClientToDip(lParam);

    if (draw_bibi_bi->beginMetricDrag(click))
    {
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (draw_bibi_bi->beginScrollDrag(click))
    {
        if (draw_bibi_bi->isScrollDragging())
            SetCapture(hwnd);

        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (draw_bibi_bi->beginGraphHeightDrag(click, ov_bi.get()))
    {
        SetCapture(hwnd);
        if (ov_bi && ov_bi->show_on_screen_display)
            UpdateOverlayHud();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    draw_batteryinfo_bi::click_result_bi result =
        draw_bibi_bi->handleClick(click, ov_bi.get(), ru_bi.get(), bi_bi.get());

    if (!result.handled)
        return;

    if (result.action == draw_batteryinfo_bi::ACT_NONE && buffer.startTransition())
        SetTimer(hwnd, 4, 16, nullptr);
    if (ov_bi->editingPosition() && result.action != draw_batteryinfo_bi::ACT_POSITION)
        ov_bi->editPosition(false);

    if (result.toggledAdmin)
        ru_bi->toggleStartAsAdmin();
    else if (result.toggledAutostart)
        ru_bi->toggleStartWithWindows();

    if (result.refreshChanged)
    {
        KillTimer(hwnd, 3);
        refreshTimerMs = ov_bi->refreshMs;
        SetTimer(hwnd, 3, (UINT)refreshTimerMs, NULL);
        log_bi::write("overlay refresh set to %d ms", ov_bi->refreshMs);
    }

    if (result.action != draw_batteryinfo_bi::ACT_NONE)
        RunAction(result.action);

    if (result.needsSave)
        SaveSettings();

    UpdateOverlayHud();
    InvalidateRect(hwnd, nullptr, TRUE);
}

void win_bi::RunAction(int action)
{
    switch (action)
    {
    case draw_batteryinfo_bi::ACT_POSITION:
        if (!ov_bi->show_on_screen_display)
            ToggleOverlay();
        ov_bi->editPosition(!ov_bi->editingPosition());
        if (ov_bi->editingPosition())
        {
            ov_bi->overlayAutoHidden = false;
            ShowWindow(ov_bi->g_hwnd, SW_SHOWNOACTIVATE);
        }
        break;
    case draw_batteryinfo_bi::ACT_COLOR:
    {
        int id = draw_bibi_bi->colorTarget;
        if (id < 0 || id >= HUD_M_COUNT) break;
        auto style = ov_bi->style();
        static COLORREF custom[16]{};
        CHOOSECOLORW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = hwnd;
        dialog.lpCustColors = custom;
        int color = style.colors[id] < 0 ? 0xffffff : style.colors[id];
        dialog.rgbResult = RGB(color >> 16, color >> 8, color);
        dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&dialog))
        {
            color = dialog.rgbResult;
            style.colors[id] = RGB(color >> 16, color >> 8, color);
            ov_bi->setStyle(style);
            SaveSettings();
        }
        break;
    }
    case draw_batteryinfo_bi::ACT_IMPORT:
    case draw_batteryinfo_bi::ACT_EXPORT:
    {
        bool importing = action == draw_batteryinfo_bi::ACT_IMPORT;
        wchar_t path[4096]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = hwnd;
        dialog.lpstrFilter = L"Kestrel (*.kestrel)\0*.kestrel\0";
        dialog.lpstrDefExt = L"kestrel";
        dialog.lpstrFile = path;
        dialog.nMaxFile = (DWORD)std::size(path);
        dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                       (importing ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
        if (!(importing ? GetOpenFileNameW(&dialog) : GetSaveFileNameW(&dialog))) break;
        bool ok = false;
        if (importing)
        {
            std::ifstream input(std::filesystem::path(path), std::ios::binary);
            char data[4097];
            input.read(data, sizeof(data));
            if (input.eof() && !input.bad() && input.gcount() > 0)
                ok = draw_bibi_bi->applyLayout(std::string(data, (size_t)input.gcount()),
                                               ov_bi.get(), ru_bi.get(), bi_bi.get());
            if (ok)
            {
                draw_bibi_bi->backToOverlay();
                SaveSettings();
            }
        }
        else
        {
            std::ofstream output(std::filesystem::path(path), std::ios::binary);
            output << draw_bibi_bi->captureLayout(ov_bi.get(), ru_bi.get(), bi_bi.get());
            output.close();
            ok = output.good();
        }
        if (!ok)
            MessageBoxW(hwnd, i18n_bi::tr("editor.error", L"Could not read or write the preset."),
                        L"Kestrel", MB_OK | MB_ICONWARNING);
        break;
    }
    case draw_batteryinfo_bi::ACT_LANGUAGE:
    {
        auto code = chooseLanguage(hwnd, draw_bibi_bi->getTheme() == draw_batteryinfo_bi::THEME_DARK);
        if (!code.empty())
        {
            i18n_bi::load(code);
            SaveSettings();
            UpdateTrayTooltip();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    }

    case draw_batteryinfo_bi::ACT_RESTART_ADMIN:
        if (!ru_bi->start_As_Admin)
        {
            ru_bi->start_As_Admin = true;
            ru_bi->toggleStartAsAdmin();
            SaveSettings();
        }

        // Task Scheduler is the silent path, but it only exists when the
        // executable sits somewhere a standard user cannot rewrite. Everywhere
        // else, ask for elevation directly instead of giving up.
        if (autostart_bi::runTask() || autostart_bi::elevateSelf())
        {
            log_bi::write("restarting elevated");
            DestroyWindow(hwnd);
        }
        else
        {
            log_bi::write("elevated restart failed");
            MessageBoxW(hwnd,
                        i18n_bi::tr("msg.elevate_failed",
                            L"Could not restart with administrator rights.\n"
                            L"Close Kestrel and start it with 'Run as administrator'."),
                        L"Kestrel", MB_ICONWARNING | MB_OK);
        }
        break;

    case draw_batteryinfo_bi::ACT_OPEN_REPO:
        ShellExecuteA(hwnd, "open", APP_REPO_URL, NULL, NULL, SW_SHOWNORMAL);
        break;

    case draw_batteryinfo_bi::ACT_OPEN_ISSUES:
        ShellExecuteA(hwnd, "open", APP_ISSUES_URL, NULL, NULL, SW_SHOWNORMAL);
        break;

    case draw_batteryinfo_bi::ACT_OPEN_LICENCE:
        ShellExecuteA(hwnd, "open", APP_LICENCE_URL, NULL, NULL, SW_SHOWNORMAL);
        break;

    case draw_batteryinfo_bi::ACT_OPEN_LOG:
    {
        std::wstring path = paths_bi::inDataDirWide(APP_LOG_FILE_WIDE);
        if (!path.empty())
            ShellExecuteW(hwnd, L"open", path.c_str(), NULL, NULL, SW_SHOWNORMAL);
        break;
    }

    case draw_batteryinfo_bi::ACT_TOGGLE_CAPTURE:
        ToggleCapture();
        break;

    case draw_batteryinfo_bi::ACT_FILTER:
    {
        std::set<std::string> unique;
        for (const auto &s : captureMgr.history())
            unique.insert(s.process);
        std::vector<std::string> options(unique.begin(), unique.end());
        HMENU menu = CreatePopupMenu();
        if (!menu)
            break;
        const auto &filter = draw_bibi_bi->gameFilter;
        AppendMenuW(menu, MF_STRING | (filter.empty() ? MF_CHECKED : 0), 1, i18n_bi::tr("capture.filter", L"All games"));
        for (size_t i = 0; i < options.size(); ++i)
            AppendMenuW(menu, MF_STRING | (filter == options[i] ? MF_CHECKED : 0), i + 2,
                        paths_bi::utf8ToWide(options[i]).c_str());
        POINT p{};
        GetCursorPos(&p);
        int id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (id > 0 && (size_t)id <= options.size() + 1)
        {
            draw_bibi_bi->gameFilter = id == 1 ? "" : options[id - 2];
            draw_bibi_bi->selectedRun.clear();
            draw_bibi_bi->runA.clear();
            draw_bibi_bi->runB.clear();
        }
        break;
    }

    case draw_batteryinfo_bi::ACT_OPEN_CAPTURES:
    {
        std::wstring dir = capture_bi::capturesDir();
        if (!dir.empty())
            ShellExecuteW(hwnd, L"open", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
        break;
    }

    case draw_batteryinfo_bi::ACT_CHECK_UPDATE:
        updater->checkAsync(hwnd);
        break;

    case draw_batteryinfo_bi::ACT_DOWNLOAD_UPDATE:
        updater->downloadAsync(hwnd);
        break;

    case draw_batteryinfo_bi::ACT_INSTALL_UPDATE:
        SaveSettings();

        if (restartMode != RESTART_NONE)
            break;

        if (updater->apply(&restartGuard))
        {
            restartMode = RESTART_UPDATED;
            DestroyWindow(hwnd);
        }
        else
        {
            MessageBoxW(hwnd,
                        i18n_bi::tr("msg.install_failed",
                            L"Could not install the update.\n"
                            L"If Kestrel is elevated, move it to an administrator-protected\n"
                            L"folder such as Program Files. Otherwise, make sure its current\n"
                            L"folder is writable and try again."),
                        L"Kestrel", MB_ICONWARNING | MB_OK);
        }
        break;

    case draw_batteryinfo_bi::ACT_PROFILES:
    case draw_batteryinfo_bi::ACT_SAVE_PROFILE:
        ShowProfiles(action == draw_batteryinfo_bi::ACT_SAVE_PROFILE);
        break;

    case draw_batteryinfo_bi::ACT_ROLLBACK:
        SaveSettings();

        if (restartMode != RESTART_NONE)
            break;

        if (updater->rollback(&restartGuard))
        {
            restartMode = RESTART_ROLLED_BACK;
            DestroyWindow(hwnd);
        }
        else
        {
            MessageBoxW(hwnd,
                        i18n_bi::tr("msg.rollback_failed", L"Could not restore the previous version."),
                        L"Kestrel", MB_ICONWARNING | MB_OK);
        }
        break;

    default:
        break;
    }
}

draw_batteryinfo_bi::diag_bi win_bi::BuildDiagnostics()
{
    draw_batteryinfo_bi::diag_bi diag;

    if (ru_bi)
    {
        std::vector<resource_usage_bi::AdapterInfo> diagAdapters;
        ru_bi->readSnapshot(&snapCpu, &snapRam, &snapGpu, &snapGpuBusyMs, &snapGpuBusyValid, &diagAdapters);
    }

    if (etwTrace)
    {
        diag.frameTiming = etwTrace->running() &&
                           ov_bi && ov_bi->hud.metrics[HUD_M_FPS].available;

        diag.process = measuredExe;
        if (!etwTrace->running())
            diag.frameReason = autostart_bi::isElevated()
                ? i18n_bi::tr("diag.refused", L"Trace session refused")
                : i18n_bi::tr("diag.denied", L"Needs administrator");
        else if (!diag.frameTiming)
            diag.frameReason = i18n_bi::tr("diag.wait", L"Waiting for frames");
    }
    else
    {
        diag.frameReason = i18n_bi::tr("diag.stopped", L"Not started");
    }

    if (ru_bi)
    {
        diag.cpuPower = snapCpu.packagePowerAvailable;
        diag.gpuName = snapGpu.gpuName;
        diag.threads = (int)snapCpu.CoreUsagePercents.size();
    }

    if (bi_bi)
    {
        diag.battery = bi_bi->present;
        diag.chemistry = bi_bi->info_static.Chemistry;
    }

    diag.hotkeys = hotkeys.allRegistered();
    if (!diag.hotkeys)
        diag.hotkeyReason = hotkeys.conflictSummary();

    return diag;
}

void win_bi::OnRightButtonDown([[maybe_unused]] WPARAM wParam, [[maybe_unused]] LPARAM lParam)
{
}

void win_bi::OnTimer(WPARAM wParam)
{
    if (!bi_bi)
        return;

    switch (wParam)
    {
    case 4:
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) KillTimer(hwnd, 4);
        else InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case 1:
    {
        // 1.4.4 taught TaggedIoctl to re-acquire the tag, but the timer still
        // threw the answer away: when Recover() also fails - battery pulled,
        // driver gone for good - the readings stayed frozen on their last good
        // values. present is what every battery row and the HUD metric gate on,
        // so clearing it is what turns them back into dashes. Both queries run
        // regardless; short-circuiting would skip the second one's recovery.
        bool infoOk = bi_bi->QueryBatteryInfo();
        bool statusOk = bi_bi->QueryBatteryStatus();
        bi_bi->present = infoOk && statusOk;
        bi_bi->QueryBatteryTemperature();
        batteryHistory.tick(bi_bi.get());

        if (IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
            draw_bibi_bi->selectedTab == draw_batteryinfo_bi::BATTERY_INFO)
        {
            ru_bi->readSnapshot(&snapCpu, &snapRam, &snapGpu, &snapGpuBusyMs, &snapGpuBusyValid, nullptr);
            draw_bibi_bi->sampleOverview(*ru_bi);
        }

        // Never partition the full capture on WM_PAINT (hover, resize, scroll).
        if (captureMgr.active() && IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
            draw_bibi_bi->selectedTab == draw_batteryinfo_bi::CAPTURE)
        {
            captureLowValid = captureMgr.getCapture().liveLow1Valid();
            if (captureLowValid)
                captureLow = captureMgr.getCapture().liveLow1Fps();
        }

        UpdateTrayTooltip();

        if (IsWindowVisible(hwnd) && !IsIconic(hwnd))
            InvalidateRect(hwnd, NULL, true);
        break;
    }

    case 2:
        bi_bi->QueryBatteryRemaining();
        if (IsWindowVisible(hwnd) && !IsIconic(hwnd))
            InvalidateRect(hwnd, NULL, true);
        break;

    case 3:
        if (ov_bi)
        {
            if (ov_bi->autoHideOverlay && !ov_bi->editingPosition())
            {
                HWND fg = GetForegroundWindow();
                bool gameRunning = false;

                // The desktop shell (Progman/WorkerW) and the taskbar are also
                // full-screen sized, so a naive size check treats "sitting on the
                // desktop" as a running game and un-hides the overlay. Exclude them.
                bool isShell = false;
                if (fg)
                {
                    if (fg == GetShellWindow())
                        isShell = true;
                    else
                    {
                        char cls[64] = {0};
                        GetClassNameA(fg, cls, sizeof(cls));
                        isShell = (strcmp(cls, "Progman") == 0 ||
                                   strcmp(cls, "WorkerW") == 0 ||
                                   strcmp(cls, "Shell_TrayWnd") == 0);
                    }
                }

                if (fg && !isShell)
                {
                    RECT wr;
                    if (GetWindowRect(fg, &wr))
                    {
                        HMONITOR monitor =
                            MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
                        MONITORINFO mi = {};
                        mi.cbSize = sizeof(mi);
                        if (monitor && GetMonitorInfoW(monitor, &mi))
                        {
                            int monitorW = mi.rcMonitor.right - mi.rcMonitor.left;
                            int monitorH = mi.rcMonitor.bottom - mi.rcMonitor.top;
                            gameRunning = (wr.right - wr.left) >= monitorW &&
                                          (wr.bottom - wr.top) >= monitorH;
                        }
                    }
                }

                bool wantShow = gameRunning && ov_bi->show_on_screen_display;

                if (wantShow && ov_bi->overlayAutoHidden)
                {
                    ov_bi->overlayAutoHidden = false;
                    ShowWindow(ov_bi->g_hwnd, SW_SHOWNOACTIVATE);
                }
                else if (!wantShow && !ov_bi->overlayAutoHidden && ov_bi->g_hwnd)
                {
                    ov_bi->overlayAutoHidden = true;
                    ShowWindow(ov_bi->g_hwnd, SW_HIDE);
                }
            }
            else if (ov_bi->overlayAutoHidden)
            {
                ov_bi->overlayAutoHidden = false;
                if (ov_bi->g_hwnd)
                    ShowWindow(ov_bi->g_hwnd, SW_SHOWNOACTIVATE);
            }

            DWORD foregroundPid = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
            bool switched = foregroundPid && foregroundPid != GetCurrentProcessId() && foregroundPid != lastProfilePid;
            bool preview = IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
                           (draw_bibi_bi->selectedTab == draw_batteryinfo_bi::SETTINGS ||
                            draw_bibi_bi->selectedTab == draw_batteryinfo_bi::ABOUT_ME);
            bool visible = ov_bi->show_on_screen_display && !ov_bi->overlayAutoHidden;
            bool needed = switched || preview || visible || captureMgr.active();
            const auto &hud = ov_bi->hud;
            const auto &cpu = ru_bi->cpuInfo;
            const auto &gpu = ru_bi->gpuInfo;
            const auto &ram = ru_bi->ramInfo;
            unsigned sensors = 0;
            if (cpu.show_UsagePercent || cpu.show_CoreUsagePercents) sensors |= sampling_bi::cpu;
            if (gpu.show_gpuLoad || hud.metrics[HUD_M_GPUMS].show || hud.showBottleneck)
                sensors |= sampling_bi::gpu;
            if (cpu.show_packagePower || gpu.show_gpuPower || hud.showEfficiency) sensors |= sampling_bi::power;
            if (gpu.show_vram || gpu.show_adapters) sensors |= sampling_bi::vram;
            if (cpu.show_cpuTemp || gpu.show_gpuTemp || gpu.show_gpuFan) sensors |= sampling_bi::thermal;
            if (ram.show_dwMemoryLoad || ram.show_ullTotalPhys || ram.show_ullAvailPhys ||
                ram.show_ullTotalPageFile || ram.show_ullAvailPageFile || ram.show_ullTotalVirtual ||
                ram.show_ullAvailVirtual || ram.show_ullAvailExtendedVirtual) sensors |= sampling_bi::ram;
            if (hud.showNetwork) sensors |= sampling_bi::network;
            if (hud.showDisk) sensors |= sampling_bi::disk;
            bool overview = IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
                            draw_bibi_bi->selectedTab == draw_batteryinfo_bi::BATTERY_INFO;
            auto plan = sampling_bi::schedule(sensors, ov_bi->refreshMs, visible, preview, overview,
                preview && draw_bibi_bi->selectedTab == draw_batteryinfo_bi::ABOUT_ME, captureMgr.active());
            ru_bi->setSensors(plan.sensors);
            ru_bi->setSamplerInterval(plan.sampleMs);
            if (refreshTimerMs != plan.refreshMs)
            {
                refreshTimerMs = plan.refreshMs;
                SetTimer(hwnd, 3, refreshTimerMs, nullptr);
            }
            if (needed)
                UpdateOverlayHud();
            else if (etwTrace)
                etwTrace->discardFrames();
        }
        else
        {
            collectFrames();
        }
        break;
    }
}

void win_bi::OnSetFocus([[maybe_unused]] HWND hwnd)
{
}

void win_bi::OnKillFocus([[maybe_unused]] HWND hwnd)
{
}

void win_bi::OnSysCommand(WPARAM wParam, LPARAM lParam)
{
    DefWindowProc(hwnd, WM_SYSCOMMAND, wParam, lParam);
}

void win_bi::OnGetMinMaxInfo(LPARAM lParam)
{
    float scale = (float)dpi_bi::forWindow(hwnd) / 96.0f;

    RECT frame = {0, 0,
                  (LONG)(WINDOW_DIP_W * scale + 0.5f),
                  (LONG)(WINDOW_DIP_H * scale + 0.5f)};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);

    MINMAXINFO *mmi = (MINMAXINFO *)lParam;
    mmi->ptMinTrackSize.x = frame.right - frame.left;
    mmi->ptMinTrackSize.y = frame.bottom - frame.top;
}

void win_bi::SelectProfile(const std::string &name)
{
    int oldRate = ov_bi->refreshMs;
    settings.setProfile(name);
    settings.applyTo(ru_bi.get(), ov_bi.get(), draw_bibi_bi.get(), bi_bi.get());
    draw_bibi_bi->profileChanged(name, currentProfileExe);
    if (oldRate != ov_bi->refreshMs)
    {
        refreshTimerMs = ov_bi->refreshMs;
        SetTimer(hwnd, 3, refreshTimerMs, nullptr);
    }
    ov_bi->updateClickThrough();
    if (!ov_bi->show_on_screen_display)
        ov_bi->DestroyOverlayWindow();
    else if (!ov_bi->g_hwnd)
        ov_bi->CreateOverlayWindow(hInstance, hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void win_bi::ShowProfiles(bool saveForGame)
{
    if (captureMgr.active())
        return;
    auto names = settings.profileList();
    auto current = settings.currentProfile();
    auto game = currentProfileExe;
    if (!game.empty() && !settings.hasProfile(game))
        names.insert(names.begin(), game);

    enum { GLOBAL = 1, RESET, COPY, FIRST = 10 };
    int selection = COPY;
    if (!saveForGame)
    {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        AppendMenuW(menu, MF_STRING | (current.empty() ? MF_CHECKED : 0), GLOBAL,
                    i18n_bi::tr("profile.global", L"Global settings"));
        for (size_t i = 0; i < names.size(); ++i)
        {
            auto title = paths_bi::utf8ToWide(names[i]);
            if (names[i] == game)
                title += L"   ·   " + std::wstring(i18n_bi::tr("profile.game", L"Game"));
            AppendMenuW(menu, MF_STRING | (names[i] == current ? MF_CHECKED : 0), FIRST + i, title.c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (!game.empty() && current != game)
        {
            std::wstring label = i18n_bi::tr("profile.copy", L"Copy current layout to");
            label += L"   " + paths_bi::utf8ToWide(game);
            AppendMenuW(menu, MF_STRING, COPY, label.c_str());
        }
        AppendMenuW(menu, MF_STRING | (current.empty() ? MF_GRAYED : 0), RESET,
                    i18n_bi::tr("profile.reset", L"Reset profile"));
        POINT p{};
        GetCursorPos(&p);
        selection = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
    }
    if (!selection || captureMgr.active())
        return;
    SaveSettings();
    std::string next;
    if (selection == RESET)
    {
        if (current.empty() || MessageBoxW(hwnd,
            i18n_bi::tr("profile.confirm", L"Restore global settings for this application?"),
            paths_bi::utf8ToWide(current).c_str(), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        settings.deleteProfile(current);
    }
    else if (selection == COPY)
    {
        if (game.empty())
        {
            MessageBoxW(hwnd, i18n_bi::tr("profile.missing", L"Focus the game first, then return to Kestrel."),
                        L"Kestrel", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (game == current)
            return;
        if (settings.hasProfile(game) && MessageBoxW(hwnd,
            i18n_bi::tr("profile.overwrite", L"Overwrite the saved profile?"),
            paths_bi::utf8ToWide(game).c_str(), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        if (!settings.copyProfile(game))
            return;
        next = game;
    }
    else if (selection >= FIRST && (size_t)(selection - FIRST) < names.size())
        next = names[selection - FIRST];
    SelectProfile(next);
    SaveSettings();
}

void win_bi::SaveSettings()
{
    settings.collectFrom(ru_bi.get(), ov_bi.get(), draw_bibi_bi.get(), bi_bi.get());
    settings.setString("ui.language", i18n_bi::language());
    settings.setInt("capture.duration", draw_bibi_bi->duration);
    settings.setBool("battery.history", batteryHistory.isEnabled());
    settings.setInt("battery.historyMinutes", batteryHistory.getIntervalMinutes());
    if (auto r = settings.save(); !r.ok())
        log_bi::write("settings: %s", r.error().c_str());
}

// UX-08: guided first-run. Native TaskDialog (comctl32 v6 is in the manifest) —
// The native dialog collects the overlay corner and startup preferences.
// user at the admin setting that unlocks frame timing. Strings go through i18n.
void win_bi::RunStartupWizard()
{
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    const int ID_ADMIN = 101;   // autostart elevated (frame timing)
    const int ID_BASIC = 102;   // continue, no autostart

    TASKDIALOG_BUTTON links[2] = {
        {ID_ADMIN, i18n_bi::tr("wizard.admin",
            L"Enable frame timing\nStart with Windows as administrator so FPS and "
            L"frame-time metrics work (uses ETW).")},
        {ID_BASIC, i18n_bi::tr("wizard.basic",
            L"Continue in basic mode\nBattery, CPU, GPU and power work without "
            L"administrator. You can change this later in Settings.")},
    };

    TASKDIALOG_BUTTON corners[4] = {
        {200, i18n_bi::tr("corner.tl", L"Top-left")},
        {201, i18n_bi::tr("corner.tr", L"Top-right")},
        {202, i18n_bi::tr("corner.bl", L"Bottom-left")},
        {203, i18n_bi::tr("corner.br", L"Bottom-right")},
    };

    TASKDIALOGCONFIG cfg = {};
    cfg.cbSize = sizeof(cfg);
    cfg.hwndParent = hwnd;
    cfg.hInstance = hInstance;
    cfg.dwFlags = TDF_USE_COMMAND_LINKS | TDF_POSITION_RELATIVE_TO_WINDOW;
    cfg.pszWindowTitle = i18n_bi::tr("wizard.title", L"Kestrel Setup");
    cfg.pszMainIcon = TD_INFORMATION_ICON;
    cfg.pszMainInstruction = i18n_bi::tr("wizard.welcome", L"Welcome to Kestrel");
    cfg.pszContent = i18n_bi::tr("wizard.intro",
        L"An always-on-top overlay for battery, system load and frame timing. "
        L"Choose where it sits and how it starts.");
    cfg.pButtons = links;
    cfg.cButtons = 2;
    cfg.pRadioButtons = corners;
    cfg.cRadioButtons = 4;
    cfg.nDefaultRadioButton = 200 + (int)ov_bi->corner;
    cfg.pszVerificationText = i18n_bi::tr("wizard.autostart",
        L"Start Kestrel automatically with Windows");

    int button = 0, radio = 0;
    BOOL autostart = FALSE;
    if (TaskDialogIndirect(&cfg, &button, &radio, &autostart) != S_OK)
        return;  // dialog failed to show; skip silently, settings still get saved

    if (radio >= 200 && radio <= 203)
        ov_bi->corner = (overlay_bi::corner_bi)(radio - 200);

    bool wantAdmin = (button == ID_ADMIN);

    // Admin implies elevated autostart; the checkbox is honored otherwise.
    if (wantAdmin)
    {
        if (!ru_bi->isStartAsAdminEnabled())
            ru_bi->toggleStartAsAdmin();  // sets elevated autostart
    }
    else if (autostart)
    {
        if (ru_bi->isStartAsAdminEnabled())
            ru_bi->toggleStartAsAdmin();  // drop elevation, keep normal autostart
        if (!ru_bi->isStartWithWindowsEnabled())
            ru_bi->enableStartWithWindows();
    }
    else if (ru_bi->isStartWithWindowsEnabled())
    {
        ru_bi->disableStartWithWindows();
    }

    ov_bi->UpdatePosition();
    SaveSettings();  // creates settings.ini so the wizard won't reappear
    log_bi::write("wizard: first-run setup applied (corner=%d, admin=%d, autostart=%d)",
                  (int)ov_bi->corner, wantAdmin ? 1 : 0, autostart ? 1 : 0);
}

void win_bi::OnClose()
{
    if (ru_bi && ru_bi->minimize_To_Tray)
    {
        // Hide only once the icon is really in the tray. Hiding first would
        // leave the app running with no window and no icon to bring it back.
        if (AddTrayIcon())
            ShowWindow(hwnd, SW_HIDE);
        else
            log_bi::write("tray: icon unavailable, keeping the window on screen");
    }
    else
        DestroyWindow(hwnd);
}

void win_bi::OnDestroy()
{
    if (destroyed)
        return;

    destroyed = true;

    KillTimer(hwnd, 4);
    KillTimer(hwnd, 1);
    KillTimer(hwnd, 2);
    KillTimer(hwnd, 3);
    hotkeys.unregisterAll(hwnd);
    RemoveTrayIcon();

    if (captureMgr.active())
    {
        collectFrames();
        captureMgr.stopActive();
    }
    captureMgr.waitForFinalize();

    SaveSettings();

    if (updater)
        updater->cancel();

    updater.reset();
    etwTrace.reset();
    ov_bi.reset();

    if (ru_bi)
    {
        ru_bi->stopSampler();
        ru_bi->cleanup();
    }

    draw_bibi_bi.reset();
    ru_bi.reset();
    bi_bi.reset();

    log_bi::shutdown();

    PostQuitMessage(0);
}

int WINAPI WinMain(HINSTANCE hInstance, [[maybe_unused]] HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
#ifdef _DEBUG
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    log_bi::init();

    int exitCode = 0;
    if (!waitForRestartParent(&exitCode))
    {
        log_bi::shutdown();
        return exitCode;
    }

    if (autostart_bi::handleCommandLine(lpCmdLine, &exitCode))
    {
        log_bi::shutdown();
        return exitCode;
    }

    if (handleSettingsCommandLine(&exitCode))
    {
        log_bi::shutdown();
        return exitCode;
    }

    bool fromTask = commandLineHasFlag(L"--from-task");
    bool autostarted = fromTask ||
                       commandLineHasFlag(L"--autostart");

    if (!fromTask && !autostart_bi::isElevated() && autostart_bi::taskPointsToThisExe())
    {
        log_bi::write("not elevated but task exists, relaunching through Task Scheduler");
        if (autostart_bi::runTask())
        {
            log_bi::shutdown();
            return 0;
        }
        log_bi::write("relaunch failed, continuing without elevation");
    }

    // Portable install: no scheduled task is possible from a user-writable
    // directory, so honour the same setting with a UAC prompt instead. A
    // declined prompt just continues unelevated - never a relaunch loop,
    // because the elevated child takes the isElevated() branch out.
    // FindWindow first so double-clicking the exe while it already runs stays a
    // "focus the existing window" and does not pop a pointless UAC prompt.
    if (!autostart_bi::isElevated() && autostart_bi::elevationRequested() &&
        !FindWindowA(APP_WINDOW_CLASS, NULL))
    {
        if (autostart_bi::elevateSelf())
        {
            log_bi::shutdown();
            return 0;
        }
        log_bi::write("elevated relaunch failed, continuing without elevation");
    }

    HANDLE instanceMutex = CreateMutexW(NULL, TRUE, APP_MUTEX_NAME_WIDE);
    if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = FindWindowA(APP_WINDOW_CLASS, NULL);
        if (existing)
        {
            log_bi::write("another instance is already running, focusing it");
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }

        // Releases before 1.4.2 started the replacement before the old process
        // released this mutex. Keep that one-time upgrade path working.
        DWORD waitResult = WaitForSingleObject(instanceMutex, 15000);
        if (waitResult != WAIT_ABANDONED && waitResult != WAIT_OBJECT_0)
        {
            log_bi::write("another instance is still running; exiting");
            CloseHandle(instanceMutex);
            log_bi::shutdown();
            return 0;
        }
        log_bi::write("previous instance exited; taking over");
    }

    int result = 0;
    win_bi::restart_request_bi restartRequest = win_bi::RESTART_NONE;
    HANDLE restartGuard = INVALID_HANDLE_VALUE;
    {
        win_bi mainWindow(hInstance);
        if (mainWindow.Register() && mainWindow.Create(nCmdShow, autostarted))
        {
            result = (int)mainWindow.RunMessageLoop();
        }
        restartRequest = mainWindow.restartRequest();
        restartGuard = mainWindow.takeRestartGuard();
    }

    if (instanceMutex)
    {
        ReleaseMutex(instanceMutex);
        CloseHandle(instanceMutex);
    }

    if (restartRequest != win_bi::RESTART_NONE)
    {
        std::wstring exe = paths_bi::exePathWide();
        bool launched = restartGuard != INVALID_HANDLE_VALUE &&
                        launchReplacement(exe);

        if (restartGuard != INVALID_HANDLE_VALUE)
        {
            CloseHandle(restartGuard);
            restartGuard = INVALID_HANDLE_VALUE;
        }

        if (!launched)
        {
            bool restored = restoreAfterLaunchFailure(restartRequest, exe);
            MessageBoxW(
                NULL,
                restored
                    ? i18n_bi::tr("msg.restart_restored",
                        L"Kestrel could not start the replacement program. "
                        L"The previous file layout was restored.")
                    : i18n_bi::tr("msg.restart_failed",
                        L"Kestrel could not start the replacement program, and "
                        L"automatic file recovery also failed. Reinstall Kestrel "
                        L"from the official release."),
                L"Kestrel", MB_ICONERROR | MB_OK);
            result = 4;
        }
    }

    log_bi::shutdown();
    return result;
}

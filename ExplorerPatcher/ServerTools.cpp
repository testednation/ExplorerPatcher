#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include "ServerTools.h"
#include "XPAddressBar.h"
#include "BuildGuard.h"
#include "osutility.h"
#include "../version.h"
#include <ShellAPI.h>
#include <ShlObj.h>
#include <Shlwapi.h>
#include <Psapi.h>
#include <dwmapi.h>
#include <stdio.h>
#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
    constexpr wchar_t kBadgeClassName[] = L"EP_ServerStatusBadgeWnd";
    constexpr wchar_t kRegEpKey[] = L"Software\\ExplorerPatcher";
    constexpr wchar_t kValBadgeMode[] = L"ServerStatusBadge";
    constexpr wchar_t kValRdpLowBw[] = L"ServerRdpLowBandwidth";
    constexpr wchar_t kValXpBackspace[] = L"XPBackspaceGoesUp";

    constexpr int kHotkeyServerMenuId = 0x4553; // 'ES'
    constexpr UINT_PTR kTimerTelemetryId = 1;
    constexpr UINT kMsgReload = WM_APP + 0x51;

    constexpr UINT kCmdSrvManager = 3001;
    constexpr UINT kCmdServices = 3002;
    constexpr UINT kCmdEventVwr = 3003;
    constexpr UINT kCmdTaskSchd = 3004;
    constexpr UINT kCmdHyperV = 3005;
    constexpr UINT kCmdFailover = 3006;
    constexpr UINT kCmdCompMgmt = 3007;
    constexpr UINT kCmdDiskMgmt = 3008;
    constexpr UINT kCmdDevMgmt = 3009;
    constexpr UINT kCmdRegedit = 3010;
    constexpr UINT kCmdSconfig = 3011;
    constexpr UINT kCmdAdminTerminal = 3012;
    constexpr UINT kCmdPwsh7 = 3014;
    constexpr UINT kCmdWslc = 3015;
    constexpr UINT kCmdEntraId = 3016;
    constexpr UINT kCmdMstsc = 3013;
    constexpr UINT kCmdRdpMruBase = 3100; // 3100..3115

    constexpr UINT kCmdCopyHost = 3201;
    constexpr UINT kCmdCopyIp = 3202;
    constexpr UINT kCmdCopyBuild = 3203;
    constexpr UINT kCmdExportDiag = 3204;
    constexpr UINT kCmdQuickLaunch = 3205;
    constexpr UINT kCmdHideBadge = 3206;

    struct ServerToolsState
    {
        HWND hwnd = nullptr;
        HFONT hFont = nullptr;
        HBRUSH hBgBrush = nullptr;
        UINT dpi = 96;
        bool darkMode = true;
        bool hotkeyRegistered = false;

        DWORD badgeMode = EP_SERVER_BADGE_AUTO;
        DWORD rdpLowBandwidth = 1;
        std::atomic<DWORD> xpBackspaceGoesUp{ 1 };

        ULONGLONG prevIdle = 0;
        ULONGLONG prevKernel = 0;
        ULONGLONG prevUser = 0;
        int cpuPct = 0;
        int ramPct = 0;

        std::wstring hostName;
        std::wstring ipAddr;
        std::wstring buildStr;
        std::wstring displayText;
    };

    ServerToolsState g_srv;
    volatile LONG g_srvStarted = 0;
    HHOOK g_hExplorerKeyHook = nullptr;

    int ScaleDip(int dip, UINT dpi)
    {
        return MulDiv(dip, static_cast<int>(dpi), 96);
    }

    DWORD ReadRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD defaultVal)
    {
        DWORD val = defaultVal;
        DWORD cb = sizeof(val);
        if (RegGetValueW(root, subKey, valueName, RRF_RT_REG_DWORD, nullptr, &val, &cb) == ERROR_SUCCESS)
            return val;
        return defaultVal;
    }

    void WriteRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD val)
    {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
        {
            RegSetValueExW(hKey, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
            RegCloseKey(hKey);
        }
    }

    bool QuerySystemDarkTaskbar()
    {
        return ReadRegDword(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"SystemUsesLightTheme",
            0
        ) == 0;
    }

    bool IsFullscreenActive()
    {
        QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
        if (SUCCEEDED(SHQueryUserNotificationState(&state)))
        {
            if (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_BUSY)
                return true;
        }
        return false;
    }

    void CopyTextToClipboard(HWND hwndOwner, const std::wstring& text)
    {
        if (text.empty()) return;
        if (!OpenClipboard(hwndOwner)) return;
        EmptyClipboard();
        size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem)
        {
            void* ptr = GlobalLock(hMem);
            if (ptr)
            {
                memcpy(ptr, text.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            }
            else
            {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
    }

    void LaunchItem(HWND hwndOwner, const wchar_t* file, const wchar_t* params, bool elevate)
    {
        SHELLEXECUTEINFOW sei = {};
        sei.cbSize = sizeof(sei);
        sei.hwnd = hwndOwner;
        sei.lpVerb = elevate ? L"runas" : L"open";
        sei.lpFile = file;
        sei.lpParameters = params;
        sei.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&sei);
    }

    std::wstring QueryHostName()
    {
        wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1] = {};
        DWORD sz = static_cast<DWORD>(sizeof(buf) / sizeof(buf[0]));
        if (GetComputerNameW(buf, &sz) && buf[0])
            return buf;
        return L"HOST";
    }

    std::wstring QueryPrimaryIpv4()
    {
        ULONG bufLen = 16384;
        std::vector<BYTE> buffer(bufLen);
        auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        DWORD ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, addrs, &bufLen);
        if (ret == ERROR_BUFFER_OVERFLOW)
        {
            buffer.resize(bufLen);
            addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
            ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, addrs, &bufLen);
        }
        if (ret != NO_ERROR) return L"";

        for (auto* a = addrs; a != nullptr; a = a->Next)
        {
            if (a->OperStatus != IfOperStatusUp) continue;
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (auto* u = a->FirstUnicastAddress; u != nullptr; u = u->Next)
            {
                if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
                auto* sin = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                wchar_t ipBuf[64] = {};
                if (InetNtopW(AF_INET, &sin->sin_addr, ipBuf, 64))
                {
                    if (wcsncmp(ipBuf, L"169.254.", 8) != 0)
                        return ipBuf;
                }
            }
        }
        return L"";
    }

    void UpdateTelemetry(ServerToolsState& s)
    {
        FILETIME ftIdle = {}, ftKernel = {}, ftUser = {};
        if (GetSystemTimes(&ftIdle, &ftKernel, &ftUser))
        {
            ULARGE_INTEGER uIdle, uKernel, uUser;
            uIdle.LowPart = ftIdle.dwLowDateTime;     uIdle.HighPart = ftIdle.dwHighDateTime;
            uKernel.LowPart = ftKernel.dwLowDateTime; uKernel.HighPart = ftKernel.dwHighDateTime;
            uUser.LowPart = ftUser.dwLowDateTime;     uUser.HighPart = ftUser.dwHighDateTime;

            if (s.prevKernel != 0 || s.prevUser != 0)
            {
                ULONGLONG dIdle = uIdle.QuadPart - s.prevIdle;
                ULONGLONG dTotal = (uKernel.QuadPart - s.prevKernel) + (uUser.QuadPart - s.prevUser);
                if (dTotal > 0 && dTotal >= dIdle)
                    s.cpuPct = static_cast<int>(((dTotal - dIdle) * 100ULL) / dTotal);
            }
            s.prevIdle = uIdle.QuadPart;
            s.prevKernel = uKernel.QuadPart;
            s.prevUser = uUser.QuadPart;
        }

        MEMORYSTATUSEX ms = { sizeof(ms) };
        if (GlobalMemoryStatusEx(&ms))
            s.ramPct = static_cast<int>(ms.dwMemoryLoad);

        if (s.hostName.empty()) s.hostName = QueryHostName();
        static int s_ipTick = 0;
        if (s.ipAddr.empty() || (++s_ipTick % 15) == 0)
            s.ipAddr = QueryPrimaryIpv4();

        InitializeGlobalVersionAndUBR();
        wchar_t bBuf[64];
        swprintf_s(bBuf, L"%u.%u", global_rovi.dwBuildNumber, global_ubr);
        s.buildStr = bBuf;

        wchar_t text[256];
        bool isRdp = (GetSystemMetrics(SM_REMOTESESSION) != 0);
        const wchar_t* insiderTag = IsWindowsServer2028Insider() ? L"[2028] " : L"";
        if (!s.ipAddr.empty())
        {
            swprintf_s(text, L"%s%s%s | %s | CPU %d%% RAM %d%% | %s",
                isRdp ? L"[RDP] " : L"",
                insiderTag,
                s.hostName.c_str(), s.ipAddr.c_str(), s.cpuPct, s.ramPct, s.buildStr.c_str());
        }
        else
        {
            swprintf_s(text, L"%s%s%s | CPU %d%% RAM %d%% | %s",
                isRdp ? L"[RDP] " : L"",
                insiderTag,
                s.hostName.c_str(), s.cpuPct, s.ramPct, s.buildStr.c_str());
        }
        s.displayText = text;
    }

    bool ShouldShowBadge(const ServerToolsState& s)
    {
        if (s.badgeMode == EP_SERVER_BADGE_DISABLED) return false;
        if (s.badgeMode == EP_SERVER_BADGE_ALWAYS) return true;
        return IsWindowsServer() != FALSE;
    }

    void UpdateBadgeResources(ServerToolsState& s)
    {
        if (s.hFont) { DeleteObject(s.hFont); s.hFont = nullptr; }
        if (s.hBgBrush) { DeleteObject(s.hBgBrush); s.hBgBrush = nullptr; }

        int fontHeight = -MulDiv(8, static_cast<int>(s.dpi), 72);
        s.hFont = CreateFontW(fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        s.hBgBrush = CreateSolidBrush(s.darkMode ? RGB(32, 32, 32) : RGB(243, 243, 243));
    }

    void UpdateBadgePlacement(ServerToolsState& s)
    {
        if (!s.hwnd) return;
        if (!ShouldShowBadge(s) || IsFullscreenActive())
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        HWND hTray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!hTray || !IsWindowVisible(hTray))
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        RECT rcTray = {};
        if (!GetWindowRect(hTray, &rcTray)) return;
        int trayW = rcTray.right - rcTray.left;
        int trayH = rcTray.bottom - rcTray.top;
        if (trayW <= trayH || trayH <= 10)
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        // Measure required width for display text
        HDC hdc = GetDC(s.hwnd);
        SIZE szText = { ScaleDip(220, s.dpi), ScaleDip(20, s.dpi) };
        if (hdc)
        {
            HGDIOBJ oldF = SelectObject(hdc, s.hFont);
            GetTextExtentPoint32W(hdc, s.displayText.c_str(), static_cast<int>(s.displayText.size()), &szText);
            SelectObject(hdc, oldF);
            ReleaseDC(s.hwnd, hdc);
        }

        int badgeW = szText.cx + ScaleDip(16, s.dpi);
        int badgeH = (std::min)(ScaleDip(24, s.dpi), (std::max)(ScaleDip(20, s.dpi), trayH - 6));

        int rightAnchor = rcTray.right - ScaleDip(12, s.dpi);
        HWND hNotify = FindWindowExW(hTray, nullptr, L"TrayNotifyWnd", nullptr);
        if (hNotify && IsWindowVisible(hNotify))
        {
            RECT rcNotify = {};
            if (GetWindowRect(hNotify, &rcNotify) && rcNotify.left > rcTray.left + ScaleDip(120, s.dpi))
                rightAnchor = rcNotify.left - ScaleDip(8, s.dpi);
        }

        // Reserve space for docked XP Address Bar so they never overlap
        rightAnchor -= XPAddressBar_GetDockedReservedWidthPx();

        int x = rightAnchor - badgeW;
        int y = rcTray.top + (trayH - badgeH) / 2;

        // Avoid encroaching on the left third of the taskbar
        if (x < rcTray.left + trayW / 3)
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        RECT rcCur = {};
        GetWindowRect(s.hwnd, &rcCur);
        bool vis = IsWindowVisible(s.hwnd) != FALSE;
        bool same = (rcCur.left == x && rcCur.top == y && (rcCur.right - rcCur.left) == badgeW && (rcCur.bottom - rcCur.top) == badgeH);
        if (!same || !vis)
        {
            SetWindowPos(s.hwnd, HWND_TOPMOST, x, y, badgeW, badgeH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        InvalidateRect(s.hwnd, nullptr, FALSE);
    }

    void ShowBadgeContextMenu(ServerToolsState& s, POINT pt)
    {
        HMENU hMenu = CreatePopupMenu();
        if (!hMenu) return;

        AppendMenuW(hMenu, MF_STRING, kCmdSrvManager, L"Server Admin & RDP Menu...");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, kCmdCopyHost, (L"Copy Hostname (" + s.hostName + L")").c_str());
        if (!s.ipAddr.empty())
            AppendMenuW(hMenu, MF_STRING, kCmdCopyIp, (L"Copy IPv4 (" + s.ipAddr + L")").c_str());
        AppendMenuW(hMenu, MF_STRING, kCmdCopyBuild, (L"Copy OS Build (" + std::wstring(GetWindowsVersionDisplayName()) + L" " + s.buildStr + L")").c_str());
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, kCmdQuickLaunch, L"Setup Classic XP Quick Launch");
        AppendMenuW(hMenu, MF_STRING, kCmdExportDiag, L"Export Diagnostics Bundle to Desktop");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, kCmdHideBadge, L"Hide Server Status Badge");

        SetForegroundWindow(s.hwnd);
        UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, s.hwnd, nullptr);
        DestroyMenu(hMenu);

        switch (cmd)
        {
        case kCmdSrvManager:  ServerTools_ShowAdminMenu(s.hwnd, pt); break;
        case kCmdCopyHost:    CopyTextToClipboard(s.hwnd, s.hostName); break;
        case kCmdCopyIp:      CopyTextToClipboard(s.hwnd, s.ipAddr); break;
        case kCmdCopyBuild:   CopyTextToClipboard(s.hwnd, std::wstring(GetWindowsVersionDisplayName()) + L" " + s.buildStr); break;
        case kCmdQuickLaunch: ServerTools_SetupClassicQuickLaunch(s.hwnd); break;
        case kCmdExportDiag:  ServerTools_ExportDiagnosticsBundle(s.hwnd); break;
        case kCmdHideBadge:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBadgeMode, EP_SERVER_BADGE_DISABLED);
            PostMessageW(s.hwnd, kMsgReload, 0, 0);
            break;
        }
    }

    LRESULT CALLBACK BadgeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_CREATE:
            g_srv.hwnd = hwnd;
            g_srv.dpi = GetDpiForWindow(hwnd);
            if (g_srv.dpi == 0) g_srv.dpi = 96;
            UpdateBadgeResources(g_srv);
            UpdateTelemetry(g_srv);

            if (RegisterHotKey(hwnd, kHotkeyServerMenuId, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'S') ||
                RegisterHotKey(hwnd, kHotkeyServerMenuId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'S'))
            {
                g_srv.hotkeyRegistered = true;
            }

            SetTimer(hwnd, kTimerTelemetryId, ServerTools_IsRdpLowBandwidthActive() ? 3000u : 2000u, nullptr);
            UpdateBadgePlacement(g_srv);
            return 0;

        case WM_HOTKEY:
            if (wParam == kHotkeyServerMenuId)
            {
                POINT pt = {};
                GetCursorPos(&pt);
                ServerTools_ShowAdminMenu(hwnd, pt);
                return 0;
            }
            break;

        case WM_LBUTTONUP:
        {
            POINT pt = {};
            GetCursorPos(&pt);
            ServerTools_ShowAdminMenu(hwnd, pt);
            return 0;
        }

        case WM_CONTEXTMENU:
        {
            POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            if (pt.x == -1 && pt.y == -1) GetCursorPos(&pt);
            ShowBadgeContextMenu(g_srv, pt);
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps = {};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_srv.hBgBrush);

            HPEN hPen = CreatePen(PS_SOLID, 1, g_srv.darkMode ? RGB(64, 64, 64) : RGB(195, 195, 195));
            HGDIOBJ oldPen = SelectObject(hdc, hPen);
            HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, ScaleDip(4, g_srv.dpi), ScaleDip(4, g_srv.dpi));
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(hPen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_srv.darkMode ? RGB(224, 224, 224) : RGB(30, 30, 30));
            HGDIOBJ oldFont = SelectObject(hdc, g_srv.hFont);
            DrawTextW(hdc, g_srv.displayText.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldFont);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_TIMER:
            if (wParam == kTimerTelemetryId)
            {
                bool dark = QuerySystemDarkTaskbar();
                if (dark != g_srv.darkMode)
                {
                    g_srv.darkMode = dark;
                    UpdateBadgeResources(g_srv);
                }
                if (ShouldShowBadge(g_srv))
                    UpdateTelemetry(g_srv);
                UpdateBadgePlacement(g_srv);
            }
            return 0;

        case WM_DPICHANGED:
            g_srv.dpi = HIWORD(wParam);
            UpdateBadgeResources(g_srv);
            UpdateBadgePlacement(g_srv);
            return 0;

        case kMsgReload:
            g_srv.badgeMode = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBadgeMode, EP_SERVER_BADGE_AUTO);
            g_srv.rdpLowBandwidth = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValRdpLowBw, 1);
            g_srv.xpBackspaceGoesUp.store(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValXpBackspace, 1));
            g_srv.darkMode = QuerySystemDarkTaskbar();
            UpdateBadgeResources(g_srv);
            UpdateTelemetry(g_srv);
            UpdateBadgePlacement(g_srv);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerTelemetryId);
            if (g_srv.hotkeyRegistered) { UnregisterHotKey(hwnd, kHotkeyServerMenuId); g_srv.hotkeyRegistered = false; }
            if (g_srv.hFont) { DeleteObject(g_srv.hFont); g_srv.hFont = nullptr; }
            if (g_srv.hBgBrush) { DeleteObject(g_srv.hBgBrush); g_srv.hBgBrush = nullptr; }
            g_srv.hwnd = nullptr;
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    // -------------------------------------------------------------------------
    // ServerTools background UI & Explorer Backspace-Up hook thread
    // -------------------------------------------------------------------------
    DWORD WINAPI ServerToolsThreadProc(LPVOID)
    {
        Sleep(1800);
        HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        g_srv.badgeMode = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBadgeMode, EP_SERVER_BADGE_AUTO);
        g_srv.rdpLowBandwidth = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValRdpLowBw, 1);
        g_srv.xpBackspaceGoesUp.store(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValXpBackspace, 1));
        g_srv.darkMode = QuerySystemDarkTaskbar();

        // Log Build Guard and RDP status on startup
        wchar_t bgMsg[256] = {};
        BuildGuard_Evaluate(bgMsg, 256);
        wprintf(L"[ServerTools] %s\n", bgMsg);
        if (ServerTools_IsRdpLowBandwidthActive())
            wprintf(L"[ServerTools] Remote Desktop session detected; low-bandwidth visual mode active.\n");

        // Install lightweight keyboard hook for Explorer Backspace -> Up one folder
        g_hExplorerKeyHook = SetWindowsHookExW(WH_KEYBOARD_LL, [](int nCode, WPARAM wp, LPARAM lp) -> LRESULT
        {
            if (nCode == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && g_srv.xpBackspaceGoesUp.load() != 0)
            {
                auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
                if (kb && kb->vkCode == VK_BACK && (kb->flags & LLKHF_INJECTED) == 0 &&
                    (GetAsyncKeyState(VK_CONTROL) & 0x8000) == 0 &&
                    (GetAsyncKeyState(VK_MENU) & 0x8000) == 0 &&
                    (GetAsyncKeyState(VK_SHIFT) & 0x8000) == 0)
                {
                    HWND hFg = GetForegroundWindow();
                    wchar_t rootCls[64] = {};
                    if (hFg && GetClassNameW(hFg, rootCls, 64) && _wcsicmp(rootCls, L"CabinetWClass") == 0)
                    {
                        GUITHREADINFO gti = { sizeof(gti) };
                        DWORD tid = GetWindowThreadProcessId(hFg, nullptr);
                        if (GetGUIThreadInfo(tid, &gti) && gti.hwndFocus)
                        {
                            wchar_t focusCls[64] = {};
                            GetClassNameW(gti.hwndFocus, focusCls, 64);
                            if (_wcsicmp(focusCls, L"DirectUIHWND") == 0 || _wcsicmp(focusCls, L"SysListView32") == 0)
                            {
                                INPUT inputs[4] = {};
                                inputs[0].type = INPUT_KEYBOARD; inputs[0].ki.wVk = VK_MENU;
                                inputs[1].type = INPUT_KEYBOARD; inputs[1].ki.wVk = VK_UP;
                                inputs[2].type = INPUT_KEYBOARD; inputs[2].ki.wVk = VK_UP;   inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
                                inputs[3].type = INPUT_KEYBOARD; inputs[3].ki.wVk = VK_MENU; inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
                                SendInput(4, inputs, sizeof(INPUT));
                                return 1;
                            }
                        }
                    }
                }
            }
            return CallNextHookEx(g_hExplorerKeyHook, nCode, wp, lp);
        }, GetModuleHandleW(nullptr), 0);

        WNDCLASSEXW wc = { sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = BadgeWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.lpszClassName = kBadgeClassName;
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            kBadgeClassName,
            L"Server Status Badge",
            WS_POPUP,
            0, 0, 220, 24,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
        );

        if (hwnd)
        {
            MSG msg = {};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        if (g_hExplorerKeyHook)
        {
            UnhookWindowsHookEx(g_hExplorerKeyHook);
            g_hExplorerKeyHook = nullptr;
        }
        if (SUCCEEDED(hrCo)) CoUninitialize();
        return 0;
    }

    bool CreateShortcutLnk(const std::wstring& targetPath, const std::wstring& lnkPath, const std::wstring& desc)
    {
        IShellLinkW* psl = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&psl));
        if (FAILED(hr) || !psl) return false;

        psl->SetPath(targetPath.c_str());
        psl->SetDescription(desc.c_str());

        IPersistFile* ppf = nullptr;
        bool ok = false;
        if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf))) && ppf)
        {
            ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
            ppf->Release();
        }
        psl->Release();
        return ok;
    }
}

extern "C" void ServerTools_Start(void)
{
    if (InterlockedCompareExchange(&g_srvStarted, 1, 0) != 0)
        return;

    HANDLE hThread = CreateThread(nullptr, 0, ServerToolsThreadProc, nullptr, 0, nullptr);
    if (hThread) CloseHandle(hThread);
}

extern "C" void ServerTools_ReloadSettings(void)
{
    g_srv.rdpLowBandwidth = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValRdpLowBw, 1);
    g_srv.xpBackspaceGoesUp.store(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValXpBackspace, 1));
    if (g_srv.hwnd && IsWindow(g_srv.hwnd))
        PostMessageW(g_srv.hwnd, kMsgReload, 0, 0);
}

extern "C" BOOL ServerTools_IsRdpLowBandwidthActive(void)
{
    if (GetSystemMetrics(SM_REMOTESESSION) == 0)
        return FALSE;
    return ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValRdpLowBw, 1) != 0 ? TRUE : FALSE;
}

extern "C" void ServerTools_ShowAdminMenu(HWND hwndOwner, POINT ptScreen)
{
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, kCmdSrvManager,    L"Server Manager");
    AppendMenuW(hMenu, MF_STRING, kCmdServices,      L"Services (services.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdEventVwr,      L"Event Viewer (eventvwr.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdTaskSchd,      L"Task Scheduler (taskschd.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdHyperV,        L"Hyper-V Manager (virtmgmt.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdFailover,      L"Failover Cluster Manager (cluadmin.msc)");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, kCmdCompMgmt,      L"Computer Management (compmgmt.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdDiskMgmt,      L"Disk Management (diskmgmt.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdDevMgmt,       L"Device Manager (devmgmt.msc)");
    AppendMenuW(hMenu, MF_STRING, kCmdRegedit,       L"Registry Editor (regedit)");
    AppendMenuW(hMenu, MF_STRING, kCmdSconfig,       L"Server Configuration (sconfig)");
    AppendMenuW(hMenu, MF_STRING, kCmdAdminTerminal, L"Admin Terminal / PowerShell");
    wchar_t pwshProbe[MAX_PATH] = {};
    bool hasPwsh7 = (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, pwshProbe, nullptr) > 0);
    if (hasPwsh7 || IsWindowsServer2028Insider())
        AppendMenuW(hMenu, MF_STRING, kCmdPwsh7, L"PowerShell 7 (Admin / pwsh)");
    wchar_t wslcProbe[MAX_PATH] = {};
    bool hasWslc = (SearchPathW(nullptr, L"wslc.exe", nullptr, MAX_PATH, wslcProbe, nullptr) > 0);
    if (hasWslc || IsWindowsServer2028Insider())
        AppendMenuW(hMenu, MF_STRING, kCmdWslc, L"WSLc Linux Containers (wslc)");
    if (IsWindowsServer2028Insider())
        AppendMenuW(hMenu, MF_STRING, kCmdEntraId, L"Entra ID / Work or School Account");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // Dynamic Recent RDP Connections submenu
    std::vector<std::wstring> rdpHosts;
    HKEY hRdp = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Terminal Server Client\\Default", 0, KEY_READ, &hRdp) == ERROR_SUCCESS)
    {
        for (int i = 0; i < 10; ++i)
        {
            wchar_t valName[16];
            swprintf_s(valName, L"MRU%d", i);
            wchar_t host[256] = {};
            DWORD cb = sizeof(host);
            DWORD type = 0;
            if (RegQueryValueExW(hRdp, valName, nullptr, &type, reinterpret_cast<LPBYTE>(host), &cb) == ERROR_SUCCESS && type == REG_SZ && host[0])
                rdpHosts.emplace_back(host);
        }
        RegCloseKey(hRdp);
    }

    HMENU hRdpMenu = CreatePopupMenu();
    if (hRdpMenu)
    {
        AppendMenuW(hRdpMenu, MF_STRING, kCmdMstsc, L"Open Remote Desktop Connection (mstsc)...");
        if (!rdpHosts.empty())
        {
            AppendMenuW(hRdpMenu, MF_SEPARATOR, 0, nullptr);
            for (size_t i = 0; i < rdpHosts.size() && i < 10; ++i)
                AppendMenuW(hRdpMenu, MF_STRING, kCmdRdpMruBase + static_cast<UINT>(i), rdpHosts[i].c_str());
        }
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hRdpMenu), L"RDP Quick-Connect");
    }

    if (hwndOwner) SetForegroundWindow(hwndOwner);
    UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, 0, hwndOwner, nullptr);
    DestroyMenu(hMenu);

    if (cmd >= kCmdRdpMruBase && cmd < kCmdRdpMruBase + rdpHosts.size())
    {
        std::wstring args = L"/v:" + rdpHosts[cmd - kCmdRdpMruBase];
        LaunchItem(hwndOwner, L"mstsc.exe", args.c_str(), false);
        return;
    }

    switch (cmd)
    {
    case kCmdSrvManager:    LaunchItem(hwndOwner, L"ServerManager.exe", nullptr, false); break;
    case kCmdServices:      LaunchItem(hwndOwner, L"services.msc", nullptr, false); break;
    case kCmdEventVwr:      LaunchItem(hwndOwner, L"eventvwr.msc", nullptr, false); break;
    case kCmdTaskSchd:      LaunchItem(hwndOwner, L"taskschd.msc", nullptr, false); break;
    case kCmdHyperV:        LaunchItem(hwndOwner, L"virtmgmt.msc", nullptr, false); break;
    case kCmdFailover:      LaunchItem(hwndOwner, L"cluadmin.msc", nullptr, false); break;
    case kCmdCompMgmt:      LaunchItem(hwndOwner, L"compmgmt.msc", nullptr, false); break;
    case kCmdDiskMgmt:      LaunchItem(hwndOwner, L"diskmgmt.msc", nullptr, false); break;
    case kCmdDevMgmt:       LaunchItem(hwndOwner, L"devmgmt.msc", nullptr, false); break;
    case kCmdRegedit:       LaunchItem(hwndOwner, L"regedit.exe", nullptr, true); break;
    case kCmdSconfig:       LaunchItem(hwndOwner, L"cmd.exe", L"/c start sconfig", true); break;
    case kCmdAdminTerminal:
    {
        wchar_t found[MAX_PATH] = {};
        if (SearchPathW(nullptr, L"wt.exe", nullptr, MAX_PATH, found, nullptr) > 0)
            LaunchItem(hwndOwner, found, nullptr, true);
        else if (hasPwsh7)
            LaunchItem(hwndOwner, pwshProbe, nullptr, true);
        else
            LaunchItem(hwndOwner, L"powershell.exe", nullptr, true);
        break;
    }
    case kCmdPwsh7:
        LaunchItem(hwndOwner, hasPwsh7 ? pwshProbe : L"pwsh.exe", nullptr, true);
        break;
    case kCmdWslc:
        LaunchItem(hwndOwner, L"cmd.exe", L"/k wslc --help", true);
        break;
    case kCmdEntraId:
        LaunchItem(hwndOwner, L"ms-settings:workplace", nullptr, false);
        break;
    case kCmdMstsc:         LaunchItem(hwndOwner, L"mstsc.exe", nullptr, false); break;
    }
}

extern "C" void ServerTools_ExportDiagnosticsBundle(HWND hwndOwner)
{
    wchar_t desktop[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, SHGFP_TYPE_CURRENT, desktop)))
        return;

    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    std::wstring folder = std::wstring(desktop) + L"\\ExplorerPatcher_Diagnostics_" + stamp;
    std::wstring zipPath = folder + L".zip";
    CreateDirectoryW(folder.c_str(), nullptr);

    // 1. system_info.txt
    {
        FILE* f = nullptr;
        std::wstring p = folder + L"\\system_info.txt";
        if (_wfopen_s(&f, p.c_str(), L"w, ccs=UTF-8") == 0 && f)
        {
            InitializeGlobalVersionAndUBR();
            wchar_t bgStatus[256] = {};
            BuildGuard_Evaluate(bgStatus, 256);
            wchar_t edition[64] = {};
            wchar_t buildLab[128] = {};
            wchar_t pwshPath[MAX_PATH] = {};
            bool hasPwsh = (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, pwshPath, nullptr) > 0);

            fwprintf(f, L"ExplorerPatcher Diagnostics Bundle\n");
            fwprintf(f, L"==================================\n");
            fwprintf(f, L"Timestamp (Local): %04u-%02u-%02u %02u:%02u:%02u\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
            fwprintf(f, L"ExplorerPatcher Version: %hs\n", VER_WITH_DOTS);
#if defined(_M_ARM64)
            fwprintf(f, L"Architecture: ARM64\n");
#else
            fwprintf(f, L"Architecture: x64\n");
#endif
            fwprintf(f, L"OS Display Name: %s\n", GetWindowsVersionDisplayName());
            if (GetWindowsServerEditionName(edition, ARRAYSIZE(edition)))
                fwprintf(f, L"Server Edition: %s\n", edition);
            fwprintf(f, L"OS Build: %u.%u.%u.%u\n", global_rovi.dwMajorVersion, global_rovi.dwMinorVersion, global_rovi.dwBuildNumber, global_ubr);
            if (GetWindowsBuildLabEx(buildLab, ARRAYSIZE(buildLab)))
                fwprintf(f, L"BuildLabEx: %s\n", buildLab);
            fwprintf(f, L"Windows Server SKU: %s (Insider Preview: %s, Server Core: %s)\n",
                IsWindowsServer() ? L"Yes" : L"No",
                IsWindowsServerInsiderPreview() ? L"Yes" : L"No",
                IsWindowsServerCore() ? L"Yes" : L"No");
            fwprintf(f, L"WOW64 Subsystem Available: %s\n", IsWow64Available() ? L"Yes" : L"No");
            fwprintf(f, L"PowerShell 7 (pwsh.exe): %s\n", hasPwsh ? pwshPath : L"Not found");
            fwprintf(f, L"Remote Desktop Session: %s (Low-Bandwidth Mode: %s)\n",
                GetSystemMetrics(SM_REMOTESESSION) ? L"Yes" : L"No",
                ServerTools_IsRdpLowBandwidthActive() ? L"Active" : L"Inactive");
            fwprintf(f, L"%s\n", bgStatus);
            fwprintf(f, L"Hostname: %s\n", QueryHostName().c_str());
            fwprintf(f, L"Primary IPv4: %s\n", QueryPrimaryIpv4().c_str());
            fclose(f);
        }
    }

    // 2. loaded_modules.txt
    {
        FILE* f = nullptr;
        std::wstring p = folder + L"\\loaded_modules.txt";
        if (_wfopen_s(&f, p.c_str(), L"w, ccs=UTF-8") == 0 && f)
        {
            HMODULE mods[1024];
            DWORD cbNeeded = 0;
            if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &cbNeeded))
            {
                DWORD count = cbNeeded / sizeof(HMODULE);
                if (count > 1024) count = 1024;
                for (DWORD i = 0; i < count; ++i)
                {
                    wchar_t modPath[MAX_PATH] = {};
                    if (GetModuleFileNameExW(GetCurrentProcess(), mods[i], modPath, MAX_PATH))
                    {
                        if (StrStrIW(modPath, L"ExplorerPatcher") || StrStrIW(modPath, L"ep_") || StrStrIW(modPath, L"dxgi.dll"))
                            fwprintf(f, L"%s\n", modPath);
                    }
                }
            }
            fclose(f);
        }
    }

    // 3. crash_dumps.txt
    {
        FILE* f = nullptr;
        std::wstring p = folder + L"\\crash_dumps.txt";
        if (_wfopen_s(&f, p.c_str(), L"w, ccs=UTF-8") == 0 && f)
        {
            wchar_t localApp[MAX_PATH] = {};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localApp)))
            {
                std::wstring pattern = std::wstring(localApp) + L"\\CrashDumps\\explorer.exe*.dmp";
                WIN32_FIND_DATAW fd = {};
                HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
                if (hFind != INVALID_HANDLE_VALUE)
                {
                    do
                    {
                        ULONGLONG fsz = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
                        fwprintf(f, L"%s (%llu bytes)\n", fd.cFileName, fsz);
                    } while (FindNextFileW(hFind, &fd));
                    FindClose(hFind);
                }
                else
                {
                    fwprintf(f, L"No explorer.exe crash dumps found in %%LOCALAPPDATA%%\\CrashDumps.\n");
                }
            }
            fclose(f);
        }
    }

    // 4. Export ExplorerPatcher registry settings
    {
        std::wstring regCmd = L"export HKCU\\Software\\ExplorerPatcher \"" + folder + L"\\ep_settings.reg\" /y";
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        sei.lpFile = L"reg.exe";
        sei.lpParameters = regCmd.c_str();
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 5000);
            CloseHandle(sei.hProcess);
        }
    }

    // 5. Compress into .zip on Desktop via PowerShell 7 (Server 2028 inbox) or Windows PowerShell 5.1
    {
        wchar_t psExe[MAX_PATH] = {};
        const wchar_t* chosenPs = L"powershell.exe";
        if (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, psExe, nullptr) > 0)
            chosenPs = psExe;

        std::wstring psCmd = L"-NoProfile -WindowStyle Hidden -Command \"Compress-Archive -Path '" + folder + L"\\*' -DestinationPath '" + zipPath + L"' -Force\"";
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        sei.lpFile = chosenPs;
        sei.lpParameters = psCmd.c_str();
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 10000);
            CloseHandle(sei.hProcess);
        }
    }

    std::wstring selectTarget = (GetFileAttributesW(zipPath.c_str()) != INVALID_FILE_ATTRIBUTES) ? zipPath : folder;
    std::wstring explorerArgs = L"/select,\"" + selectTarget + L"\"";
    LaunchItem(hwndOwner, L"explorer.exe", explorerArgs.c_str(), false);
}

extern "C" void ServerTools_SetupClassicQuickLaunch(HWND hwndOwner)
{
    wchar_t appData[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData)))
        return;

    std::wstring qlDir = std::wstring(appData) + L"\\Microsoft\\Internet Explorer\\Quick Launch";
    SHCreateDirectoryExW(hwndOwner, qlDir.c_str(), nullptr);

    // Classic XP "Show Desktop.scf"
    std::wstring scfPath = qlDir + L"\\Show Desktop.scf";
    if (GetFileAttributesW(scfPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        FILE* f = nullptr;
        if (_wfopen_s(&f, scfPath.c_str(), L"w") == 0 && f)
        {
            fprintf(f, "[Shell]\nCommand=2\nIconFile=explorer.exe,3\n[Taskbar]\nCommand=ToggleDesktop\n");
            fclose(f);
        }
    }

    wchar_t winDir[MAX_PATH] = {};
    wchar_t sysDir[MAX_PATH] = {};
    GetWindowsDirectoryW(winDir, MAX_PATH);
    GetSystemDirectoryW(sysDir, MAX_PATH);

    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring explorerLnk = qlDir + L"\\File Explorer.lnk";
    if (GetFileAttributesW(explorerLnk.c_str()) == INVALID_FILE_ATTRIBUTES)
        CreateShortcutLnk(std::wstring(winDir) + L"\\explorer.exe", explorerLnk, L"File Explorer");

    std::wstring cmdLnk = qlDir + L"\\Command Prompt.lnk";
    if (GetFileAttributesW(cmdLnk.c_str()) == INVALID_FILE_ATTRIBUTES)
        CreateShortcutLnk(std::wstring(sysDir) + L"\\cmd.exe", cmdLnk, L"Command Prompt");

    std::wstring taskmgrLnk = qlDir + L"\\Task Manager.lnk";
    if (GetFileAttributesW(taskmgrLnk.c_str()) == INVALID_FILE_ATTRIBUTES)
        CreateShortcutLnk(std::wstring(sysDir) + L"\\taskmgr.exe", taskmgrLnk, L"Task Manager");

    if (SUCCEEDED(hrCo)) CoUninitialize();

    LaunchItem(hwndOwner, L"explorer.exe", qlDir.c_str(), false);
}

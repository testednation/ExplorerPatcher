#include "XPAddressBar.h"

#include <CommCtrl.h>
#include <ShellAPI.h>
#include <Shlwapi.h>
#include <ShlObj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <stdio.h>
#include <algorithm>
#include <string>
#include <vector>
#include <cwctype>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace
{
    constexpr wchar_t kWndClassName[] = L"EP_XPAddressBarWnd";
    constexpr wchar_t kRegEpKey[] = L"Software\\ExplorerPatcher";
    constexpr wchar_t kRegHistoryKey[] = L"Software\\ExplorerPatcher\\XPAddressBarHistory";
    constexpr wchar_t kValMode[] = L"XPAddressBar";
    constexpr wchar_t kValSearchEngine[] = L"XPAddressBarSearchEngine";
    constexpr wchar_t kValAlwaysOnTop[] = L"XPAddressBarAlwaysOnTop";
    constexpr wchar_t kValPosX[] = L"XPAddressBarPosX";
    constexpr wchar_t kValPosY[] = L"XPAddressBarPosY";
    constexpr wchar_t kValWidth[] = L"XPAddressBarWidth";

    constexpr int kCtrlIdCombo = 101;
    constexpr int kCtrlIdGoBtn = 102;

    constexpr int kHotkeyId = 0x4550; // 'EP'
    constexpr UINT_PTR kTimerSyncId = 1;
    constexpr UINT kMsgReloadSettings = WM_APP + 0x41;

    constexpr UINT kCmdModeTaskbar = 2001;
    constexpr UINT kCmdModeFloating = 2002;
    constexpr UINT kCmdModePopup = 2003;
    constexpr UINT kCmdAlwaysOnTop = 2004;
    constexpr UINT kCmdSearchGoogle = 2010;
    constexpr UINT kCmdSearchDuckDuckGo = 2011;
    constexpr UINT kCmdSearchBing = 2012;
    constexpr UINT kCmdSearchNone = 2013;
    constexpr UINT kCmdClearHistory = 2020;
    constexpr UINT kCmdDisable = 2021;

    constexpr size_t kMaxHistoryItems = 30;
    constexpr int kDefaultBarWidthDip = 290;
    constexpr int kDefaultBarHeightDip = 28;
    constexpr int kMinBarWidthDip = 180;
    constexpr int kMaxBarWidthDip = 720;

    struct AddressBarState
    {
        HWND hwnd = nullptr;
        HWND hwndCombo = nullptr;
        HWND hwndEdit = nullptr;
        HWND hwndGoBtn = nullptr;
        WNDPROC origEditProc = nullptr;

        HFONT hFont = nullptr;
        HFONT hBoldFont = nullptr;
        HBRUSH hBgBrush = nullptr;
        HBRUSH hEditBrush = nullptr;

        DWORD mode = XP_ADDRBAR_TASKBAR;
        DWORD searchEngine = XP_ADDRBAR_SEARCH_GOOGLE;
        DWORD alwaysOnTop = 1;
        int floatX = CW_USEDEFAULT;
        int floatY = CW_USEDEFAULT;
        int barWidthDip = kDefaultBarWidthDip;

        UINT dpi = 96;
        bool darkMode = true;
        bool goHovered = false;
        bool goPressed = false;
        bool popupVisible = false;
        bool hotkeyRegistered = false;

        std::vector<std::wstring> history;
    };

    AddressBarState g_bar;
    volatile LONG g_started = 0;

    int ScaleDip(int dip, UINT dpi)
    {
        return MulDiv(dip, static_cast<int>(dpi), 96);
    }

    DWORD ReadRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD defaultVal)
    {
        DWORD val = defaultVal;
        DWORD cb = sizeof(val);
        if (RegGetValueW(root, subKey, valueName, RRF_RT_REG_DWORD, nullptr, &val, &cb) == ERROR_SUCCESS)
        {
            return val;
        }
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
        DWORD light = ReadRegDword(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"SystemUsesLightTheme",
            0
        );
        return light == 0;
    }

    void LoadConfig(AddressBarState& s)
    {
        s.mode = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_TASKBAR);
        if (s.mode > XP_ADDRBAR_HOTKEY_POPUP) s.mode = XP_ADDRBAR_TASKBAR;

        s.searchEngine = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_GOOGLE);
        if (s.searchEngine > XP_ADDRBAR_SEARCH_NONE) s.searchEngine = XP_ADDRBAR_SEARCH_GOOGLE;

        s.alwaysOnTop = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValAlwaysOnTop, 1);

        DWORD rx = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosX, static_cast<DWORD>(CW_USEDEFAULT));
        DWORD ry = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosY, static_cast<DWORD>(CW_USEDEFAULT));
        s.floatX = static_cast<int>(rx);
        s.floatY = static_cast<int>(ry);

        int w = static_cast<int>(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValWidth, static_cast<DWORD>(kDefaultBarWidthDip)));
        if (w < kMinBarWidthDip) w = kMinBarWidthDip;
        if (w > kMaxBarWidthDip) w = kMaxBarWidthDip;
        s.barWidthDip = w;

        s.darkMode = QuerySystemDarkTaskbar();
    }

    void LoadHistory(AddressBarState& s)
    {
        s.history.clear();
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegHistoryKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
            return;

        for (size_t i = 0; i < kMaxHistoryItems; ++i)
        {
            wchar_t name[16];
            swprintf_s(name, L"%zu", i);
            wchar_t buf[2048];
            DWORD cb = sizeof(buf);
            DWORD type = 0;
            if (RegQueryValueExW(hKey, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS && type == REG_SZ)
            {
                buf[(sizeof(buf) / sizeof(buf[0])) - 1] = L'\0';
                if (buf[0] != L'\0')
                {
                    s.history.emplace_back(buf);
                }
            }
        }
        RegCloseKey(hKey);
    }

    void SaveHistory(const AddressBarState& s)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, kRegHistoryKey);
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegHistoryKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
            return;

        for (size_t i = 0; i < s.history.size() && i < kMaxHistoryItems; ++i)
        {
            wchar_t name[16];
            swprintf_s(name, L"%zu", i);
            const std::wstring& item = s.history[i];
            RegSetValueExW(
                hKey,
                name,
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(item.c_str()),
                static_cast<DWORD>((item.size() + 1) * sizeof(wchar_t))
            );
        }
        RegCloseKey(hKey);
    }

    void RefreshComboItems(AddressBarState& s)
    {
        if (!s.hwndCombo) return;
        wchar_t currentText[2048] = {};
        GetWindowTextW(s.hwndCombo, currentText, static_cast<int>(sizeof(currentText) / sizeof(currentText[0])));

        SendMessageW(s.hwndCombo, CB_RESETCONTENT, 0, 0);
        for (const auto& item : s.history)
        {
            SendMessageW(s.hwndCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        }
        SetWindowTextW(s.hwndCombo, currentText);
    }

    void AddHistoryEntry(AddressBarState& s, const std::wstring& entry)
    {
        if (entry.empty()) return;
        for (auto it = s.history.begin(); it != s.history.end(); )
        {
            if (_wcsicmp(it->c_str(), entry.c_str()) == 0)
                it = s.history.erase(it);
            else
                ++it;
        }
        s.history.insert(s.history.begin(), entry);
        if (s.history.size() > kMaxHistoryItems)
            s.history.resize(kMaxHistoryItems);

        SaveHistory(s);
        RefreshComboItems(s);
    }

    std::wstring TrimWhitespace(const std::wstring& input)
    {
        size_t start = 0;
        while (start < input.size() && std::iswspace(input[start])) ++start;
        size_t end = input.size();
        while (end > start && std::iswspace(input[end - 1])) --end;
        return input.substr(start, end - start);
    }

    bool HasExplicitScheme(const std::wstring& s)
    {
        size_t colon = s.find(L':');
        if (colon == std::wstring::npos || colon < 2) return false;
        // Drive letter like C:\ is handled as local path (colon == 1)
        if (!std::iswalpha(s[0])) return false;
        for (size_t i = 1; i < colon; ++i)
        {
            wchar_t c = s[i];
            if (!std::iswalnum(c) && c != L'+' && c != L'-' && c != L'.')
                return false;
        }
        return true;
    }

    bool LooksLikeLocalPath(const std::wstring& s)
    {
        if (s.size() >= 2 && std::iswalpha(s[0]) && s[1] == L':') return true;
        if (s.size() >= 2 && s[0] == L'\\' && s[1] == L'\\') return true;
        if (s.size() >= 2 && s[0] == L'.' && (s[1] == L'\\' || s[1] == L'/')) return true;
        if (s.find(L'\\') != std::wstring::npos) return true;
        return GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    bool LooksLikeIpv4OrLocalhost(const std::wstring& host)
    {
        if (_wcsicmp(host.c_str(), L"localhost") == 0) return true;
        int dots = 0;
        bool hasDigit = false;
        for (wchar_t c : host)
        {
            if (c == L'.')
            {
                ++dots;
            }
            else if (std::iswdigit(c))
            {
                hasDigit = true;
            }
            else
            {
                return false;
            }
        }
        return hasDigit && dots == 3;
    }

    bool LooksLikeBareUrl(const std::wstring& s, bool& useHttp)
    {
        useHttp = false;
        if (s.empty() || s.find_first_of(L" \t\r\n") != std::wstring::npos) return false;

        size_t slashPos = s.find(L'/');
        std::wstring authority = (slashPos == std::wstring::npos) ? s : s.substr(0, slashPos);
        size_t colonPos = authority.find(L':');
        std::wstring host = (colonPos == std::wstring::npos) ? authority : authority.substr(0, colonPos);

        if (colonPos != std::wstring::npos)
        {
            std::wstring portStr = authority.substr(colonPos + 1);
            if (portStr.empty()) return false;
            for (wchar_t c : portStr)
            {
                if (!std::iswdigit(c)) return false;
            }
        }

        if (LooksLikeIpv4OrLocalhost(host))
        {
            useHttp = true;
            return true;
        }

        size_t dotPos = host.rfind(L'.');
        if (dotPos == std::wstring::npos || dotPos == 0 || dotPos + 2 >= host.size())
            return false;

        // Ensure TLD is purely alphabetic (2..24 chars)
        size_t tldLen = host.size() - dotPos - 1;
        if (tldLen < 2 || tldLen > 24) return false;
        for (size_t i = dotPos + 1; i < host.size(); ++i)
        {
            if (!std::iswalpha(host[i])) return false;
        }
        // Validate hostname characters
        for (wchar_t c : host)
        {
            if (!std::iswalnum(c) && c != L'-' && c != L'.')
                return false;
        }
        return true;
    }

    bool CanFindExecutableOnPath(const std::wstring& token)
    {
        if (token.empty() || token.size() > 260) return false;
        wchar_t found[MAX_PATH];
        const wchar_t* exts[] = { L".exe", L".msc", L".cpl", L".bat", L".cmd", L".com", nullptr };
        for (const wchar_t* ext : exts)
        {
            if (SearchPathW(nullptr, token.c_str(), ext, MAX_PATH, found, nullptr) > 0)
                return true;
        }
        return false;
    }

    std::wstring UrlEncodeUtf8(const std::wstring& text)
    {
        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        if (utf8Len <= 0) return L"";
        std::string utf8(static_cast<size_t>(utf8Len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), utf8.data(), utf8Len, nullptr, nullptr);

        static const wchar_t kHex[] = L"0123456789ABCDEF";
        std::wstring out;
        out.reserve(utf8.size() * 3);
        for (unsigned char b : utf8)
        {
            if ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') ||
                b == '-' || b == '_' || b == '.' || b == '~')
            {
                out.push_back(static_cast<wchar_t>(b));
            }
            else if (b == ' ')
            {
                out.push_back(L'+');
            }
            else
            {
                out.push_back(L'%');
                out.push_back(kHex[(b >> 4) & 0xF]);
                out.push_back(kHex[b & 0xF]);
            }
        }
        return out;
    }

    bool LaunchShellTarget(HWND hwndOwner, const std::wstring& target, const std::wstring& params)
    {
        SHELLEXECUTEINFOW sei = {};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_FLAG_NO_UI;
        sei.hwnd = hwndOwner;
        sei.lpVerb = L"open";
        sei.lpFile = target.c_str();
        sei.lpParameters = params.empty() ? nullptr : params.c_str();
        sei.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&sei) != FALSE;
    }

    void NavigateAddress(AddressBarState& s, const std::wstring& rawInput)
    {
        std::wstring trimmed = TrimWhitespace(rawInput);
        if (trimmed.empty()) return;

        AddHistoryEntry(s, trimmed);

        // Expand environment variables (e.g. %USERPROFILE%, %WINDIR%)
        std::wstring expanded = trimmed;
        if (trimmed.find(L'%') != std::wstring::npos)
        {
            wchar_t expBuf[2048];
            DWORD n = ExpandEnvironmentStringsW(trimmed.c_str(), expBuf, static_cast<DWORD>(sizeof(expBuf) / sizeof(expBuf[0])));
            if (n > 0 && n < (sizeof(expBuf) / sizeof(expBuf[0])))
            {
                expanded = expBuf;
            }
        }

        // 1. Explicit URI scheme (https://, http://, ms-settings:, shell:, mailto:, etc.)
        if (HasExplicitScheme(expanded))
        {
            LaunchShellTarget(s.hwnd, expanded, L"");
            return;
        }

        // 2. Local filesystem or UNC path
        if (LooksLikeLocalPath(expanded))
        {
            LaunchShellTarget(s.hwnd, expanded, L"");
            return;
        }

        // 3. Bare URL / domain / localhost / IPv4 -> launch directly in default web browser
        bool useHttp = false;
        if (LooksLikeBareUrl(expanded, useHttp))
        {
            std::wstring url = (useHttp ? L"http://" : L"https://") + expanded;
            LaunchShellTarget(s.hwnd, url, L"");
            return;
        }

        // 4. Executable / command (optionally with arguments)
        std::wstring cmdToken = expanded;
        std::wstring cmdArgs;
        if (expanded[0] == L'"')
        {
            size_t endQuote = expanded.find(L'"', 1);
            if (endQuote != std::wstring::npos)
            {
                cmdToken = expanded.substr(1, endQuote - 1);
                cmdArgs = TrimWhitespace(expanded.substr(endQuote + 1));
            }
        }
        else
        {
            size_t sp = expanded.find(L' ');
            if (sp != std::wstring::npos)
            {
                cmdToken = expanded.substr(0, sp);
                cmdArgs = TrimWhitespace(expanded.substr(sp + 1));
            }
        }
        if (CanFindExecutableOnPath(cmdToken))
        {
            if (LaunchShellTarget(s.hwnd, cmdToken, cmdArgs))
                return;
        }

        // 5. Web search fallback in the default browser (or direct shell fallback if disabled)
        if (s.searchEngine == XP_ADDRBAR_SEARCH_NONE)
        {
            LaunchShellTarget(s.hwnd, expanded, L"");
            return;
        }

        std::wstring encoded = UrlEncodeUtf8(trimmed);
        std::wstring searchUrl;
        switch (s.searchEngine)
        {
        case XP_ADDRBAR_SEARCH_DUCKDUCKGO:
            searchUrl = L"https://duckduckgo.com/?q=" + encoded;
            break;
        case XP_ADDRBAR_SEARCH_BING:
            searchUrl = L"https://www.bing.com/search?q=" + encoded;
            break;
        case XP_ADDRBAR_SEARCH_GOOGLE:
        default:
            searchUrl = L"https://www.google.com/search?q=" + encoded;
            break;
        }
        LaunchShellTarget(s.hwnd, searchUrl, L"");
    }

    void ExecuteCurrentInput(AddressBarState& s)
    {
        if (!s.hwndCombo) return;
        wchar_t buf[2048] = {};
        GetWindowTextW(s.hwndCombo, buf, static_cast<int>(sizeof(buf) / sizeof(buf[0])));
        std::wstring input = TrimWhitespace(buf);
        if (input.empty()) return;

        NavigateAddress(s, input);

        if (s.mode == XP_ADDRBAR_HOTKEY_POPUP)
        {
            s.popupVisible = false;
            ShowWindow(s.hwnd, SW_HIDE);
        }
    }

    void UpdateResources(AddressBarState& s)
    {
        if (s.hFont) { DeleteObject(s.hFont); s.hFont = nullptr; }
        if (s.hBoldFont) { DeleteObject(s.hBoldFont); s.hBoldFont = nullptr; }
        if (s.hBgBrush) { DeleteObject(s.hBgBrush); s.hBgBrush = nullptr; }
        if (s.hEditBrush) { DeleteObject(s.hEditBrush); s.hEditBrush = nullptr; }

        int fontHeight = -MulDiv(9, static_cast<int>(s.dpi), 72);
        s.hFont = CreateFontW(fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        s.hBoldFont = CreateFontW(fontHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

        COLORREF bgColor = s.darkMode ? RGB(32, 32, 32) : RGB(243, 243, 243);
        COLORREF editColor = s.darkMode ? RGB(45, 45, 45) : RGB(255, 255, 255);
        s.hBgBrush = CreateSolidBrush(bgColor);
        s.hEditBrush = CreateSolidBrush(editColor);

        if (s.hwndCombo && s.hFont)
        {
            SendMessageW(s.hwndCombo, WM_SETFONT, reinterpret_cast<WPARAM>(s.hFont), TRUE);
            SetWindowTheme(s.hwndCombo, s.darkMode ? L"DarkMode_CFD" : L"Explorer", nullptr);
        }
        if (s.hwndGoBtn && s.hFont)
        {
            SendMessageW(s.hwndGoBtn, WM_SETFONT, reinterpret_cast<WPARAM>(s.hFont), TRUE);
        }
        if (s.hwnd)
        {
            BOOL darkAttr = s.darkMode ? TRUE : FALSE;
            DwmSetWindowAttribute(s.hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkAttr, sizeof(darkAttr));
        }
    }

    void LayoutChildren(AddressBarState& s)
    {
        if (!s.hwnd || !s.hwndCombo || !s.hwndGoBtn) return;

        RECT rc = {};
        GetClientRect(s.hwnd, &rc);
        int width = rc.right - rc.left;
        int height = rc.bottom - rc.top;

        int padX = ScaleDip(6, s.dpi);
        int gripW = ScaleDip(10, s.dpi);
        int labelW = ScaleDip(50, s.dpi);
        int goBtnW = ScaleDip(46, s.dpi);
        int gap = ScaleDip(4, s.dpi);

        int comboX = padX + gripW + labelW;
        int comboW = width - comboX - goBtnW - gap - padX;
        if (comboW < ScaleDip(60, s.dpi)) comboW = ScaleDip(60, s.dpi);

        int comboH = ScaleDip(22, s.dpi);
        int comboY = (height - comboH) / 2;
        if (comboY < 2) comboY = 2;

        // Height for ComboBox includes dropdown list height
        int dropH = ScaleDip(240, s.dpi);
        MoveWindow(s.hwndCombo, comboX, comboY, comboW, dropH, TRUE);

        int btnH = ScaleDip(22, s.dpi);
        int btnY = (height - btnH) / 2;
        if (btnY < 2) btnY = 2;
        MoveWindow(s.hwndGoBtn, comboX + comboW + gap, btnY, goBtnW, btnH, TRUE);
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

    void ApplyWindowBounds(AddressBarState& s, HWND zOrder, int x, int y, int w, int h, bool show, bool forceShow)
    {
        if (!forceShow && s.hwndCombo && SendMessageW(s.hwndCombo, CB_GETDROPPEDSTATE, 0, 0))
            return;

        bool currentlyVisible = IsWindowVisible(s.hwnd) != FALSE;
        RECT rcCur = {};
        GetWindowRect(s.hwnd, &rcCur);
        bool sameRect = (rcCur.left == x && rcCur.top == y && (rcCur.right - rcCur.left) == w && (rcCur.bottom - rcCur.top) == h);

        if (!forceShow && sameRect && currentlyVisible == show)
            return;

        UINT flags = SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
        SetWindowPos(s.hwnd, zOrder, x, y, w, h, flags);
        if (show)
        {
            LayoutChildren(s);
        }
    }

    void UpdatePlacement(AddressBarState& s, bool forceShow)
    {
        if (!s.hwnd) return;

        if (s.mode == XP_ADDRBAR_DISABLED)
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        if (s.mode == XP_ADDRBAR_HOTKEY_POPUP)
        {
            if (!s.popupVisible && !forceShow)
            {
                if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
                return;
            }
            POINT pt = {};
            GetCursorPos(&pt);
            HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi = { sizeof(mi) };
            GetMonitorInfoW(hMon, &mi);

            int w = ScaleDip((std::max)(s.barWidthDip, 420), s.dpi);
            int h = ScaleDip(34, s.dpi);
            int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
            int y = mi.rcWork.top + ScaleDip(18, s.dpi);
            ApplyWindowBounds(s, HWND_TOPMOST, x, y, w, h, true, forceShow);
            return;
        }

        if (s.mode == XP_ADDRBAR_FLOATING)
        {
            int w = ScaleDip(s.barWidthDip, s.dpi);
            int h = ScaleDip(32, s.dpi);
            int x = s.floatX;
            int y = s.floatY;
            if (x == CW_USEDEFAULT || y == CW_USEDEFAULT)
            {
                RECT work = {};
                SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
                x = work.right - w - ScaleDip(24, s.dpi);
                y = work.bottom - h - ScaleDip(16, s.dpi);
            }
            HWND zOrder = s.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
            ApplyWindowBounds(s, zOrder, x, y, w, h, !IsFullscreenActive(), forceShow);
            return;
        }

        // XP_ADDRBAR_TASKBAR: dock cleanly on the primary taskbar beside the system tray
        HWND hTray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!hTray || !IsWindowVisible(hTray) || IsFullscreenActive())
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        RECT rcTray = {};
        if (!GetWindowRect(hTray, &rcTray))
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        int trayW = rcTray.right - rcTray.left;
        int trayH = rcTray.bottom - rcTray.top;
        // Skip if taskbar is auto-hidden off-screen
        if (trayW <= 10 || trayH <= 10)
        {
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        int barW = ScaleDip(s.barWidthDip, s.dpi);
        int barH = ScaleDip(kDefaultBarHeightDip, s.dpi);
        int x = rcTray.right - barW - ScaleDip(12, s.dpi);
        int y = rcTray.top + (trayH - barH) / 2;

        if (trayW > trayH)
        {
            // Horizontal taskbar (bottom or top): place immediately left of TrayNotifyWnd
            HWND hNotify = FindWindowExW(hTray, nullptr, L"TrayNotifyWnd", nullptr);
            if (hNotify && IsWindowVisible(hNotify))
            {
                RECT rcNotify = {};
                if (GetWindowRect(hNotify, &rcNotify) && rcNotify.left > rcTray.left + ScaleDip(120, s.dpi))
                {
                    int maxAvail = (rcNotify.left - rcTray.left) / 2;
                    if (barW > maxAvail && maxAvail >= ScaleDip(kMinBarWidthDip, s.dpi))
                    {
                        barW = maxAvail;
                    }
                    x = rcNotify.left - barW - ScaleDip(8, s.dpi);
                }
            }
            if (barH > trayH - 4) barH = (std::max)(ScaleDip(22, s.dpi), trayH - 4);
            y = rcTray.top + (trayH - barH) / 2;
        }
        else
        {
            // Vertical taskbar: place near bottom-right of work area
            RECT work = {};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            x = work.right - barW - ScaleDip(12, s.dpi);
            y = work.bottom - barH - ScaleDip(12, s.dpi);
        }

        ApplyWindowBounds(s, HWND_TOPMOST, x, y, barW, barH, true, forceShow);
    }

    void ActivateAndFocusBar(AddressBarState& s)
    {
        if (!s.hwnd || s.mode == XP_ADDRBAR_DISABLED) return;

        if (s.mode == XP_ADDRBAR_HOTKEY_POPUP)
        {
            s.popupVisible = true;
            UpdatePlacement(s, true);
        }
        else if (!IsWindowVisible(s.hwnd))
        {
            UpdatePlacement(s, true);
        }

        // Allow Explorer's thread to bring the address bar to the foreground reliably
        DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD curTid = GetCurrentThreadId();
        bool attached = (fgTid && fgTid != curTid) && AttachThreadInput(fgTid, curTid, TRUE);
        SetForegroundWindow(s.hwnd);
        if (s.hwndEdit)
        {
            SetFocus(s.hwndEdit);
            SendMessageW(s.hwndEdit, EM_SETSEL, 0, -1);
        }
        else if (s.hwndCombo)
        {
            SetFocus(s.hwndCombo);
        }
        if (attached)
        {
            AttachThreadInput(fgTid, curTid, FALSE);
        }
    }

    void ShowContextMenu(AddressBarState& s, POINT ptScreen)
    {
        HMENU hMenu = CreatePopupMenu();
        if (!hMenu) return;

        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_TASKBAR ? MF_CHECKED : 0), kCmdModeTaskbar, L"Docked on Taskbar");
        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_FLOATING ? MF_CHECKED : 0), kCmdModeFloating, L"Floating (Anywhere on Screen)");
        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_HOTKEY_POPUP ? MF_CHECKED : 0), kCmdModePopup, L"Popup Only (Win+Alt+A)");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING | (s.alwaysOnTop ? MF_CHECKED : 0), kCmdAlwaysOnTop, L"Always on Top");

        HMENU hSearch = CreatePopupMenu();
        if (hSearch)
        {
            AppendMenuW(hSearch, MF_STRING | (s.searchEngine == XP_ADDRBAR_SEARCH_GOOGLE ? MF_CHECKED : 0), kCmdSearchGoogle, L"Google");
            AppendMenuW(hSearch, MF_STRING | (s.searchEngine == XP_ADDRBAR_SEARCH_DUCKDUCKGO ? MF_CHECKED : 0), kCmdSearchDuckDuckGo, L"DuckDuckGo");
            AppendMenuW(hSearch, MF_STRING | (s.searchEngine == XP_ADDRBAR_SEARCH_BING ? MF_CHECKED : 0), kCmdSearchBing, L"Bing");
            AppendMenuW(hSearch, MF_STRING | (s.searchEngine == XP_ADDRBAR_SEARCH_NONE ? MF_CHECKED : 0), kCmdSearchNone, L"Direct Open Only");
            AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hSearch), L"Default Browser Search");
        }

        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, kCmdClearHistory, L"Clear Address History");
        AppendMenuW(hMenu, MF_STRING, kCmdDisable, L"Disable XP Address Bar");

        SetForegroundWindow(s.hwnd);
        UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, 0, s.hwnd, nullptr);
        DestroyMenu(hMenu);

        switch (cmd)
        {
        case kCmdModeTaskbar:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_TASKBAR);
            break;
        case kCmdModeFloating:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_FLOATING);
            break;
        case kCmdModePopup:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_HOTKEY_POPUP);
            break;
        case kCmdAlwaysOnTop:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValAlwaysOnTop, s.alwaysOnTop ? 0 : 1);
            break;
        case kCmdSearchGoogle:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_GOOGLE);
            break;
        case kCmdSearchDuckDuckGo:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_DUCKDUCKGO);
            break;
        case kCmdSearchBing:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_BING);
            break;
        case kCmdSearchNone:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_NONE);
            break;
        case kCmdClearHistory:
            s.history.clear();
            SaveHistory(s);
            RefreshComboItems(s);
            SetWindowTextW(s.hwndCombo, L"");
            return;
        case kCmdDisable:
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_DISABLED);
            break;
        default:
            return;
        }
        PostMessageW(s.hwnd, kMsgReloadSettings, 0, 0);
    }

    LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_KEYDOWN)
        {
            if (wParam == VK_RETURN)
            {
                ExecuteCurrentInput(g_bar);
                return 0;
            }
            if (wParam == VK_ESCAPE)
            {
                if (g_bar.mode == XP_ADDRBAR_HOTKEY_POPUP)
                {
                    g_bar.popupVisible = false;
                    ShowWindow(g_bar.hwnd, SW_HIDE);
                }
                else
                {
                    SetWindowTextW(g_bar.hwndCombo, L"");
                }
                return 0;
            }
        }
        else if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE))
        {
            return 0; // Suppress beep
        }
        return CallWindowProcW(g_bar.origEditProc, hwnd, msg, wParam, lParam);
    }

    void DrawXpGoButton(const DRAWITEMSTRUCT* dis, const AddressBarState& s)
    {
        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;
        bool pressed = (dis->itemState & ODS_SELECTED) != 0;

        COLORREF bg = s.darkMode ? RGB(42, 42, 42) : RGB(236, 236, 236);
        COLORREF border = s.darkMode ? RGB(78, 78, 78) : RGB(175, 175, 175);
        if (pressed)
        {
            bg = s.darkMode ? RGB(58, 58, 58) : RGB(212, 224, 240);
        }

        HBRUSH hBr = CreateSolidBrush(bg);
        HPEN hPen = CreatePen(PS_SOLID, 1, border);
        HGDIOBJ oldBr = SelectObject(hdc, hBr);
        HGDIOBJ oldPen = SelectObject(hdc, hPen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, ScaleDip(4, s.dpi), ScaleDip(4, s.dpi));
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(hBr);
        DeleteObject(hPen);

        // Iconic Windows XP green Go arrow badge
        int arrowSize = ScaleDip(11, s.dpi);
        int ax = rc.left + ScaleDip(4, s.dpi);
        int ay = rc.top + ((rc.bottom - rc.top) - arrowSize) / 2;

        HBRUSH hGreen = CreateSolidBrush(pressed ? RGB(46, 138, 46) : RGB(62, 168, 62));
        HPEN hGreenPen = CreatePen(PS_SOLID, 1, RGB(34, 112, 34));
        oldBr = SelectObject(hdc, hGreen);
        oldPen = SelectObject(hdc, hGreenPen);
        POINT tri[3] = {
            { ax, ay },
            { ax + arrowSize - ScaleDip(2, s.dpi), ay + arrowSize / 2 },
            { ax, ay + arrowSize }
        };
        Polygon(hdc, tri, 3);
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(hGreen);
        DeleteObject(hGreenPen);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, s.darkMode ? RGB(240, 240, 240) : RGB(24, 24, 24));
        HGDIOBJ oldFont = SelectObject(hdc, s.hBoldFont ? s.hBoldFont : s.hFont);
        RECT rcText = rc;
        rcText.left = ax + arrowSize + ScaleDip(2, s.dpi);
        DrawTextW(hdc, L"Go", -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
    }

    LRESULT CALLBACK AddressBarWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_CREATE:
        {
            g_bar.hwnd = hwnd;
            g_bar.dpi = GetDpiForWindow(hwnd);
            if (g_bar.dpi == 0) g_bar.dpi = 96;

            g_bar.hwndCombo = CreateWindowExW(
                0,
                WC_COMBOBOXW,
                L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                0, 0, 100, 200,
                hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdCombo)),
                GetModuleHandleW(nullptr),
                nullptr
            );

            COMBOBOXINFO cbi = { sizeof(cbi) };
            if (g_bar.hwndCombo && GetComboBoxInfo(g_bar.hwndCombo, &cbi) && cbi.hwndItem)
            {
                g_bar.hwndEdit = cbi.hwndItem;
                g_bar.origEditProc = reinterpret_cast<WNDPROC>(
                    SetWindowLongPtrW(g_bar.hwndEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc))
                );
                // Windows XP-style URL + filesystem path autocomplete
                SHAutoComplete(g_bar.hwndEdit, SHACF_DEFAULT | SHACF_URLALL | SHACF_FILESYSTEM);
                SendMessageW(g_bar.hwndEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Type a URL, search, path, or command..."));
            }

            g_bar.hwndGoBtn = CreateWindowExW(
                0,
                WC_BUTTONW,
                L"Go",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                0, 0, 44, 22,
                hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdGoBtn)),
                GetModuleHandleW(nullptr),
                nullptr
            );

            UpdateResources(g_bar);
            LoadHistory(g_bar);
            RefreshComboItems(g_bar);
            LayoutChildren(g_bar);

            // Register global hotkey Win+Alt+A (fallback Ctrl+Alt+A) so it is available anywhere in Windows
            if (RegisterHotKey(hwnd, kHotkeyId, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'A') ||
                RegisterHotKey(hwnd, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'A'))
            {
                g_bar.hotkeyRegistered = true;
            }

            SetTimer(hwnd, kTimerSyncId, 1000, nullptr);
            UpdatePlacement(g_bar, false);
            return 0;
        }

        case WM_HOTKEY:
            if (wParam == kHotkeyId)
            {
                ActivateAndFocusBar(g_bar);
                return 0;
            }
            break;

        case WM_COMMAND:
            if (LOWORD(wParam) == kCtrlIdGoBtn && HIWORD(wParam) == BN_CLICKED)
            {
                ExecuteCurrentInput(g_bar);
                return 0;
            }
            if (LOWORD(wParam) == kCtrlIdCombo && HIWORD(wParam) == CBN_SELENDOK)
            {
                int idx = static_cast<int>(SendMessageW(g_bar.hwndCombo, CB_GETCURSEL, 0, 0));
                if (idx >= 0)
                {
                    wchar_t selBuf[2048] = {};
                    if (SendMessageW(g_bar.hwndCombo, CB_GETLBTEXT, idx, reinterpret_cast<LPARAM>(selBuf)) != CB_ERR)
                    {
                        SetWindowTextW(g_bar.hwndCombo, selBuf);
                        ExecuteCurrentInput(g_bar);
                    }
                }
                return 0;
            }
            break;

        case WM_DRAWITEM:
        {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (dis && dis->CtlID == kCtrlIdGoBtn)
            {
                DrawXpGoButton(dis, g_bar);
                return TRUE;
            }
            break;
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_bar.darkMode ? RGB(240, 240, 240) : RGB(20, 20, 20));
            SetBkColor(hdc, g_bar.darkMode ? RGB(45, 45, 45) : RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(g_bar.hEditBrush);
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps = {};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc = {};
            GetClientRect(hwnd, &rc);

            FillRect(hdc, &rc, g_bar.hBgBrush);

            // Subtle frame in floating/popup mode
            if (g_bar.mode != XP_ADDRBAR_TASKBAR)
            {
                HPEN hFrame = CreatePen(PS_SOLID, 1, g_bar.darkMode ? RGB(72, 72, 72) : RGB(180, 180, 180));
                HGDIOBJ oldPen = SelectObject(hdc, hFrame);
                HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
                SelectObject(hdc, oldBr);
                SelectObject(hdc, oldPen);
                DeleteObject(hFrame);
            }

            // Classic Windows XP toolbar grip dots
            int gripX = ScaleDip(6, g_bar.dpi);
            int dotSize = (std::max)(1, ScaleDip(2, g_bar.dpi));
            int midY = (rc.bottom - rc.top) / 2;
            COLORREF dotColor = g_bar.darkMode ? RGB(110, 110, 110) : RGB(145, 145, 145);
            HBRUSH hDot = CreateSolidBrush(dotColor);
            for (int dy = -6; dy <= 6; dy += 4)
            {
                RECT rDot = { gripX, midY + ScaleDip(dy, g_bar.dpi), gripX + dotSize, midY + ScaleDip(dy, g_bar.dpi) + dotSize };
                FillRect(hdc, &rDot, hDot);
            }
            DeleteObject(hDot);

            // "Address" label
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_bar.darkMode ? RGB(232, 232, 232) : RGB(30, 30, 30));
            HGDIOBJ oldFont = SelectObject(hdc, g_bar.hFont);
            RECT rcLabel = {
                ScaleDip(14, g_bar.dpi),
                rc.top,
                ScaleDip(64, g_bar.dpi),
                rc.bottom
            };
            DrawTextW(hdc, L"Address", -1, &rcLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldFont);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NCHITTEST:
        {
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (hit == HTCLIENT && g_bar.mode == XP_ADDRBAR_FLOATING)
            {
                POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
                ScreenToClient(hwnd, &pt);
                if (pt.x < ScaleDip(64, g_bar.dpi))
                {
                    return HTCAPTION; // Allow dragging by XP grip + Address label
                }
            }
            return hit;
        }

        case WM_EXITSIZEMOVE:
            if (g_bar.mode == XP_ADDRBAR_FLOATING)
            {
                RECT rc = {};
                if (GetWindowRect(hwnd, &rc))
                {
                    g_bar.floatX = rc.left;
                    g_bar.floatY = rc.top;
                    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosX, static_cast<DWORD>(rc.left));
                    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosY, static_cast<DWORD>(rc.top));
                }
            }
            return 0;

        case WM_CONTEXTMENU:
        {
            POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            if (pt.x == -1 && pt.y == -1)
                GetCursorPos(&pt);
            ShowContextMenu(g_bar, pt);
            return 0;
        }

        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && g_bar.mode == XP_ADDRBAR_HOTKEY_POPUP && g_bar.popupVisible)
            {
                g_bar.popupVisible = false;
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;

        case WM_TIMER:
            if (wParam == kTimerSyncId)
            {
                bool nowDark = QuerySystemDarkTaskbar();
                if (nowDark != g_bar.darkMode)
                {
                    g_bar.darkMode = nowDark;
                    UpdateResources(g_bar);
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                if (g_bar.mode == XP_ADDRBAR_TASKBAR || g_bar.mode == XP_ADDRBAR_FLOATING)
                {
                    UpdatePlacement(g_bar, false);
                }
            }
            return 0;

        case WM_DPICHANGED:
            g_bar.dpi = HIWORD(wParam);
            UpdateResources(g_bar);
            UpdatePlacement(g_bar, false);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;

        case WM_SETTINGCHANGE:
        case WM_DISPLAYCHANGE:
            g_bar.darkMode = QuerySystemDarkTaskbar();
            UpdateResources(g_bar);
            UpdatePlacement(g_bar, false);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;

        case kMsgReloadSettings:
            LoadConfig(g_bar);
            UpdateResources(g_bar);
            g_bar.popupVisible = false;
            UpdatePlacement(g_bar, false);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;

        case WM_SIZE:
            LayoutChildren(g_bar);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerSyncId);
            if (g_bar.hotkeyRegistered)
            {
                UnregisterHotKey(hwnd, kHotkeyId);
                g_bar.hotkeyRegistered = false;
            }
            if (g_bar.hFont) { DeleteObject(g_bar.hFont); g_bar.hFont = nullptr; }
            if (g_bar.hBoldFont) { DeleteObject(g_bar.hBoldFont); g_bar.hBoldFont = nullptr; }
            if (g_bar.hBgBrush) { DeleteObject(g_bar.hBgBrush); g_bar.hBgBrush = nullptr; }
            if (g_bar.hEditBrush) { DeleteObject(g_bar.hEditBrush); g_bar.hEditBrush = nullptr; }
            g_bar.hwnd = nullptr;
            PostQuitMessage(0);
            return 0;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    DWORD WINAPI XPAddressBarThreadProc(LPVOID)
    {
        // Brief wait so Shell_TrayWnd finishes initial creation on Explorer startup
        Sleep(1500);

        HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
        InitCommonControlsEx(&icc);

        LoadConfig(g_bar);

        WNDCLASSEXW wc = { sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = AddressBarWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kWndClassName;
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            kWndClassName,
            L"XP Address Bar",
            WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            0, 0, kDefaultBarWidthDip, kDefaultBarHeightDip,
            nullptr,
            nullptr,
            GetModuleHandleW(nullptr),
            nullptr
        );

        if (hwnd)
        {
            MSG msg = {};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            {
                if (!IsDialogMessageW(hwnd, &msg))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }

        if (SUCCEEDED(hrCo))
        {
            CoUninitialize();
        }
        return 0;
    }
}

extern "C" void XPAddressBar_Start(void)
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0)
        return;

    HANDLE hThread = CreateThread(nullptr, 0, XPAddressBarThreadProc, nullptr, 0, nullptr);
    if (hThread)
    {
        CloseHandle(hThread);
    }
}

extern "C" void XPAddressBar_ReloadSettings(void)
{
    if (g_bar.hwnd && IsWindow(g_bar.hwnd))
    {
        PostMessageW(g_bar.hwnd, kMsgReloadSettings, 0, 0);
    }
}

#include "XPAddressBar.h"
#include "ServerTools.h"

#include <CommCtrl.h>
#include <ShellAPI.h>
#include <Shlwapi.h>
#include <ShlObj.h>
#include <ShObjIdl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <stdio.h>
#include <algorithm>
#include <atomic>
#include <string>
#include <vector>
#include <cwctype>

#if __has_include("../packages/Microsoft.Web.WebView2.1.0.3967.48/build/native/include/WebView2.h")
#define EP_HAVE_WEBVIEW2 1
#include "../packages/Microsoft.Web.WebView2.1.0.3967.48/build/native/include/WebView2.h"
#else
#define EP_HAVE_WEBVIEW2 0
#endif

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")

extern "C" extern HMODULE hModule;

namespace
{
    // {E9A3F4B2-7C81-4D5A-9B12-6F0E8D4C2A19}
    const CLSID kClsidXPAddressBarDeskBand =
    { 0xe9a3f4b2, 0x7c81, 0x4d5a, { 0x9b, 0x12, 0x6f, 0x0e, 0x8d, 0x4c, 0x2a, 0x19 } };

    // CATID_DeskBand: {00021492-0000-0000-C000-000000000046}
    constexpr wchar_t kCatIdDeskBand[] = L"{00021492-0000-0000-C000-000000000046}";

    constexpr wchar_t kWndClassName[] = L"EP_XPAddressBarWnd";
    constexpr wchar_t kMirrorClassName[] = L"EP_XPAddressBarMirrorWnd";
    constexpr wchar_t kDrawerClassName[] = L"EP_XPAddressBarDrawerWnd";
    constexpr wchar_t kDeskBandClassName[] = L"EP_XPAddressBarDeskBandWnd";

    constexpr wchar_t kRegEpKey[] = L"Software\\ExplorerPatcher";
    constexpr wchar_t kRegHistoryKey[] = L"Software\\ExplorerPatcher\\XPAddressBarHistory";
    constexpr wchar_t kRegBangsKey[] = L"Software\\ExplorerPatcher\\XPAddressBarBangs";

    constexpr wchar_t kValMode[] = L"XPAddressBar";
    constexpr wchar_t kValSearchEngine[] = L"XPAddressBarSearchEngine";
    constexpr wchar_t kValBrowser[] = L"XPAddressBarBrowser";
    constexpr wchar_t kValAlwaysOnTop[] = L"XPAddressBarAlwaysOnTop";
    constexpr wchar_t kValMultiMonitor[] = L"XPAddressBarMultiMonitor";
    constexpr wchar_t kValDeskBand[] = L"XPAddressBarDeskBand";
    constexpr wchar_t kValPosX[] = L"XPAddressBarPosX";
    constexpr wchar_t kValPosY[] = L"XPAddressBarPosY";
    constexpr wchar_t kValWidth[] = L"XPAddressBarWidth";

    constexpr int kCtrlIdCombo = 101;
    constexpr int kCtrlIdGoBtn = 102;
    constexpr int kCtrlIdBackBtn = 110;
    constexpr int kCtrlIdFwdBtn = 111;
    constexpr int kCtrlIdReloadBtn = 112;
    constexpr int kCtrlIdPopOutBtn = 113;
    constexpr int kCtrlIdCloseBtn = 114;

    constexpr int kHotkeyId = 0x4550; // 'EP'
    constexpr UINT_PTR kTimerSyncId = 1;
    constexpr UINT kMsgReloadSettings = WM_APP + 0x41;
    constexpr UINT kMsgOpenInlineUrl = WM_APP + 0x42;

    constexpr UINT kCmdModeTaskbar = 2001;
    constexpr UINT kCmdModeFloating = 2002;
    constexpr UINT kCmdModePopup = 2003;
    constexpr UINT kCmdAlwaysOnTop = 2004;
    constexpr UINT kCmdMultiMonitor = 2005;
    constexpr UINT kCmdDeskBand = 2006;

    constexpr UINT kCmdSearchGoogle = 2010;
    constexpr UINT kCmdSearchDuckDuckGo = 2011;
    constexpr UINT kCmdSearchBing = 2012;
    constexpr UINT kCmdSearchNone = 2013;

    constexpr UINT kCmdBrowserDefault = 2030;
    constexpr UINT kCmdBrowserEdge = 2031;
    constexpr UINT kCmdBrowserChrome = 2032;
    constexpr UINT kCmdBrowserFirefox = 2033;
    constexpr UINT kCmdBrowserBrave = 2034;
    constexpr UINT kCmdBrowserInline = 2035;

    constexpr UINT kCmdServerTools = 2040;
    constexpr UINT kCmdExportDiag = 2041;
    constexpr UINT kCmdQuickLaunch = 2042;
    constexpr UINT kCmdClearHistory = 2020;
    constexpr UINT kCmdDisable = 2021;

    constexpr size_t kMaxHistoryItems = 30;
    constexpr int kDefaultBarWidthDip = 300;
    constexpr int kDefaultBarHeightDip = 28;
    constexpr int kMinBarWidthDip = 180;
    constexpr int kMaxBarWidthDip = 720;

    struct MirrorBar
    {
        HWND hwnd = nullptr;
        HWND hwndTray = nullptr;
        HWND hwndCombo = nullptr;
        HWND hwndEdit = nullptr;
        HWND hwndGoBtn = nullptr;
        WNDPROC origEditProc = nullptr;
        UINT dpi = 96;
    };

    struct AddressBarState
    {
        HWND hwnd = nullptr;
        HWND hwndCombo = nullptr;
        HWND hwndEdit = nullptr;
        HWND hwndGoBtn = nullptr;
        WNDPROC origEditProc = nullptr;

        HWND hwndDrawer = nullptr;
        HWND hwndDrawerBack = nullptr;
        HWND hwndDrawerFwd = nullptr;
        HWND hwndDrawerReload = nullptr;
        HWND hwndDrawerPopOut = nullptr;
        HWND hwndDrawerClose = nullptr;
        HWND hwndDrawerHost = nullptr;
        std::wstring drawerCurrentUrl;

#if EP_HAVE_WEBVIEW2
        ICoreWebView2Environment* wvEnv = nullptr;
        ICoreWebView2Controller* wvCtrl = nullptr;
        ICoreWebView2* wvCore = nullptr;
        bool wvInitializing = false;
#endif

        HFONT hFont = nullptr;
        HFONT hBoldFont = nullptr;
        HBRUSH hBgBrush = nullptr;
        HBRUSH hEditBrush = nullptr;

        DWORD mode = XP_ADDRBAR_TASKBAR;
        DWORD searchEngine = XP_ADDRBAR_SEARCH_GOOGLE;
        DWORD browserChoice = XP_ADDRBAR_BROWSER_DEFAULT;
        DWORD alwaysOnTop = 1;
        DWORD multiMonitor = 0;
        DWORD deskBandReg = 0;
        int floatX = CW_USEDEFAULT;
        int floatY = CW_USEDEFAULT;
        int barWidthDip = kDefaultBarWidthDip;

        UINT dpi = 96;
        bool darkMode = true;
        bool popupVisible = false;
        bool hotkeyRegistered = false;
        std::atomic<int> dockedReservedPx{ 0 };

        std::vector<std::wstring> history;
        std::vector<MirrorBar*> mirrors;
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

        s.browserChoice = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_DEFAULT);
        if (s.browserChoice > XP_ADDRBAR_BROWSER_INLINE) s.browserChoice = XP_ADDRBAR_BROWSER_DEFAULT;

        s.alwaysOnTop = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValAlwaysOnTop, 1);
        s.multiMonitor = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMultiMonitor, 0);
        s.deskBandReg = ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValDeskBand, 0);

        s.floatX = static_cast<int>(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosX, static_cast<DWORD>(CW_USEDEFAULT)));
        s.floatY = static_cast<int>(ReadRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosY, static_cast<DWORD>(CW_USEDEFAULT)));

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
                    s.history.emplace_back(buf);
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

    void RefreshComboBox(HWND hwndCombo, const std::vector<std::wstring>& history)
    {
        if (!hwndCombo) return;
        wchar_t currentText[2048] = {};
        GetWindowTextW(hwndCombo, currentText, static_cast<int>(sizeof(currentText) / sizeof(currentText[0])));
        SendMessageW(hwndCombo, CB_RESETCONTENT, 0, 0);
        for (const auto& item : history)
            SendMessageW(hwndCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        SetWindowTextW(hwndCombo, currentText);
    }

    void RefreshAllCombos(AddressBarState& s)
    {
        RefreshComboBox(s.hwndCombo, s.history);
        for (MirrorBar* m : s.mirrors)
        {
            if (m && m->hwndCombo)
                RefreshComboBox(m->hwndCombo, s.history);
        }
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
        RefreshAllCombos(s);
    }

    std::wstring TrimWhitespace(const std::wstring& input)
    {
        size_t start = 0;
        while (start < input.size() && std::iswspace(input[start])) ++start;
        size_t end = input.size();
        while (end > start && std::iswspace(input[end - 1])) --end;
        return input.substr(start, end - start);
    }

    std::wstring ToLowerCopy(const std::wstring& s)
    {
        std::wstring out = s;
        for (wchar_t& c : out) c = static_cast<wchar_t>(std::towlower(c));
        return out;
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

    bool LaunchShellTarget(HWND hwndOwner, const std::wstring& target, const std::wstring& params, bool elevate)
    {
        SHELLEXECUTEINFOW sei = {};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_FLAG_NO_UI;
        sei.hwnd = hwndOwner;
        sei.lpVerb = elevate ? L"runas" : L"open";
        sei.lpFile = target.c_str();
        sei.lpParameters = params.empty() ? nullptr : params.c_str();
        sei.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&sei) != FALSE;
    }

    std::wstring ResolveAppPathExe(const wchar_t* exeName)
    {
        std::wstring subKey = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exeName;
        wchar_t buf[MAX_PATH] = {};
        DWORD cb = sizeof(buf);
        if (RegGetValueW(HKEY_CURRENT_USER, subKey.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &cb) == ERROR_SUCCESS && buf[0])
            return buf;
        cb = sizeof(buf);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, subKey.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &cb) == ERROR_SUCCESS && buf[0])
            return buf;
        wchar_t found[MAX_PATH] = {};
        if (SearchPathW(nullptr, exeName, nullptr, MAX_PATH, found, nullptr) > 0)
            return found;
        return L"";
    }

    void OpenInlineWebViewDrawer(const std::wstring& url);

    void LaunchWebUrl(AddressBarState& s, HWND hwndOwner, const std::wstring& url, DWORD browserOverride, bool elevate)
    {
        DWORD browser = (browserOverride != 0xFFFFFFFFu) ? browserOverride : s.browserChoice;

        if (browser == XP_ADDRBAR_BROWSER_INLINE && !elevate)
        {
            if (s.hwnd)
            {
                auto* copy = new std::wstring(url);
                if (!PostMessageW(s.hwnd, kMsgOpenInlineUrl, 0, reinterpret_cast<LPARAM>(copy)))
                {
                    delete copy;
                    LaunchShellTarget(hwndOwner, url, L"", false);
                }
                return;
            }
        }

        const wchar_t* exeName = nullptr;
        switch (browser)
        {
        case XP_ADDRBAR_BROWSER_EDGE:    exeName = L"msedge.exe"; break;
        case XP_ADDRBAR_BROWSER_CHROME:  exeName = L"chrome.exe"; break;
        case XP_ADDRBAR_BROWSER_FIREFOX: exeName = L"firefox.exe"; break;
        case XP_ADDRBAR_BROWSER_BRAVE:   exeName = L"brave.exe"; break;
        default: break;
        }

        if (exeName)
        {
            std::wstring exePath = ResolveAppPathExe(exeName);
            if (!exePath.empty())
            {
                if (LaunchShellTarget(hwndOwner, exePath, url, elevate))
                    return;
            }
        }

        LaunchShellTarget(hwndOwner, url, L"", elevate);
    }

    bool TryResolveCustomBang(const std::wstring& bangLower, const std::wstring& arg, std::wstring& outUrl, bool& outIsShellCmd, std::wstring& outCmdFile, std::wstring& outCmdArgs)
    {
        outIsShellCmd = false;
        // 1. User-defined bangs under HKCU\Software\ExplorerPatcher\XPAddressBarBangs
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegBangsKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
        {
            wchar_t tmpl[2048] = {};
            DWORD cb = sizeof(tmpl);
            DWORD type = 0;
            if (RegQueryValueExW(hKey, bangLower.c_str(), nullptr, &type, reinterpret_cast<LPBYTE>(tmpl), &cb) == ERROR_SUCCESS && type == REG_SZ && tmpl[0])
            {
                RegCloseKey(hKey);
                std::wstring t = tmpl;
                std::wstring encoded = UrlEncodeUtf8(arg);
                size_t ph = t.find(L"%s");
                if (ph != std::wstring::npos)
                    t.replace(ph, 2, encoded);
                else if (!arg.empty())
                    t += encoded;
                outUrl = t;
                return true;
            }
            RegCloseKey(hKey);
        }

        // 2. Built-in bangs
        std::wstring encoded = UrlEncodeUtf8(arg);
        if (bangLower == L"!gh")
        {
            outUrl = arg.empty() ? L"https://github.com" : (L"https://github.com/search?q=" + encoded);
            return true;
        }
        if (bangLower == L"!ms")
        {
            outUrl = arg.empty() ? L"https://learn.microsoft.com" : (L"https://learn.microsoft.com/en-us/search/?terms=" + encoded);
            return true;
        }
        if (bangLower == L"!kb")
        {
            std::wstring digits = arg;
            std::wstring low = ToLowerCopy(digits);
            if (low.rfind(L"kb", 0) == 0) digits = digits.substr(2);
            outUrl = L"https://support.microsoft.com/help/" + UrlEncodeUtf8(digits);
            return true;
        }
        if (bangLower == L"!yt")
        {
            outUrl = arg.empty() ? L"https://www.youtube.com" : (L"https://www.youtube.com/results?search_query=" + encoded);
            return true;
        }
        if (bangLower == L"!g")
        {
            outUrl = arg.empty() ? L"https://www.google.com" : (L"https://www.google.com/search?q=" + encoded);
            return true;
        }
        if (bangLower == L"!ddg")
        {
            outUrl = arg.empty() ? L"https://duckduckgo.com" : (L"https://duckduckgo.com/?q=" + encoded);
            return true;
        }
        if (bangLower == L"!bing")
        {
            outUrl = arg.empty() ? L"https://www.bing.com" : (L"https://www.bing.com/search?q=" + encoded);
            return true;
        }
        if (bangLower == L"!rdp" && !arg.empty())
        {
            outIsShellCmd = true;
            outCmdFile = L"mstsc.exe";
            outCmdArgs = L"/v:" + arg;
            return true;
        }
        if (bangLower == L"!ssh" && !arg.empty())
        {
            outIsShellCmd = true;
            std::wstring wt = ResolveAppPathExe(L"wt.exe");
            if (!wt.empty())
            {
                outCmdFile = wt;
                outCmdArgs = L"ssh " + arg;
            }
            else
            {
                outCmdFile = L"cmd.exe";
                outCmdArgs = L"/k ssh " + arg;
            }
            return true;
        }
        if (bangLower == L"!ping" && !arg.empty())
        {
            outIsShellCmd = true;
            outCmdFile = L"cmd.exe";
            outCmdArgs = L"/k ping " + arg;
            return true;
        }
        return false;
    }

    bool HasExplicitScheme(const std::wstring& s)
    {
        size_t colon = s.find(L':');
        if (colon == std::wstring::npos || colon < 2) return false;
        if (!std::iswalpha(s[0])) return false;
        for (size_t i = 1; i < colon; ++i)
        {
            wchar_t c = s[i];
            if (!std::iswalnum(c) && c != L'+' && c != L'-' && c != L'.')
                return false;
        }
        return true;
    }

    bool IsWebUrl(const std::wstring& s)
    {
        std::wstring low = ToLowerCopy(s);
        return low.rfind(L"http://", 0) == 0 || low.rfind(L"https://", 0) == 0;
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
            if (c == L'.') ++dots;
            else if (std::iswdigit(c)) hasDigit = true;
            else return false;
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

        size_t tldLen = host.size() - dotPos - 1;
        if (tldLen < 2 || tldLen > 24) return false;
        for (size_t i = dotPos + 1; i < host.size(); ++i)
        {
            if (!std::iswalpha(host[i])) return false;
        }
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

    void NavigateAddress(AddressBarState& s, HWND hwndOwner, const std::wstring& rawInput, bool elevate)
    {
        std::wstring trimmed = TrimWhitespace(rawInput);
        if (trimmed.empty()) return;

        AddHistoryEntry(s, trimmed);

        // 0. Check browser prefix override: edge:, chrome:, ff:, firefox:, brave:, inline:, preview:
        DWORD browserOverride = 0xFFFFFFFFu;
        std::wstring work = trimmed;
        {
            size_t colon = work.find(L':');
            if (colon != std::wstring::npos && colon >= 2 && colon <= 8)
            {
                std::wstring pfx = ToLowerCopy(work.substr(0, colon));
                if (pfx == L"edge")         { browserOverride = XP_ADDRBAR_BROWSER_EDGE;    work = TrimWhitespace(work.substr(colon + 1)); }
                else if (pfx == L"chrome")  { browserOverride = XP_ADDRBAR_BROWSER_CHROME;  work = TrimWhitespace(work.substr(colon + 1)); }
                else if (pfx == L"ff" || pfx == L"firefox") { browserOverride = XP_ADDRBAR_BROWSER_FIREFOX; work = TrimWhitespace(work.substr(colon + 1)); }
                else if (pfx == L"brave")   { browserOverride = XP_ADDRBAR_BROWSER_BRAVE;   work = TrimWhitespace(work.substr(colon + 1)); }
                else if (pfx == L"inline" || pfx == L"preview") { browserOverride = XP_ADDRBAR_BROWSER_INLINE; work = TrimWhitespace(work.substr(colon + 1)); }
            }
        }
        if (work.empty()) return;

        // 0b. Custom / built-in bangs (!gh, !ms, !kb, !yt, !rdp, !ssh, !ping, ...)
        if (work[0] == L'!')
        {
            size_t sp = work.find(L' ');
            std::wstring bang = ToLowerCopy((sp == std::wstring::npos) ? work : work.substr(0, sp));
            std::wstring arg = (sp == std::wstring::npos) ? L"" : TrimWhitespace(work.substr(sp + 1));
            std::wstring bangUrl, cmdFile, cmdArgs;
            bool isCmd = false;
            if (TryResolveCustomBang(bang, arg, bangUrl, isCmd, cmdFile, cmdArgs))
            {
                if (isCmd)
                    LaunchShellTarget(hwndOwner, cmdFile, cmdArgs, elevate);
                else
                    LaunchWebUrl(s, hwndOwner, bangUrl, browserOverride, elevate);
                return;
            }
        }

        // Expand environment variables (%USERPROFILE%, %WINDIR%, etc.)
        std::wstring expanded = work;
        if (work.find(L'%') != std::wstring::npos)
        {
            wchar_t expBuf[2048];
            DWORD n = ExpandEnvironmentStringsW(work.c_str(), expBuf, static_cast<DWORD>(sizeof(expBuf) / sizeof(expBuf[0])));
            if (n > 0 && n < (sizeof(expBuf) / sizeof(expBuf[0])))
                expanded = expBuf;
        }

        // 1. Explicit URI scheme
        if (HasExplicitScheme(expanded))
        {
            if (IsWebUrl(expanded))
                LaunchWebUrl(s, hwndOwner, expanded, browserOverride, elevate);
            else
                LaunchShellTarget(hwndOwner, expanded, L"", elevate);
            return;
        }

        // 2. Local filesystem or UNC path
        if (browserOverride == 0xFFFFFFFFu && LooksLikeLocalPath(expanded))
        {
            LaunchShellTarget(hwndOwner, expanded, L"", elevate);
            return;
        }

        // 3. Bare URL / domain / localhost / IPv4
        bool useHttp = false;
        if (LooksLikeBareUrl(expanded, useHttp))
        {
            std::wstring url = (useHttp ? L"http://" : L"https://") + expanded;
            LaunchWebUrl(s, hwndOwner, url, browserOverride, elevate);
            return;
        }

        // 4. Executable / command (optionally with arguments)
        if (browserOverride == 0xFFFFFFFFu)
        {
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
                if (LaunchShellTarget(hwndOwner, cmdToken, cmdArgs, elevate))
                    return;
            }
        }

        // 5. Web search fallback in configured/preferred browser
        if (s.searchEngine == XP_ADDRBAR_SEARCH_NONE && browserOverride == 0xFFFFFFFFu)
        {
            LaunchShellTarget(hwndOwner, expanded, L"", elevate);
            return;
        }

        std::wstring encoded = UrlEncodeUtf8(work);
        std::wstring searchUrl;
        switch (s.searchEngine)
        {
        case XP_ADDRBAR_SEARCH_DUCKDUCKGO: searchUrl = L"https://duckduckgo.com/?q=" + encoded; break;
        case XP_ADDRBAR_SEARCH_BING:       searchUrl = L"https://www.bing.com/search?q=" + encoded; break;
        case XP_ADDRBAR_SEARCH_GOOGLE:
        default:                           searchUrl = L"https://www.google.com/search?q=" + encoded; break;
        }
        LaunchWebUrl(s, hwndOwner, searchUrl, browserOverride, elevate);
    }

    void ExecuteComboInput(AddressBarState& s, HWND hwndOwner, HWND hwndCombo, bool elevate)
    {
        if (!hwndCombo) return;
        wchar_t buf[2048] = {};
        GetWindowTextW(hwndCombo, buf, static_cast<int>(sizeof(buf) / sizeof(buf[0])));
        std::wstring input = TrimWhitespace(buf);
        if (input.empty()) return;

        NavigateAddress(s, hwndOwner, input, elevate);

        if (s.mode == XP_ADDRBAR_HOTKEY_POPUP && hwndOwner == s.hwnd)
        {
            s.popupVisible = false;
            ShowWindow(s.hwnd, SW_HIDE);
        }
    }

    // -------------------------------------------------------------------------
    // Embedded WebView2 Inline Mini-Browser Drawer
    // -------------------------------------------------------------------------
#if EP_HAVE_WEBVIEW2
    typedef HRESULT(STDAPICALLTYPE* CreateCoreWebView2EnvWithOptions_t)(
        PCWSTR browserExecutableFolder,
        PCWSTR userDataFolder,
        ICoreWebView2EnvironmentOptions* environmentOptions,
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler
    );

    class WvControllerHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler
    {
        std::atomic<ULONG> m_ref{ 1 };
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv) return E_POINTER;
            if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)
            {
                *ppv = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            ULONG r = --m_ref;
            if (r == 0) delete this;
            return r;
        }
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Controller* controller) override
        {
            g_bar.wvInitializing = false;
            if (FAILED(result) || !controller || !g_bar.hwndDrawerHost)
            {
                if (!g_bar.drawerCurrentUrl.empty())
                    LaunchShellTarget(g_bar.hwnd, g_bar.drawerCurrentUrl, L"", false);
                if (g_bar.hwndDrawer) ShowWindow(g_bar.hwndDrawer, SW_HIDE);
                return S_OK;
            }
            g_bar.wvCtrl = controller;
            g_bar.wvCtrl->AddRef();
            g_bar.wvCtrl->get_CoreWebView2(&g_bar.wvCore);

            RECT rc = {};
            GetClientRect(g_bar.hwndDrawerHost, &rc);
            g_bar.wvCtrl->put_Bounds(rc);
            g_bar.wvCtrl->put_IsVisible(TRUE);

            if (g_bar.wvCore && !g_bar.drawerCurrentUrl.empty())
                g_bar.wvCore->Navigate(g_bar.drawerCurrentUrl.c_str());
            return S_OK;
        }
    };

    class WvEnvHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler
    {
        std::atomic<ULONG> m_ref{ 1 };
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv) return E_POINTER;
            if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)
            {
                *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            ULONG r = --m_ref;
            if (r == 0) delete this;
            return r;
        }
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Environment* env) override
        {
            if (FAILED(result) || !env || !g_bar.hwndDrawerHost)
            {
                g_bar.wvInitializing = false;
                if (!g_bar.drawerCurrentUrl.empty())
                    LaunchShellTarget(g_bar.hwnd, g_bar.drawerCurrentUrl, L"", false);
                if (g_bar.hwndDrawer) ShowWindow(g_bar.hwndDrawer, SW_HIDE);
                return S_OK;
            }
            g_bar.wvEnv = env;
            g_bar.wvEnv->AddRef();
            auto* ctrlHandler = new WvControllerHandler();
            HRESULT hr = g_bar.wvEnv->CreateCoreWebView2Controller(g_bar.hwndDrawerHost, ctrlHandler);
            ctrlHandler->Release();
            if (FAILED(hr))
            {
                g_bar.wvInitializing = false;
                if (!g_bar.drawerCurrentUrl.empty())
                    LaunchShellTarget(g_bar.hwnd, g_bar.drawerCurrentUrl, L"", false);
                if (g_bar.hwndDrawer) ShowWindow(g_bar.hwndDrawer, SW_HIDE);
            }
            return S_OK;
        }
    };

    void LayoutDrawerWindow(AddressBarState& s)
    {
        if (!s.hwndDrawer) return;
        RECT rc = {};
        GetClientRect(s.hwndDrawer, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int tbH = ScaleDip(32, s.dpi);
        int pad = ScaleDip(4, s.dpi);
        int btnH = ScaleDip(24, s.dpi);
        int btnW = ScaleDip(28, s.dpi);
        int x = pad;

        if (s.hwndDrawerBack)   { MoveWindow(s.hwndDrawerBack, x, pad, btnW, btnH, TRUE); x += btnW + pad; }
        if (s.hwndDrawerFwd)    { MoveWindow(s.hwndDrawerFwd, x, pad, btnW, btnH, TRUE); x += btnW + pad; }
        if (s.hwndDrawerReload) { MoveWindow(s.hwndDrawerReload, x, pad, btnW, btnH, TRUE); x += btnW + pad; }

        int closeW = ScaleDip(28, s.dpi);
        int popW = ScaleDip(116, s.dpi);
        if (s.hwndDrawerClose)  MoveWindow(s.hwndDrawerClose, w - closeW - pad, pad, closeW, btnH, TRUE);
        if (s.hwndDrawerPopOut) MoveWindow(s.hwndDrawerPopOut, w - closeW - popW - pad * 2, pad, popW, btnH, TRUE);

        if (s.hwndDrawerHost)
        {
            MoveWindow(s.hwndDrawerHost, 0, tbH, w, (std::max)(1, h - tbH), TRUE);
            if (s.wvCtrl)
            {
                RECT rcHost = {};
                GetClientRect(s.hwndDrawerHost, &rcHost);
                s.wvCtrl->put_Bounds(rcHost);
            }
        }
    }

    LRESULT CALLBACK DrawerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_CREATE:
        {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_bar.hwndDrawerBack   = CreateWindowExW(0, WC_BUTTONW, L"<", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 28, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdBackBtn)), hInst, nullptr);
            g_bar.hwndDrawerFwd    = CreateWindowExW(0, WC_BUTTONW, L">", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 28, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdFwdBtn)), hInst, nullptr);
            g_bar.hwndDrawerReload = CreateWindowExW(0, WC_BUTTONW, L"R", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 28, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdReloadBtn)), hInst, nullptr);
            g_bar.hwndDrawerPopOut = CreateWindowExW(0, WC_BUTTONW, L"Open in Browser", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 116, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdPopOutBtn)), hInst, nullptr);
            g_bar.hwndDrawerClose  = CreateWindowExW(0, WC_BUTTONW, L"X", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 28, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdCloseBtn)), hInst, nullptr);
            g_bar.hwndDrawerHost   = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 32, 640, 420, hwnd, nullptr, hInst, nullptr);
            if (g_bar.hFont)
            {
                for (HWND b : { g_bar.hwndDrawerBack, g_bar.hwndDrawerFwd, g_bar.hwndDrawerReload, g_bar.hwndDrawerPopOut, g_bar.hwndDrawerClose })
                    if (b) SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_bar.hFont), TRUE);
            }
            LayoutDrawerWindow(g_bar);
            return 0;
        }
        case WM_SIZE:
            LayoutDrawerWindow(g_bar);
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case kCtrlIdBackBtn:   if (g_bar.wvCore) g_bar.wvCore->GoBack(); return 0;
            case kCtrlIdFwdBtn:    if (g_bar.wvCore) g_bar.wvCore->GoForward(); return 0;
            case kCtrlIdReloadBtn: if (g_bar.wvCore) g_bar.wvCore->Reload(); return 0;
            case kCtrlIdPopOutBtn:
            {
                std::wstring url = g_bar.drawerCurrentUrl;
                if (g_bar.wvCore)
                {
                    LPWSTR curUri = nullptr;
                    if (SUCCEEDED(g_bar.wvCore->get_Source(&curUri)) && curUri)
                    {
                        url = curUri;
                        CoTaskMemFree(curUri);
                    }
                }
                if (!url.empty()) LaunchShellTarget(hwnd, url, L"", false);
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            case kCtrlIdCloseBtn:
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            break;
        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        case WM_PAINT:
        {
            PAINTSTRUCT ps = {};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_bar.hBgBrush);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            if (g_bar.wvCore) { g_bar.wvCore->Release(); g_bar.wvCore = nullptr; }
            if (g_bar.wvCtrl) { g_bar.wvCtrl->Close(); g_bar.wvCtrl->Release(); g_bar.wvCtrl = nullptr; }
            if (g_bar.wvEnv)  { g_bar.wvEnv->Release(); g_bar.wvEnv = nullptr; }
            g_bar.hwndDrawer = nullptr;
            g_bar.hwndDrawerHost = nullptr;
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HMODULE LoadWebView2Loader()
    {
        static HMODULE s_hLoader = nullptr;
        if (s_hLoader) return s_hLoader;

        wchar_t pf[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, SHGFP_TYPE_CURRENT, pf)))
        {
            std::wstring p = std::wstring(pf) + L"\\ExplorerPatcher\\WebView2Loader.dll";
            s_hLoader = LoadLibraryW(p.c_str());
            if (s_hLoader) return s_hLoader;
        }
        s_hLoader = LoadLibraryW(L"WebView2Loader.dll");
        return s_hLoader;
    }

    void OpenInlineWebViewDrawer(const std::wstring& url)
    {
        g_bar.drawerCurrentUrl = url;

        HMODULE hLoader = LoadWebView2Loader();
        auto pfnCreate = hLoader
            ? reinterpret_cast<CreateCoreWebView2EnvWithOptions_t>(GetProcAddress(hLoader, "CreateCoreWebView2EnvironmentWithOptions"))
            : nullptr;
        if (!pfnCreate)
        {
            LaunchShellTarget(g_bar.hwnd, url, L"", false);
            return;
        }

        if (!g_bar.hwndDrawer)
        {
            WNDCLASSEXW wc = { sizeof(wc) };
            wc.style = CS_HREDRAW | CS_VREDRAW;
            wc.lpfnWndProc = DrawerWndProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = kDrawerClassName;
            RegisterClassExW(&wc);

            g_bar.hwndDrawer = CreateWindowExW(
                WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                kDrawerClassName,
                L"XP Address Bar - Quick Browser",
                WS_POPUP | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                0, 0, ScaleDip(680, g_bar.dpi), ScaleDip(480, g_bar.dpi),
                g_bar.hwnd,
                nullptr,
                GetModuleHandleW(nullptr),
                nullptr
            );
            if (!g_bar.hwndDrawer)
            {
                LaunchShellTarget(g_bar.hwnd, url, L"", false);
                return;
            }
            BOOL darkAttr = g_bar.darkMode ? TRUE : FALSE;
            DwmSetWindowAttribute(g_bar.hwndDrawer, 20, &darkAttr, sizeof(darkAttr));
        }

        RECT rcBar = {};
        GetWindowRect(g_bar.hwnd, &rcBar);
        HMONITOR hMon = MonitorFromWindow(g_bar.hwnd, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(hMon, &mi);

        int dw = ScaleDip(680, g_bar.dpi);
        int dh = ScaleDip(480, g_bar.dpi);
        int dx = rcBar.right - dw;
        if (dx < mi.rcWork.left + 8) dx = mi.rcWork.left + 8;
        if (dx + dw > mi.rcWork.right - 8) dx = mi.rcWork.right - dw - 8;

        int dy = rcBar.top - dh - ScaleDip(8, g_bar.dpi);
        if (dy < mi.rcWork.top + 8) dy = rcBar.bottom + ScaleDip(8, g_bar.dpi);
        if (dy + dh > mi.rcWork.bottom - 8) dy = mi.rcWork.bottom - dh - 8;

        SetWindowPos(g_bar.hwndDrawer, HWND_TOPMOST, dx, dy, dw, dh, SWP_SHOWWINDOW);
        SetForegroundWindow(g_bar.hwndDrawer);
        LayoutDrawerWindow(g_bar);

        if (g_bar.wvCore)
        {
            g_bar.wvCore->Navigate(url.c_str());
        }
        else if (!g_bar.wvInitializing)
        {
            g_bar.wvInitializing = true;
            wchar_t localAppData[MAX_PATH] = {};
            std::wstring userDataDir;
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData)))
                userDataDir = std::wstring(localAppData) + L"\\ExplorerPatcher\\XPAddressBarWebView2";

            auto* envHandler = new WvEnvHandler();
            HRESULT hr = pfnCreate(nullptr, userDataDir.empty() ? nullptr : userDataDir.c_str(), nullptr, envHandler);
            envHandler->Release();
            if (FAILED(hr))
            {
                g_bar.wvInitializing = false;
                ShowWindow(g_bar.hwndDrawer, SW_HIDE);
                LaunchShellTarget(g_bar.hwnd, url, L"", false);
            }
        }
    }
#else
    void OpenInlineWebViewDrawer(const std::wstring& url)
    {
        LaunchShellTarget(g_bar.hwnd, url, L"", false);
    }
#endif

    // -------------------------------------------------------------------------
    // Shared Rendering & Layout Helpers
    // -------------------------------------------------------------------------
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

        auto applyToControls = [&](HWND hwndRoot, HWND hwndCombo, HWND hwndGo)
        {
            if (hwndCombo && s.hFont)
            {
                SendMessageW(hwndCombo, WM_SETFONT, reinterpret_cast<WPARAM>(s.hFont), TRUE);
                SetWindowTheme(hwndCombo, s.darkMode ? L"DarkMode_CFD" : L"Explorer", nullptr);
            }
            if (hwndGo && s.hFont)
                SendMessageW(hwndGo, WM_SETFONT, reinterpret_cast<WPARAM>(s.hFont), TRUE);
            if (hwndRoot)
            {
                BOOL darkAttr = s.darkMode ? TRUE : FALSE;
                DwmSetWindowAttribute(hwndRoot, 20, &darkAttr, sizeof(darkAttr));
            }
        };

        applyToControls(s.hwnd, s.hwndCombo, s.hwndGoBtn);
        for (MirrorBar* m : s.mirrors)
        {
            if (m) applyToControls(m->hwnd, m->hwndCombo, m->hwndGoBtn);
        }
    }

    void LayoutBarChildren(HWND hwnd, HWND hwndCombo, HWND hwndGoBtn, UINT dpi)
    {
        if (!hwnd || !hwndCombo || !hwndGoBtn) return;
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        int width = rc.right - rc.left;
        int height = rc.bottom - rc.top;

        int padX = ScaleDip(6, dpi);
        int gripW = ScaleDip(10, dpi);
        int labelW = ScaleDip(50, dpi);
        int goBtnW = ScaleDip(46, dpi);
        int gap = ScaleDip(4, dpi);

        int comboX = padX + gripW + labelW;
        int comboW = width - comboX - goBtnW - gap - padX;
        if (comboW < ScaleDip(60, dpi)) comboW = ScaleDip(60, dpi);

        int comboH = ScaleDip(22, dpi);
        int comboY = (height - comboH) / 2;
        if (comboY < 2) comboY = 2;

        MoveWindow(hwndCombo, comboX, comboY, comboW, ScaleDip(240, dpi), TRUE);
        MoveWindow(hwndGoBtn, comboX + comboW + gap, comboY, goBtnW, comboH, TRUE);
    }

    void DrawXpGoButton(const DRAWITEMSTRUCT* dis, const AddressBarState& s, UINT dpi)
    {
        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;
        bool pressed = (dis->itemState & ODS_SELECTED) != 0;

        COLORREF bg = s.darkMode ? RGB(42, 42, 42) : RGB(236, 236, 236);
        COLORREF border = s.darkMode ? RGB(78, 78, 78) : RGB(175, 175, 175);
        if (pressed) bg = s.darkMode ? RGB(58, 58, 58) : RGB(212, 224, 240);

        HBRUSH hBr = CreateSolidBrush(bg);
        HPEN hPen = CreatePen(PS_SOLID, 1, border);
        HGDIOBJ oldBr = SelectObject(hdc, hBr);
        HGDIOBJ oldPen = SelectObject(hdc, hPen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, ScaleDip(4, dpi), ScaleDip(4, dpi));
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(hBr);
        DeleteObject(hPen);

        int arrowSize = ScaleDip(11, dpi);
        int ax = rc.left + ScaleDip(4, dpi);
        int ay = rc.top + ((rc.bottom - rc.top) - arrowSize) / 2;

        HBRUSH hGreen = CreateSolidBrush(pressed ? RGB(46, 138, 46) : RGB(62, 168, 62));
        HPEN hGreenPen = CreatePen(PS_SOLID, 1, RGB(34, 112, 34));
        oldBr = SelectObject(hdc, hGreen);
        oldPen = SelectObject(hdc, hGreenPen);
        POINT tri[3] = {
            { ax, ay },
            { ax + arrowSize - ScaleDip(2, dpi), ay + arrowSize / 2 },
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
        rcText.left = ax + arrowSize + ScaleDip(2, dpi);
        DrawTextW(hdc, L"Go", -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
    }

    void PaintBarBackground(HWND hwnd, HDC hdc, const AddressBarState& s, UINT dpi, bool drawFrame)
    {
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, s.hBgBrush);

        if (drawFrame)
        {
            HPEN hFrame = CreatePen(PS_SOLID, 1, s.darkMode ? RGB(72, 72, 72) : RGB(180, 180, 180));
            HGDIOBJ oldPen = SelectObject(hdc, hFrame);
            HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(hFrame);
        }

        int gripX = ScaleDip(6, dpi);
        int dotSize = (std::max)(1, ScaleDip(2, dpi));
        int midY = (rc.bottom - rc.top) / 2;
        COLORREF dotColor = s.darkMode ? RGB(110, 110, 110) : RGB(145, 145, 145);
        HBRUSH hDot = CreateSolidBrush(dotColor);
        for (int dy = -6; dy <= 6; dy += 4)
        {
            RECT rDot = { gripX, midY + ScaleDip(dy, dpi), gripX + dotSize, midY + ScaleDip(dy, dpi) + dotSize };
            FillRect(hdc, &rDot, hDot);
        }
        DeleteObject(hDot);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, s.darkMode ? RGB(232, 232, 232) : RGB(30, 30, 30));
        HGDIOBJ oldFont = SelectObject(hdc, s.hFont);
        RECT rcLabel = { ScaleDip(14, dpi), rc.top, ScaleDip(64, dpi), rc.bottom };
        DrawTextW(hdc, L"Address", -1, &rcLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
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

    void ApplyWindowBounds(HWND hwnd, HWND hwndCombo, HWND hwndGoBtn, UINT dpi, HWND zOrder, int x, int y, int w, int h, bool show, bool forceShow)
    {
        if (!forceShow && hwndCombo && SendMessageW(hwndCombo, CB_GETDROPPEDSTATE, 0, 0))
            return;

        bool currentlyVisible = IsWindowVisible(hwnd) != FALSE;
        RECT rcCur = {};
        GetWindowRect(hwnd, &rcCur);
        bool sameRect = (rcCur.left == x && rcCur.top == y && (rcCur.right - rcCur.left) == w && (rcCur.bottom - rcCur.top) == h);

        if (!forceShow && sameRect && currentlyVisible == show)
            return;

        UINT flags = SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
        SetWindowPos(hwnd, zOrder, x, y, w, h, flags);
        if (show)
            LayoutBarChildren(hwnd, hwndCombo, hwndGoBtn, dpi);
    }

    // -------------------------------------------------------------------------
    // Multi-Monitor Secondary Taskbar Mirror Bars
    // -------------------------------------------------------------------------
    void DestroyMirrorBars(AddressBarState& s)
    {
        for (MirrorBar* m : s.mirrors)
        {
            if (m)
            {
                if (m->hwnd && IsWindow(m->hwnd))
                    DestroyWindow(m->hwnd);
                delete m;
            }
        }
        s.mirrors.clear();
    }

    LRESULT CALLBACK MirrorEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        auto* m = reinterpret_cast<MirrorBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (m && msg == WM_KEYDOWN)
        {
            if (wParam == VK_RETURN)
            {
                bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                ExecuteComboInput(g_bar, m->hwnd, m->hwndCombo, elevate);
                return 0;
            }
            if (wParam == VK_ESCAPE)
            {
                SetWindowTextW(m->hwndCombo, L"");
                return 0;
            }
        }
        else if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE))
        {
            return 0;
        }
        return (m && m->origEditProc) ? CallWindowProcW(m->origEditProc, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT CALLBACK MirrorWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        auto* m = reinterpret_cast<MirrorBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (msg)
        {
        case WM_NCCREATE:
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_CREATE:
            if (m)
            {
                m->hwnd = hwnd;
                m->dpi = GetDpiForWindow(hwnd);
                if (m->dpi == 0) m->dpi = 96;
                m->hwndCombo = CreateWindowExW(0, WC_COMBOBOXW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                    0, 0, 100, 200, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdCombo)), GetModuleHandleW(nullptr), nullptr);
                COMBOBOXINFO cbi = { sizeof(cbi) };
                if (m->hwndCombo && GetComboBoxInfo(m->hwndCombo, &cbi) && cbi.hwndItem)
                {
                    m->hwndEdit = cbi.hwndItem;
                    SetWindowLongPtrW(m->hwndEdit, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(m));
                    m->origEditProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(m->hwndEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MirrorEditSubclassProc)));
                    SHAutoComplete(m->hwndEdit, SHACF_DEFAULT | SHACF_URLALL | SHACF_FILESYSTEM);
                    SendMessageW(m->hwndEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"URL, search, path, or !bang..."));
                }
                m->hwndGoBtn = CreateWindowExW(0, WC_BUTTONW, L"Go", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                    0, 0, 44, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdGoBtn)), GetModuleHandleW(nullptr), nullptr);
                if (g_bar.hFont)
                {
                    SendMessageW(m->hwndCombo, WM_SETFONT, reinterpret_cast<WPARAM>(g_bar.hFont), TRUE);
                    SendMessageW(m->hwndGoBtn, WM_SETFONT, reinterpret_cast<WPARAM>(g_bar.hFont), TRUE);
                    SetWindowTheme(m->hwndCombo, g_bar.darkMode ? L"DarkMode_CFD" : L"Explorer", nullptr);
                }
                RefreshComboBox(m->hwndCombo, g_bar.history);
                LayoutBarChildren(hwnd, m->hwndCombo, m->hwndGoBtn, m->dpi);
            }
            return 0;
        case WM_COMMAND:
            if (m && LOWORD(wParam) == kCtrlIdGoBtn && HIWORD(wParam) == BN_CLICKED)
            {
                bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                ExecuteComboInput(g_bar, hwnd, m->hwndCombo, elevate);
                return 0;
            }
            break;
        case WM_DRAWITEM:
        {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (m && dis && dis->CtlID == kCtrlIdGoBtn)
            {
                DrawXpGoButton(dis, g_bar, m->dpi);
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
            PaintBarBackground(hwnd, hdc, g_bar, m ? m->dpi : 96, false);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            if (m) LayoutBarChildren(hwnd, m->hwndCombo, m->hwndGoBtn, m->dpi);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void SyncMirrorBars(AddressBarState& s, bool forceShow)
    {
        if (s.mode != XP_ADDRBAR_TASKBAR || !s.multiMonitor || IsFullscreenActive())
        {
            DestroyMirrorBars(s);
            return;
        }

        std::vector<HWND> secTrays;
        HWND hSec = nullptr;
        while ((hSec = FindWindowExW(nullptr, hSec, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr)
        {
            if (IsWindowVisible(hSec)) secTrays.push_back(hSec);
        }

        // Remove mirrors whose secondary tray disappeared
        for (auto it = s.mirrors.begin(); it != s.mirrors.end(); )
        {
            MirrorBar* m = *it;
            if (!m || std::find(secTrays.begin(), secTrays.end(), m->hwndTray) == secTrays.end())
            {
                if (m && m->hwnd && IsWindow(m->hwnd)) DestroyWindow(m->hwnd);
                delete m;
                it = s.mirrors.erase(it);
            }
            else
            {
                ++it;
            }
        }

        for (HWND tray : secTrays)
        {
            MirrorBar* found = nullptr;
            for (MirrorBar* m : s.mirrors)
            {
                if (m && m->hwndTray == tray) { found = m; break; }
            }
            if (!found)
            {
                found = new MirrorBar();
                found->hwndTray = tray;
                CreateWindowExW(
                    WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                    kMirrorClassName,
                    L"XP Address Bar",
                    WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                    0, 0, kDefaultBarWidthDip, kDefaultBarHeightDip,
                    nullptr, nullptr, GetModuleHandleW(nullptr), found
                );
                if (found->hwnd)
                    s.mirrors.push_back(found);
                else
                    delete found;
            }

            if (found && found->hwnd)
            {
                RECT rcTray = {};
                if (GetWindowRect(tray, &rcTray))
                {
                    int trayW = rcTray.right - rcTray.left;
                    int trayH = rcTray.bottom - rcTray.top;
                    if (trayW > trayH && trayH > 10)
                    {
                        int barW = ScaleDip(s.barWidthDip, found->dpi);
                        int barH = (std::min)(ScaleDip(kDefaultBarHeightDip, found->dpi), (std::max)(ScaleDip(22, found->dpi), trayH - 4));
                        int x = rcTray.right - barW - ScaleDip(80, found->dpi);
                        int y = rcTray.top + (trayH - barH) / 2;
                        ApplyWindowBounds(found->hwnd, found->hwndCombo, found->hwndGoBtn, found->dpi, HWND_TOPMOST, x, y, barW, barH, true, forceShow);
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Primary Placement (cooperates cleanly with ServerStatusBadge)
    // -------------------------------------------------------------------------
    void UpdatePlacement(AddressBarState& s, bool forceShow)
    {
        if (!s.hwnd) return;

        if (s.mode == XP_ADDRBAR_DISABLED)
        {
            s.dockedReservedPx.store(0);
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            DestroyMirrorBars(s);
            return;
        }

        if (s.mode == XP_ADDRBAR_HOTKEY_POPUP)
        {
            s.dockedReservedPx.store(0);
            DestroyMirrorBars(s);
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

            int w = ScaleDip((std::max)(s.barWidthDip, 440), s.dpi);
            int h = ScaleDip(34, s.dpi);
            int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
            int y = mi.rcWork.top + ScaleDip(18, s.dpi);
            ApplyWindowBounds(s.hwnd, s.hwndCombo, s.hwndGoBtn, s.dpi, HWND_TOPMOST, x, y, w, h, true, forceShow);
            return;
        }

        if (s.mode == XP_ADDRBAR_FLOATING)
        {
            s.dockedReservedPx.store(0);
            DestroyMirrorBars(s);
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
            ApplyWindowBounds(s.hwnd, s.hwndCombo, s.hwndGoBtn, s.dpi, zOrder, x, y, w, h, !IsFullscreenActive(), forceShow);
            return;
        }

        // XP_ADDRBAR_TASKBAR
        HWND hTray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!hTray || !IsWindowVisible(hTray) || IsFullscreenActive())
        {
            s.dockedReservedPx.store(0);
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            DestroyMirrorBars(s);
            return;
        }

        RECT rcTray = {};
        if (!GetWindowRect(hTray, &rcTray))
        {
            s.dockedReservedPx.store(0);
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        int trayW = rcTray.right - rcTray.left;
        int trayH = rcTray.bottom - rcTray.top;
        if (trayW <= 10 || trayH <= 10)
        {
            s.dockedReservedPx.store(0);
            if (IsWindowVisible(s.hwnd)) ShowWindow(s.hwnd, SW_HIDE);
            return;
        }

        int barW = ScaleDip(s.barWidthDip, s.dpi);
        int barH = ScaleDip(kDefaultBarHeightDip, s.dpi);
        int x = rcTray.right - barW - ScaleDip(12, s.dpi);
        int y = rcTray.top + (trayH - barH) / 2;

        if (trayW > trayH)
        {
            HWND hNotify = FindWindowExW(hTray, nullptr, L"TrayNotifyWnd", nullptr);
            if (hNotify && IsWindowVisible(hNotify))
            {
                RECT rcNotify = {};
                if (GetWindowRect(hNotify, &rcNotify) && rcNotify.left > rcTray.left + ScaleDip(120, s.dpi))
                {
                    int maxAvail = (rcNotify.left - rcTray.left) / 2;
                    if (barW > maxAvail && maxAvail >= ScaleDip(kMinBarWidthDip, s.dpi))
                        barW = maxAvail;
                    x = rcNotify.left - barW - ScaleDip(8, s.dpi);
                }
            }
            if (barH > trayH - 4) barH = (std::max)(ScaleDip(22, s.dpi), trayH - 4);
            y = rcTray.top + (trayH - barH) / 2;
            s.dockedReservedPx.store(barW + ScaleDip(12, s.dpi));
        }
        else
        {
            RECT work = {};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            x = work.right - barW - ScaleDip(12, s.dpi);
            y = work.bottom - barH - ScaleDip(12, s.dpi);
            s.dockedReservedPx.store(0);
        }

        ApplyWindowBounds(s.hwnd, s.hwndCombo, s.hwndGoBtn, s.dpi, HWND_TOPMOST, x, y, barW, barH, true, forceShow);
        SyncMirrorBars(s, forceShow);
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
            AttachThreadInput(fgTid, curTid, FALSE);
    }

    void ShowContextMenu(AddressBarState& s, POINT ptScreen)
    {
        HMENU hMenu = CreatePopupMenu();
        if (!hMenu) return;

        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_TASKBAR ? MF_CHECKED : 0), kCmdModeTaskbar, L"Docked on Taskbar");
        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_FLOATING ? MF_CHECKED : 0), kCmdModeFloating, L"Floating (Anywhere on Screen)");
        AppendMenuW(hMenu, MF_STRING | (s.mode == XP_ADDRBAR_HOTKEY_POPUP ? MF_CHECKED : 0), kCmdModePopup, L"Popup Only (Win+Alt+A)");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING | (s.alwaysOnTop ? MF_CHECKED : 0), kCmdAlwaysOnTop, L"Always on Top (Floating)");
        AppendMenuW(hMenu, MF_STRING | (s.multiMonitor ? MF_CHECKED : 0), kCmdMultiMonitor, L"Mirror on Secondary Taskbars");
        AppendMenuW(hMenu, MF_STRING | (s.deskBandReg ? MF_CHECKED : 0), kCmdDeskBand, L"Register Native Taskbar DeskBand");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

        HMENU hBrowser = CreatePopupMenu();
        if (hBrowser)
        {
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_DEFAULT ? MF_CHECKED : 0), kCmdBrowserDefault, L"System Default Browser");
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_EDGE ? MF_CHECKED : 0), kCmdBrowserEdge, L"Microsoft Edge");
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_CHROME ? MF_CHECKED : 0), kCmdBrowserChrome, L"Google Chrome");
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_FIREFOX ? MF_CHECKED : 0), kCmdBrowserFirefox, L"Mozilla Firefox");
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_BRAVE ? MF_CHECKED : 0), kCmdBrowserBrave, L"Brave");
            AppendMenuW(hBrowser, MF_STRING | (s.browserChoice == XP_ADDRBAR_BROWSER_INLINE ? MF_CHECKED : 0), kCmdBrowserInline, L"Inline WebView2 Drawer");
            AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hBrowser), L"Open URLs In");
        }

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
        AppendMenuW(hMenu, MF_STRING, kCmdServerTools, L"Server Admin & RDP Menu (Win+Alt+S)...");
        AppendMenuW(hMenu, MF_STRING, kCmdQuickLaunch, L"Setup Classic XP Quick Launch");
        AppendMenuW(hMenu, MF_STRING, kCmdExportDiag, L"Export Diagnostics Bundle to Desktop");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, kCmdClearHistory, L"Clear Address History");
        AppendMenuW(hMenu, MF_STRING, kCmdDisable, L"Disable XP Address Bar");

        SetForegroundWindow(s.hwnd);
        UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, 0, s.hwnd, nullptr);
        DestroyMenu(hMenu);

        switch (cmd)
        {
        case kCmdModeTaskbar:      WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_TASKBAR); break;
        case kCmdModeFloating:     WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_FLOATING); break;
        case kCmdModePopup:        WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMode, XP_ADDRBAR_HOTKEY_POPUP); break;
        case kCmdAlwaysOnTop:      WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValAlwaysOnTop, s.alwaysOnTop ? 0 : 1); break;
        case kCmdMultiMonitor:     WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValMultiMonitor, s.multiMonitor ? 0 : 1); break;
        case kCmdDeskBand:
        {
            DWORD next = s.deskBandReg ? 0 : 1;
            WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValDeskBand, next);
            XPAddressBarDeskBand_SetRegistered(next != 0, hModule);
            break;
        }
        case kCmdBrowserDefault:   WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_DEFAULT); break;
        case kCmdBrowserEdge:      WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_EDGE); break;
        case kCmdBrowserChrome:    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_CHROME); break;
        case kCmdBrowserFirefox:   WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_FIREFOX); break;
        case kCmdBrowserBrave:     WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_BRAVE); break;
        case kCmdBrowserInline:    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValBrowser, XP_ADDRBAR_BROWSER_INLINE); break;
        case kCmdSearchGoogle:     WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_GOOGLE); break;
        case kCmdSearchDuckDuckGo: WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_DUCKDUCKGO); break;
        case kCmdSearchBing:       WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_BING); break;
        case kCmdSearchNone:       WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValSearchEngine, XP_ADDRBAR_SEARCH_NONE); break;
        case kCmdServerTools:      ServerTools_ShowAdminMenu(s.hwnd, ptScreen); return;
        case kCmdQuickLaunch:      ServerTools_SetupClassicQuickLaunch(s.hwnd); return;
        case kCmdExportDiag:       ServerTools_ExportDiagnosticsBundle(s.hwnd); return;
        case kCmdClearHistory:
            s.history.clear();
            SaveHistory(s);
            RefreshAllCombos(s);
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
                bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                ExecuteComboInput(g_bar, g_bar.hwnd, g_bar.hwndCombo, elevate);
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
            return 0;
        }
        return CallWindowProcW(g_bar.origEditProc, hwnd, msg, wParam, lParam);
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
                SHAutoComplete(g_bar.hwndEdit, SHACF_DEFAULT | SHACF_URLALL | SHACF_FILESYSTEM);
                SendMessageW(g_bar.hwndEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"URL, search, path, or !bang (Ctrl+Shift+Enter=Admin)"));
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
            RefreshAllCombos(g_bar);
            LayoutBarChildren(hwnd, g_bar.hwndCombo, g_bar.hwndGoBtn, g_bar.dpi);

            if (RegisterHotKey(hwnd, kHotkeyId, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'A') ||
                RegisterHotKey(hwnd, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'A'))
            {
                g_bar.hotkeyRegistered = true;
            }

            if (g_bar.deskBandReg)
                XPAddressBarDeskBand_SetRegistered(TRUE, hModule);

            UINT syncMs = ServerTools_IsRdpLowBandwidthActive() ? 2500u : 1000u;
            SetTimer(hwnd, kTimerSyncId, syncMs, nullptr);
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

        case kMsgOpenInlineUrl:
        {
            auto* urlPtr = reinterpret_cast<std::wstring*>(lParam);
            if (urlPtr)
            {
                OpenInlineWebViewDrawer(*urlPtr);
                delete urlPtr;
            }
            return 0;
        }

        case WM_COMMAND:
            if (LOWORD(wParam) == kCtrlIdGoBtn && HIWORD(wParam) == BN_CLICKED)
            {
                bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                ExecuteComboInput(g_bar, hwnd, g_bar.hwndCombo, elevate);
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
                        ExecuteComboInput(g_bar, hwnd, g_bar.hwndCombo, false);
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
                DrawXpGoButton(dis, g_bar, g_bar.dpi);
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
            PaintBarBackground(hwnd, hdc, g_bar, g_bar.dpi, g_bar.mode != XP_ADDRBAR_TASKBAR);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NCHITTEST:
        {
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (hit == HTCLIENT)
            {
                POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
                ScreenToClient(hwnd, &pt);
                if (pt.x < ScaleDip(6, g_bar.dpi))
                    return HTLEFT; // Live edge resizing of bar width
                if (g_bar.mode == XP_ADDRBAR_FLOATING && pt.x < ScaleDip(64, g_bar.dpi))
                    return HTCAPTION;
            }
            return hit;
        }

        case WM_GETMINMAXINFO:
        {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            if (mmi)
            {
                mmi->ptMinTrackSize.x = ScaleDip(kMinBarWidthDip, g_bar.dpi);
                mmi->ptMaxTrackSize.x = ScaleDip(kMaxBarWidthDip, g_bar.dpi);
            }
            return 0;
        }

        case WM_EXITSIZEMOVE:
        {
            RECT rc = {};
            if (GetWindowRect(hwnd, &rc))
            {
                int newDipW = MulDiv(rc.right - rc.left, 96, static_cast<int>(g_bar.dpi));
                if (newDipW < kMinBarWidthDip) newDipW = kMinBarWidthDip;
                if (newDipW > kMaxBarWidthDip) newDipW = kMaxBarWidthDip;
                g_bar.barWidthDip = newDipW;
                WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValWidth, static_cast<DWORD>(newDipW));

                if (g_bar.mode == XP_ADDRBAR_FLOATING)
                {
                    g_bar.floatX = rc.left;
                    g_bar.floatY = rc.top;
                    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosX, static_cast<DWORD>(rc.left));
                    WriteRegDword(HKEY_CURRENT_USER, kRegEpKey, kValPosY, static_cast<DWORD>(rc.top));
                }
                else
                {
                    UpdatePlacement(g_bar, true);
                }
            }
            return 0;
        }

        case WM_CONTEXTMENU:
        {
            POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            if (pt.x == -1 && pt.y == -1) GetCursorPos(&pt);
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
                    UpdatePlacement(g_bar, false);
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
        {
            DWORD prevDeskBand = g_bar.deskBandReg;
            LoadConfig(g_bar);
            if (g_bar.deskBandReg != prevDeskBand)
                XPAddressBarDeskBand_SetRegistered(g_bar.deskBandReg != 0, hModule);
            UpdateResources(g_bar);
            g_bar.popupVisible = false;
            UpdatePlacement(g_bar, true);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        case WM_SIZE:
            LayoutBarChildren(hwnd, g_bar.hwndCombo, g_bar.hwndGoBtn, g_bar.dpi);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerSyncId);
            DestroyMirrorBars(g_bar);
            if (g_bar.hwndDrawer && IsWindow(g_bar.hwndDrawer)) DestroyWindow(g_bar.hwndDrawer);
            if (g_bar.hotkeyRegistered) { UnregisterHotKey(hwnd, kHotkeyId); g_bar.hotkeyRegistered = false; }
            if (g_bar.hFont) { DeleteObject(g_bar.hFont); g_bar.hFont = nullptr; }
            if (g_bar.hBoldFont) { DeleteObject(g_bar.hBoldFont); g_bar.hBoldFont = nullptr; }
            if (g_bar.hBgBrush) { DeleteObject(g_bar.hBgBrush); g_bar.hBgBrush = nullptr; }
            if (g_bar.hEditBrush) { DeleteObject(g_bar.hEditBrush); g_bar.hEditBrush = nullptr; }
            g_bar.dockedReservedPx.store(0);
            g_bar.hwnd = nullptr;
            PostQuitMessage(0);
            return 0;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    // -------------------------------------------------------------------------
    // Native COM IDeskBand ("XP Address Bar" Taskbar Toolbar)
    // -------------------------------------------------------------------------
    class XPAddressBarDeskBand final : public IDeskBand, public IObjectWithSite
    {
        std::atomic<ULONG> m_ref{ 1 };
        IUnknown* m_site = nullptr;
        HWND m_hwndParent = nullptr;
        HWND m_hwnd = nullptr;
        HWND m_hwndCombo = nullptr;
        HWND m_hwndEdit = nullptr;
        HWND m_hwndGo = nullptr;
        WNDPROC m_origEditProc = nullptr;
        UINT m_dpi = 96;

        static LRESULT CALLBACK BandEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            auto* self = reinterpret_cast<XPAddressBarDeskBand*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (self && msg == WM_KEYDOWN && wParam == VK_RETURN)
            {
                bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                ExecuteComboInput(g_bar, self->m_hwnd, self->m_hwndCombo, elevate);
                return 0;
            }
            if (msg == WM_CHAR && wParam == VK_RETURN) return 0;
            return (self && self->m_origEditProc)
                ? CallWindowProcW(self->m_origEditProc, hwnd, msg, wParam, lParam)
                : DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        static LRESULT CALLBACK BandWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            auto* self = reinterpret_cast<XPAddressBarDeskBand*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            switch (msg)
            {
            case WM_NCCREATE:
            {
                auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
                return TRUE;
            }
            case WM_CREATE:
                if (self)
                {
                    self->m_hwnd = hwnd;
                    self->m_dpi = GetDpiForWindow(hwnd);
                    if (self->m_dpi == 0) self->m_dpi = 96;
                    self->m_hwndCombo = CreateWindowExW(0, WC_COMBOBOXW, L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                        0, 0, 120, 200, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdCombo)), GetModuleHandleW(nullptr), nullptr);
                    COMBOBOXINFO cbi = { sizeof(cbi) };
                    if (self->m_hwndCombo && GetComboBoxInfo(self->m_hwndCombo, &cbi) && cbi.hwndItem)
                    {
                        self->m_hwndEdit = cbi.hwndItem;
                        SetWindowLongPtrW(self->m_hwndEdit, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
                        self->m_origEditProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(self->m_hwndEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(BandEditProc)));
                        SHAutoComplete(self->m_hwndEdit, SHACF_DEFAULT | SHACF_URLALL | SHACF_FILESYSTEM);
                    }
                    self->m_hwndGo = CreateWindowExW(0, WC_BUTTONW, L"Go", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 44, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlIdGoBtn)), GetModuleHandleW(nullptr), nullptr);
                    if (g_bar.hFont)
                    {
                        SendMessageW(self->m_hwndCombo, WM_SETFONT, reinterpret_cast<WPARAM>(g_bar.hFont), TRUE);
                        SendMessageW(self->m_hwndGo, WM_SETFONT, reinterpret_cast<WPARAM>(g_bar.hFont), TRUE);
                    }
                    RefreshComboBox(self->m_hwndCombo, g_bar.history);
                    LayoutBarChildren(hwnd, self->m_hwndCombo, self->m_hwndGo, self->m_dpi);
                }
                return 0;
            case WM_COMMAND:
                if (self && LOWORD(wParam) == kCtrlIdGoBtn && HIWORD(wParam) == BN_CLICKED)
                {
                    bool elevate = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) && ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                    ExecuteComboInput(g_bar, hwnd, self->m_hwndCombo, elevate);
                    return 0;
                }
                break;
            case WM_DRAWITEM:
            {
                const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (self && dis && dis->CtlID == kCtrlIdGoBtn)
                {
                    DrawXpGoButton(dis, g_bar, self->m_dpi);
                    return TRUE;
                }
                break;
            }
            case WM_SIZE:
                if (self) LayoutBarChildren(hwnd, self->m_hwndCombo, self->m_hwndGo, self->m_dpi);
                return 0;
            case WM_PAINT:
            {
                PAINTSTRUCT ps = {};
                HDC hdc = BeginPaint(hwnd, &ps);
                PaintBarBackground(hwnd, hdc, g_bar, self ? self->m_dpi : 96, false);
                EndPaint(hwnd, &ps);
                return 0;
            }
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

    public:
        ~XPAddressBarDeskBand()
        {
            if (m_site) m_site->Release();
            if (m_hwnd && IsWindow(m_hwnd)) DestroyWindow(m_hwnd);
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv) return E_POINTER;
            if (riid == IID_IUnknown || riid == IID_IOleWindow || riid == IID_IDockingWindow || riid == IID_IDeskBand)
            {
                *ppv = static_cast<IDeskBand*>(this);
                AddRef();
                return S_OK;
            }
            if (riid == IID_IObjectWithSite)
            {
                *ppv = static_cast<IObjectWithSite*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            ULONG r = --m_ref;
            if (r == 0) delete this;
            return r;
        }

        // IOleWindow
        HRESULT STDMETHODCALLTYPE GetWindow(HWND* phwnd) override
        {
            if (!phwnd) return E_POINTER;
            *phwnd = m_hwnd;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }

        // IDockingWindow
        HRESULT STDMETHODCALLTYPE ShowDW(BOOL fShow) override
        {
            if (m_hwnd) ShowWindow(m_hwnd, fShow ? SW_SHOW : SW_HIDE);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE CloseDW(DWORD) override
        {
            if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE ResizeBorderDW(LPCRECT, IUnknown*, BOOL) override { return E_NOTIMPL; }

        // IDeskBand
        HRESULT STDMETHODCALLTYPE GetBandInfo(DWORD, DWORD, DESKBANDINFO* pdbi) override
        {
            if (!pdbi) return E_INVALIDARG;
            if (pdbi->dwMask & DBIM_MINSIZE)   { pdbi->ptMinSize.x = ScaleDip(200, m_dpi); pdbi->ptMinSize.y = ScaleDip(24, m_dpi); }
            if (pdbi->dwMask & DBIM_MAXSIZE)   { pdbi->ptMaxSize.x = -1; pdbi->ptMaxSize.y = -1; }
            if (pdbi->dwMask & DBIM_INTEGRAL)  { pdbi->ptIntegral.x = 1; pdbi->ptIntegral.y = 1; }
            if (pdbi->dwMask & DBIM_ACTUAL)    { pdbi->ptActual.x = ScaleDip(g_bar.barWidthDip, m_dpi); pdbi->ptActual.y = ScaleDip(28, m_dpi); }
            if (pdbi->dwMask & DBIM_TITLE)     { wcscpy_s(pdbi->wszTitle, L"XP Address"); }
            if (pdbi->dwMask & DBIM_MODEFLAGS) { pdbi->dwModeFlags = DBIMF_NORMAL | DBIMF_VARIABLEHEIGHT; }
            return S_OK;
        }

        // IObjectWithSite
        HRESULT STDMETHODCALLTYPE SetSite(IUnknown* pUnkSite) override
        {
            if (m_site) { m_site->Release(); m_site = nullptr; }
            if (!pUnkSite) return S_OK;

            m_site = pUnkSite;
            m_site->AddRef();

            IOleWindow* oleWnd = nullptr;
            if (SUCCEEDED(pUnkSite->QueryInterface(IID_IOleWindow, reinterpret_cast<void**>(&oleWnd))) && oleWnd)
            {
                oleWnd->GetWindow(&m_hwndParent);
                oleWnd->Release();
            }

            if (m_hwndParent && !m_hwnd)
            {
                WNDCLASSEXW wc = { sizeof(wc) };
                wc.style = CS_HREDRAW | CS_VREDRAW;
                wc.lpfnWndProc = BandWndProc;
                wc.hInstance = GetModuleHandleW(nullptr);
                wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                wc.lpszClassName = kDeskBandClassName;
                RegisterClassExW(&wc);

                m_hwnd = CreateWindowExW(
                    0, kDeskBandClassName, L"XP Address",
                    WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                    0, 0, 260, 28,
                    m_hwndParent, nullptr, GetModuleHandleW(nullptr), this
                );
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** ppvSite) override
        {
            if (!ppvSite) return E_POINTER;
            *ppvSite = nullptr;
            return m_site ? m_site->QueryInterface(riid, ppvSite) : E_FAIL;
        }
    };

    class XPAddressBarDeskBandFactory final : public IClassFactory
    {
        std::atomic<ULONG> m_ref{ 1 };
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv) return E_POINTER;
            if (riid == IID_IUnknown || riid == IID_IClassFactory)
            {
                *ppv = static_cast<IClassFactory*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            ULONG r = --m_ref;
            if (r == 0) delete this;
            return r;
        }
        HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObject) override
        {
            if (pUnkOuter) return CLASS_E_NOAGGREGATION;
            auto* band = new XPAddressBarDeskBand();
            HRESULT hr = band->QueryInterface(riid, ppvObject);
            band->Release();
            return hr;
        }
        HRESULT STDMETHODCALLTYPE LockServer(BOOL) override { return S_OK; }
    };

    DWORD WINAPI XPAddressBarThreadProc(LPVOID)
    {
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

        WNDCLASSEXW wcm = { sizeof(wcm) };
        wcm.style = CS_HREDRAW | CS_VREDRAW;
        wcm.lpfnWndProc = MirrorWndProc;
        wcm.hInstance = GetModuleHandleW(nullptr);
        wcm.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wcm.lpszClassName = kMirrorClassName;
        RegisterClassExW(&wcm);

        HWND hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            kWndClassName,
            L"XP Address Bar",
            WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            0, 0, kDefaultBarWidthDip, kDefaultBarHeightDip,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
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
            CoUninitialize();
        return 0;
    }
}

extern "C" void XPAddressBar_Start(void)
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0)
        return;

    HANDLE hThread = CreateThread(nullptr, 0, XPAddressBarThreadProc, nullptr, 0, nullptr);
    if (hThread) CloseHandle(hThread);
}

extern "C" void XPAddressBar_ReloadSettings(void)
{
    if (g_bar.hwnd && IsWindow(g_bar.hwnd))
        PostMessageW(g_bar.hwnd, kMsgReloadSettings, 0, 0);
}

extern "C" int XPAddressBar_GetDockedReservedWidthPx(void)
{
    return g_bar.dockedReservedPx.load();
}

extern "C" HRESULT XPAddressBarDeskBand_GetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    if (!IsEqualCLSID(rclsid, kClsidXPAddressBarDeskBand))
        return CLASS_E_CLASSNOTAVAILABLE;

    auto* factory = new XPAddressBarDeskBandFactory();
    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

extern "C" BOOL XPAddressBarDeskBand_SetRegistered(BOOL bRegister, HMODULE hMod)
{
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_EPXPAddressBarDeskBand_TEXT;
    if (!bRegister)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, clsidKey.c_str());
        return TRUE;
    }

    wchar_t dllPath[MAX_PATH] = {};
    if (!GetModuleFileNameW(hMod, dllPath, MAX_PATH))
        return FALSE;

    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, clsidKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        const wchar_t* title = L"XP Address Bar (ExplorerPatcher)";
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(title), static_cast<DWORD>((wcslen(title) + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }

    std::wstring inproc = clsidKey + L"\\InprocServer32";
    if (RegCreateKeyExW(HKEY_CURRENT_USER, inproc.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(dllPath), static_cast<DWORD>((wcslen(dllPath) + 1) * sizeof(wchar_t)));
        const wchar_t* model = L"Apartment";
        RegSetValueExW(hKey, L"ThreadingModel", 0, REG_SZ, reinterpret_cast<const BYTE*>(model), static_cast<DWORD>((wcslen(model) + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }

    std::wstring catKey = clsidKey + L"\\Implemented Categories\\" + kCatIdDeskBand;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, catKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        RegCloseKey(hKey);
    }
    return TRUE;
}

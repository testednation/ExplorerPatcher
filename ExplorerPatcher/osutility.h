#ifndef _H_OSUTILITY_H_
#define _H_OSUTILITY_H_
#include <Windows.h>
#include <dwmapi.h>
#include <valinet/utility/osversion.h>

// This allows compiling with older Windows SDKs as well
#ifndef NTDDI_WIN10_CO
#define DWMWA_USE_HOSTBACKDROPBRUSH 17            // [set] BOOL, Allows the use of host backdrop brushes for the window.
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20          // [set] BOOL, Allows a window to either use the accent color, or dark, according to the user Color Mode preferences.
#define DWMWA_WINDOW_CORNER_PREFERENCE 33         // [set] WINDOW_CORNER_PREFERENCE, Controls the policy that rounds top-level window corners
#define DWMWA_BORDER_COLOR 34                     // [set] COLORREF, The color of the thin border around a top-level window
#define DWMWA_CAPTION_COLOR 35                    // [set] COLORREF, The color of the caption
#define DWMWA_TEXT_COLOR 36                       // [set] COLORREF, The color of the caption text
#define DWMWA_VISIBLE_FRAME_BORDER_THICKNESS 37   // [get] UINT, width of the visible border around a thick frame window
#define DWMWCP_DEFAULT 0
#define DWMWCP_DONOTROUND 1
#define DWMWCP_ROUND 2
#define DWMWCP_ROUNDSMALL 3
#endif
#define DWMWA_MICA_EFFFECT 1029

#ifdef __cplusplus
extern "C" {
#endif

extern RTL_OSVERSIONINFOW global_rovi;
extern DWORD32 global_ubr;

inline void InitializeGlobalVersionAndUBR()
{
    if (!global_rovi.dwMajorVersion) global_ubr = VnGetOSVersionAndUBR(&global_rovi);
}

inline BOOL IsWindows11()
{
    InitializeGlobalVersionAndUBR();
    if (global_rovi.dwBuildNumber >= 21996) return TRUE;
    return FALSE;
}

inline BOOL IsDwmExtendFrameIntoClientAreaBrokenInThisBuild()
{
    if (!IsWindows11())
    {
        return FALSE;
    }
    if ((global_rovi.dwBuildNumber >= 21996 && global_rovi.dwBuildNumber < 22000) || (global_rovi.dwBuildNumber == 22000 && (global_ubr >= 1 && global_ubr <= 51)))
    {
        return TRUE;
    }
    return FALSE;
}

inline HRESULT SetMicaMaterialForThisWindow(HWND hWnd, BOOL bApply)
{
    if (!IsWindows11() || IsDwmExtendFrameIntoClientAreaBrokenInThisBuild()) return S_FALSE;
    DWORD dwAttribute = (global_rovi.dwBuildNumber >= 22523) ? 38 : DWMWA_MICA_EFFFECT;
    DWORD dwProp = (bApply ? ((global_rovi.dwBuildNumber >= 22523) ? 2 : 1) : 0);
    return DwmSetWindowAttribute(hWnd, dwAttribute, &dwProp, sizeof(DWORD));
}

inline BOOL IsWindows11Version22H2OrHigher()
{
    InitializeGlobalVersionAndUBR();
    return global_rovi.dwBuildNumber >= 22621;
}

inline BOOL IsWindows11Version23H2OrHigher()
{
    InitializeGlobalVersionAndUBR();
    return global_rovi.dwBuildNumber >= 22631;
}

inline BOOL IsWindows11BuildHigherThan25158()
{
    InitializeGlobalVersionAndUBR();
    return global_rovi.dwBuildNumber > 25158;
}

inline BOOL IsWindows11Build25346OrHigher()
{
    InitializeGlobalVersionAndUBR();
    return global_rovi.dwBuildNumber >= 25346;
}

inline BOOL IsWindows11Version22H2Build1413OrHigher()
{
    InitializeGlobalVersionAndUBR();
    if (global_rovi.dwBuildNumber > 22621) return TRUE;
    return global_rovi.dwBuildNumber == 22621 && global_ubr >= 1413;
}

inline BOOL IsWindows11Version22H2Build2134OrHigher()
{
    InitializeGlobalVersionAndUBR();
    if (global_rovi.dwBuildNumber > 22621) return TRUE;
    return global_rovi.dwBuildNumber == 22621 && global_ubr >= 2134;
}

static inline BOOL IsWindowsServer()
{
    static int s_isWindowsServer = 0; // 0 = uninitialized, 1 = TRUE, 2 = FALSE
    if (s_isWindowsServer == 0)
    {
        s_isWindowsServer = 2;
        HMODULE hMod = GetModuleHandleW(L"ntdll.dll");
        if (hMod != NULL)
        {
            typedef NTSTATUS(WINAPI* RtlGetVersionExPtr)(PRTL_OSVERSIONINFOEXW);
            RtlGetVersionExPtr fxPtr = (RtlGetVersionExPtr)GetProcAddress(hMod, "RtlGetVersion");
            if (fxPtr != NULL)
            {
                RTL_OSVERSIONINFOEXW roviEx;
                ZeroMemory(&roviEx, sizeof(roviEx));
                roviEx.dwOSVersionInfoSize = sizeof(roviEx);
                if (STATUS_SUCCESS == fxPtr(&roviEx))
                {
                    s_isWindowsServer = (roviEx.wProductType != VER_NT_WORKSTATION) ? 1 : 2;
                }
            }
        }
    }
    return s_isWindowsServer == 1;
}

static inline BOOL IsWindowsServer2022()
{
    InitializeGlobalVersionAndUBR();
    return IsWindowsServer() && global_rovi.dwBuildNumber == 20348;
}

static inline BOOL IsWindowsServer2025()
{
    InitializeGlobalVersionAndUBR();
    return IsWindowsServer() && global_rovi.dwBuildNumber == 26100;
}

static inline BOOL IsWindowsServer2028OrHigher()
{
    InitializeGlobalVersionAndUBR();
    return IsWindowsServer() && global_rovi.dwBuildNumber >= 29500;
}

static inline BOOL IsWindowsServer2028Insider()
{
    InitializeGlobalVersionAndUBR();
    if (!IsWindowsServer()) return FALSE;
    DWORD b = global_rovi.dwBuildNumber;
    // Official Windows Server 2028 / vNext LTSC Preview baseline is 29531+ (Public Preview 29706 / 29716+),
    // plus earlier 2025 vNext Server Insider Previews (26360..26599).
    return (b >= 29531) || (b >= 26360 && b <= 26599);
}

static inline BOOL GetWindowsBuildLabEx(WCHAR* pszOut, DWORD cchOut)
{
    if (!pszOut || cchOut == 0) return FALSE;
    pszOut[0] = 0;
    DWORD cb = cchOut * sizeof(WCHAR);
    return RegGetValueW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"BuildLabEx",
        RRF_RT_REG_SZ,
        NULL,
        pszOut,
        &cb
    ) == ERROR_SUCCESS && pszOut[0] != 0;
}

static inline BOOL IsWindowsServerInsiderPreview()
{
    if (!IsWindowsServer()) return FALSE;
    if (IsWindowsServer2028Insider()) return TRUE;
    WCHAR lab[128];
    if (GetWindowsBuildLabEx(lab, ARRAYSIZE(lab)))
    {
        if (wcsstr(lab, L"prerelease") || wcsstr(lab, L"rs_flight") || wcsstr(lab, L"ge_prerelease"))
            return TRUE;
    }
    return FALSE;
}

static inline BOOL IsWindowsServerCore()
{
    if (!IsWindowsServer()) return FALSE;
    // Check Server-Gui-Shell first so Windows Server 2028 Dynamic Desktop GUI is recognized automatically
    DWORD dwGuiShell = 0;
    DWORD cb = sizeof(dwGuiShell);
    if (RegGetValueW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Server\\ServerLevels",
            L"Server-Gui-Shell",
            RRF_RT_REG_DWORD,
            NULL,
            &dwGuiShell,
            &cb) == ERROR_SUCCESS && dwGuiShell == 1)
    {
        return FALSE;
    }
    WCHAR instType[64];
    instType[0] = 0;
    cb = sizeof(instType);
    if (RegGetValueW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
            L"InstallationType",
            RRF_RT_REG_SZ,
            NULL,
            instType,
            &cb) == ERROR_SUCCESS)
    {
        if (_wcsicmp(instType, L"Server Core") == 0 || _wcsicmp(instType, L"Nano Server") == 0)
            return TRUE;
    }
    return FALSE;
}

static inline BOOL IsWow64Available()
{
    WCHAR wszWow[MAX_PATH];
    UINT len = GetSystemWow64DirectoryW(wszWow, ARRAYSIZE(wszWow));
    if (len == 0 || len >= ARRAYSIZE(wszWow) - 16)
        return FALSE;
    wcscat_s(wszWow, ARRAYSIZE(wszWow), L"\\ntdll.dll");
    return GetFileAttributesW(wszWow) != INVALID_FILE_ATTRIBUTES;
}

static inline BOOL GetWindowsServerEditionName(WCHAR* pszOut, DWORD cchOut)
{
    if (!pszOut || cchOut == 0) return FALSE;
    pszOut[0] = 0;
    WCHAR editionId[64];
    editionId[0] = 0;
    DWORD cb = sizeof(editionId);
    if (RegGetValueW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
            L"EditionID",
            RRF_RT_REG_SZ,
            NULL,
            editionId,
            &cb) == ERROR_SUCCESS && editionId[0])
    {
        if (_wcsicmp(editionId, L"ServerAzureDatacenter") == 0 || _wcsicmp(editionId, L"ServerDatacenterACor") == 0)
            wcscpy_s(pszOut, cchOut, L"Datacenter: Azure Edition");
        else if (wcsstr(editionId, L"Datacenter"))
            wcscpy_s(pszOut, cchOut, L"Datacenter");
        else if (wcsstr(editionId, L"Standard"))
            wcscpy_s(pszOut, cchOut, L"Standard");
        else
            wcscpy_s(pszOut, cchOut, editionId);
        return TRUE;
    }
    return FALSE;
}

static inline const WCHAR* GetWindowsVersionDisplayName()
{
    InitializeGlobalVersionAndUBR();
    if (IsWindowsServer())
    {
        DWORD b = global_rovi.dwBuildNumber;
        if (b >= 29531) return L"Windows Server 2028 Insider Preview";
        if (b >= 29500) return L"Windows Server 2028";
        if (b >= 26360 && b <= 26599) return L"Windows Server vNext Insider Preview";
        if (b >= 26000) return L"Windows Server 2025";
        if (b >= 25398) return L"Windows Server 23H2";
        if (b >= 20348) return L"Windows Server 2022";
        if (b >= 17763) return L"Windows Server 2019";
        if (b >= 14393) return L"Windows Server 2016";
        return L"Windows Server";
    }
    return IsWindows11() ? L"Windows 11" : L"Windows 10";
}

#ifdef __cplusplus
}
#endif

#endif

#ifndef _H_BUILDGUARD_H_
#define _H_BUILDGUARD_H_

#include <Windows.h>
#include <stdio.h>
#include "osutility.h"

#ifdef __cplusplus
extern "C" {
#endif

// Verified build ceilings (kept in sync with windows-server-builds.json)
#define EP_BG_SERVER2025_UBR    34034u
#define EP_BG_SERVER2022_UBR    6019u
#define EP_BG_SERVER2019_UBR    9625u
#define EP_BG_SERVER2028_BUILD  29728u
#define EP_BG_WIN11_24H2_UBR    9974u
#define EP_BG_WIN11_25H2_UBR    10066u
#define EP_BG_WIN11_26H2_BUILD  26340u
#define EP_BG_WIN11_26H1_BUILD  28120u

// Returns: 0 = Verified, 1 = Newer untested UBR/build, 2 = Legacy/unsupported build (<15063)
static inline int BuildGuard_Evaluate(WCHAR* pszStatus, size_t cchStatus)
{
    InitializeGlobalVersionAndUBR();
    DWORD b = global_rovi.dwBuildNumber;
    DWORD ubr = global_ubr;
    const WCHAR* name = GetWindowsVersionDisplayName();

    if (b < 15063)
    {
        if (pszStatus && cchStatus > 0)
            swprintf_s(pszStatus, cchStatus, L"Build Guard: Legacy OS (%s %u.%u) - ep_taskbar unavailable", name, b, ubr);
        return 2;
    }

    if (IsWindowsServer())
    {
        if (b == 26100 && ubr > EP_BG_SERVER2025_UBR)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer Server 2025 update (%u.%u > verified 26100.%u) - check Releases", b, ubr, EP_BG_SERVER2025_UBR);
            return 1;
        }
        if (b == 20348 && ubr > EP_BG_SERVER2022_UBR)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer Server 2022 update (%u.%u > verified 20348.%u) - check Releases", b, ubr, EP_BG_SERVER2022_UBR);
            return 1;
        }
        if (b == 17763 && ubr > EP_BG_SERVER2019_UBR)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer Server 2019 update (%u.%u > verified 17763.%u) - check Releases", b, ubr, EP_BG_SERVER2019_UBR);
            return 1;
        }
        if (b > EP_BG_SERVER2028_BUILD)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer Server 2028/vNext build (%u.%u > verified %u) - check Releases", b, ubr, EP_BG_SERVER2028_BUILD);
            return 1;
        }
    }
    else
    {
        if (b == 26100 && ubr > EP_BG_WIN11_24H2_UBR && ubr < 30000)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer 24H2 update (%u.%u > verified 26100.%u) - check Releases", b, ubr, EP_BG_WIN11_24H2_UBR);
            return 1;
        }
        if (b == 26200 && ubr > EP_BG_WIN11_25H2_UBR)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer 25H2 update (%u.%u > verified 26200.%u) - check Releases", b, ubr, EP_BG_WIN11_25H2_UBR);
            return 1;
        }
        if (b > EP_BG_SERVER2028_BUILD)
        {
            if (pszStatus && cchStatus > 0)
                swprintf_s(pszStatus, cchStatus, L"Build Guard: Newer Insider build (%u.%u > verified %u) - check Releases", b, ubr, EP_BG_SERVER2028_BUILD);
            return 1;
        }
    }

    if (pszStatus && cchStatus > 0)
        swprintf_s(pszStatus, cchStatus, L"Build Guard: Verified (%s %u.%u)", name, b, ubr);
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif

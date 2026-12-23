#ifndef _H_XPADDRESSBAR_H_
#define _H_XPADDRESSBAR_H_

#include <Windows.h>

#ifdef __cplusplus
extern "C" {
#endif

// Mode values stored in HKCU\Software\ExplorerPatcher\XPAddressBar
#define XP_ADDRBAR_DISABLED     0
#define XP_ADDRBAR_TASKBAR      1
#define XP_ADDRBAR_FLOATING     2
#define XP_ADDRBAR_HOTKEY_POPUP 3

// Search engine values stored in HKCU\Software\ExplorerPatcher\XPAddressBarSearchEngine
#define XP_ADDRBAR_SEARCH_GOOGLE     0
#define XP_ADDRBAR_SEARCH_DUCKDUCKGO 1
#define XP_ADDRBAR_SEARCH_BING       2
#define XP_ADDRBAR_SEARCH_NONE       3

// Preferred browser values stored in HKCU\Software\ExplorerPatcher\XPAddressBarBrowser
#define XP_ADDRBAR_BROWSER_DEFAULT  0
#define XP_ADDRBAR_BROWSER_EDGE     1
#define XP_ADDRBAR_BROWSER_CHROME   2
#define XP_ADDRBAR_BROWSER_FIREFOX  3
#define XP_ADDRBAR_BROWSER_BRAVE    4
#define XP_ADDRBAR_BROWSER_INLINE   5

// {E9A3F4B2-7C81-4D5A-9B12-6F0E8D4C2A19}
#define CLSID_EPXPAddressBarDeskBand_TEXT L"{E9A3F4B2-7C81-4D5A-9B12-6F0E8D4C2A19}"

void XPAddressBar_Start(void);
void XPAddressBar_ReloadSettings(void);
int  XPAddressBar_GetDockedReservedWidthPx(void);
HRESULT XPAddressBarDeskBand_GetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
BOOL XPAddressBarDeskBand_SetRegistered(BOOL bRegister, HMODULE hMod);

#ifdef __cplusplus
}
#endif

#endif

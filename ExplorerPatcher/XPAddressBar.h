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

void XPAddressBar_Start(void);
void XPAddressBar_ReloadSettings(void);

#ifdef __cplusplus
}
#endif

#endif

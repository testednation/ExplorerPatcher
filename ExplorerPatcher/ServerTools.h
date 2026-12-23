#ifndef _H_SERVERTOOLS_H_
#define _H_SERVERTOOLS_H_

#include <Windows.h>

#ifdef __cplusplus
extern "C" {
#endif

// ServerStatusBadge registry values:
//   0 = Disabled
//   1 = Auto (enabled on Windows Server SKUs)
//   2 = Always Show (Server & Desktop)
#define EP_SERVER_BADGE_DISABLED 0
#define EP_SERVER_BADGE_AUTO     1
#define EP_SERVER_BADGE_ALWAYS   2

void ServerTools_Start(void);
void ServerTools_ReloadSettings(void);
BOOL ServerTools_IsRdpLowBandwidthActive(void);
void ServerTools_ShowAdminMenu(HWND hwndOwner, POINT ptScreen);
void ServerTools_ExportDiagnosticsBundle(HWND hwndOwner);
void ServerTools_SetupClassicQuickLaunch(HWND hwndOwner);

#ifdef __cplusplus
}
#endif

#endif

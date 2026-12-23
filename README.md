# ExplorerPatcher (Windows Server & XP Address Bar Edition)

This fork of [valinet/ExplorerPatcher](https://github.com/valinet/ExplorerPatcher) enhances the working environment on Windows 10, Windows 11, and **Windows Server** (2019, 2022, 2025, and 2028/vNext), adds a **Windows XP-style global Address Bar v2** with inline WebView2 quick browsing and bang shortcuts anywhere in Windows, includes **Windows Server administrator & enterprise GPO tools**, and automatically tracks changing Windows Server builds.

## Highlights

### 1. Windows XP-Style Global Address Bar v2 (Browser Available Anywhere in Windows)
- Restores the classic Windows XP **Address** toolbar (`Address` label, grip handle, autocomplete dropdown history, and green-arrow **Go** button) right on the taskbar or floating anywhere on screen.
- Works on both the **Windows 10 (ExplorerPatcher)** taskbar and the **Windows 11** taskbar, with optional **multi-monitor mirroring** (`XPAddressBarMultiMonitor`), **live left-edge width resizing**, and optional **native COM `IDeskBand` registration** (`XPAddressBarDeskBand`).
- Press **`Win+Alt+A`** (automatic fallback: `Ctrl+Alt+A`) from any window anywhere in Windows to immediately focus or summon the Address Bar.
- **Embedded WebView2 Inline Quick-Browser Drawer:** Open pages in a quick popup browser drawer right above the taskbar (`inline:<url>` prefix or set target browser to **Inline WebView2 Quick Browser Drawer**), complete with Back, Forward, Reload, and Open-in-Browser controls.
- **Browser Picker & Prefix Routing:** Choose a default browser (`System Default`, `Microsoft Edge`, `Google Chrome`, `Mozilla Firefox`, `Brave`, or `Inline WebView2`) and override per query using `edge:`, `chrome:`, `ff:`, `brave:`, or `inline:`.
- **Built-in & Custom `!bangs`:**
  - `!gh <query>` (GitHub search), `!ms <query>` (Microsoft Learn), `!kb <KB/query>` (Microsoft Support / KB), `!yt <query>` (YouTube)
  - `!rdp <host>` (Remote Desktop `mstsc /v:<host>`), `!ssh <host>` (Windows Terminal / `ssh`), `!ping <host>` (`ping -t`)
  - Add your own bangs as `REG_SZ` entries (using `%s` for the query) under `HKCU\Software\ExplorerPatcher\XPAddressBarBangs`.
- **Smart Navigation & Elevated Run:**
  - Web URLs, bare domains (`github.com`, `localhost:3000`, `192.168.1.1`), web searches (Google, DuckDuckGo, Bing, or Direct Open Only), local paths (`C:\Windows`, `%USERPROFILE%`, `\\server\share`), and commands (`notepad`, `cmd`, `powershell`, `wt`, `ms-settings:...`).
  - Press **`Ctrl+Shift+Enter`** to run any command or path elevated (**Run as Administrator** / `runas`).
- Built-in Windows Shell **`SHAutoComplete`**, persistent MRU history (`HKCU\Software\ExplorerPatcher\XPAddressBarHistory`), automatic Dark/Light theme matching, and a right-click context menu.

### 2. Windows Server Admin Tools, Insider 2028 & Enterprise Deployment
- **Latest Windows Server & Server Insider 2028 Support:**
  - Full support for **Windows Server 2028 Insider Preview / vNext LTSC** (`29531`–`29716+` across Standard, Datacenter, and Datacenter: Azure Edition), **Windows Server 2025** (`26100.34034`), **Windows Server 2022** (`20348.6019`), and **Windows Server 2019** (`17763.9625`).
  - Pure-NTDLL Windows Server & Insider edition detection, **Server Core / Dynamic Desktop** guard in setup (`/force` and `/extract` supported), and **optional WOW64 Feature-on-Demand** safety (automatically skips 32-bit `ExplorerPatcher.IA-32.dll` / `WOW6432Node` registration on Server 2028 hosts without WOW64).
- **Taskbar Server Status Badge & `Win+Alt+S` Admin / RDP Quick-Launch Menu:**
  - Compact live taskbar badge (`HOSTNAME | IPv4 | CPU% RAM% | Build`, with `[2028]` tag on Server 2028 Insider Preview and `[RDP]` tag over Remote Desktop), auto-enabled on Windows Server (or enable on desktop Windows via `ServerStatusBadge`).
  - Click the badge or press **`Win+Alt+S`** to launch Server Manager, Services, Event Viewer, Task Manager, Computer Management, Hyper-V Manager, Admin Terminal, **PowerShell 7 inbox (`pwsh.exe`)**, **WSLc Linux Containers**, **Entra ID / Work or School**, and your recent Remote Desktop (`mstsc`) hosts.
- **RDP Low-Bandwidth Mode (`ServerRdpLowBandwidth`):** Automatically detects Remote Desktop sessions (`SM_REMOTESESSION`) and disables taskbar blur/acrylic effects to save bandwidth and improve responsiveness.
- **Group Policy (ADMX/ADML) & Unattended Profile Deployment:**
  - Ready-to-deploy GPO templates in [`gpo/ExplorerPatcher.admx`](gpo/ExplorerPatcher.admx) and [`gpo/en-US/ExplorerPatcher.adml`](gpo/en-US/ExplorerPatcher.adml) plus profiles [`gpo/profiles/windows-server-default.reg`](gpo/profiles/windows-server-default.reg) and [`gpo/profiles/windows-server-2028-insider.reg`](gpo/profiles/windows-server-2028-insider.reg) (packaged as `ep_gpo_templates_<ver>.zip`).
  - Deploy silently with a preconfigured profile: `ep_64_<ver>.exe /profile windows-server-2028-insider.reg`.

### 3. Changing-Build Safety & Automation
- **Automated Build Tracker:** Live tracking of Windows Server LTSC releases, Hotpatch builds, official **Microsoft Tech Community Windows Server 2028 Insider Preview** flights, Flight Hub `29xxx` previews, GitHub runner images, and upstream `valinet/ExplorerPatcher` / `ep_taskbar` updates in [`WINDOWS_SERVER_BUILDS.md`](WINDOWS_SERVER_BUILDS.md) and [`windows-server-builds.json`](windows-server-builds.json) (updated daily via [`.github/workflows/track-windows-server-builds.yml`](.github/workflows/track-windows-server-builds.yml)).
- **Build Guard:** Verifies the running Windows Server / Server 2028 Insider / client OS build against verified build ceilings (`ExplorerPatcher/BuildGuard.h`) and shows live compatibility status in Properties → About and startup logs.
- **One-Click Diagnostics Bundle:** Open **Properties → Settings and Uninstall → Export diagnostics bundle to Desktop** (or run `rundll32.exe ExplorerPatcher.amd64.dll,ZZExportDiagnostics`) to export a `.zip` (using PowerShell 7 `pwsh.exe` or PowerShell 5.1) with OS/build info, Server edition, BuildLabEx, WOW64/PowerShell 7 status, Build Guard status, registry settings, and module versions.
- **Automated Upstream Sync:** Daily workflow [`.github/workflows/upstream-sync.yml`](.github/workflows/upstream-sync.yml) checks `valinet/ExplorerPatcher` and opens a draft PR (or conflict report) whenever new upstream commits land.

### 4. Classic XP / Win7 Shell Additions
- **Classic XP Quick Launch Setup:** One-click **Setup Classic XP Quick Launch toolbar folder** in **Properties → Taskbar** creates `%APPDATA%\Microsoft\Internet Explorer\Quick Launch` populated with `Show Desktop.scf` and default shortcuts.
- **Classic XP File Explorer `Backspace` → Up (`XPBackspaceGoesUp`):** Enabled in **Properties → File Explorer**, pressing `Backspace` while browsing a folder navigates up one parent directory (`Alt+Up`) instead of Back.

## How to Install

1. Download the latest versioned release binaries from the [Releases page](https://github.com/testednation/ExplorerPatcher/releases/latest):
   * **Installers:** `ep_64_<version>.exe` (64-bit x64) or `ep_arm64_<version>.exe` (64-bit ARM64).
   * **Portable Binaries:** `ep_64_<version>.zip` (x64 + IA-32 DLLs/EXEs), `ep_arm64_<version>.zip` (ARM64 + IA-32 DLLs/EXEs), and `ep_32_<version>.zip` (standalone 32-bit `ExplorerPatcher.IA-32.dll` WOW64 companion binary).
   * **Enterprise GPO Templates & Profiles:** `ep_gpo_templates_<version>.zip` (`ExplorerPatcher.admx`, `en-US/ExplorerPatcher.adml`, `profiles/windows-server-default.reg`, `profiles/windows-server-2028-insider.reg`).
   * **Symbols & Checksums:** `ep_symbols_<version>.zip` and `SHA256SUMS.txt`.
2. Run `ep_64_<version>.exe` (or `ep_64_<version>.exe /profile path\to\profile.reg` for enterprise deployment). It will prompt for elevation, briefly restart `explorer.exe`, and install ExplorerPatcher.
3. Right-click the taskbar and choose **Properties**:
   * **Taskbar**: Configure Taskbar style, **XP Address Bar** (mode, target browser / WebView2 drawer, search engine, Always on Top, multi-monitor mirroring, COM DeskBand), **Windows Server status badge**, **RDP low-bandwidth mode**, and **Classic XP Quick Launch setup**.
   * **File Explorer**: Toggle **Classic XP Backspace key navigates Up one folder level** alongside File Explorer styling options.
   * **Settings and Uninstall / About**: Export a Diagnostics Bundle to Desktop and view live **Build Guard** status.

> **Tip:** Right-click the XP Address Bar at any time to switch modes, pick a browser (including the inline WebView2 drawer), change search engines, or clear history. Drag its left edge to resize its docked width.

**Note:** Some features may be unavailable on some Windows versions.

## Versioning

Releases follow ExplorerPatcher's 4-part version format aligned to the latest tracked Windows Server build:

```text
<OSMajorBuild>.<UBR>.<EPMajor>.<EPMinor>
```

For example, **`26100.34034.72.3`** targets Windows Server 2025 build `26100.34034` (`KB5143580`) and Windows Server 2028 Insider Preview (`29716+`), ExplorerPatcher fork release series `72.3`.

## Uninstalling

* Right-click the taskbar, click **Properties** (or search for **ExplorerPatcher**), and open the **Settings and Uninstall** section, or
* Use **Programs and Features** in Control Panel or **Apps & features** in Settings, or
* Run `ep_64_<version>.exe /uninstall`, or
* Rename the setup executable to `ep_uninstall.exe` and run it.

## Updating

* **Built-in updater:** Go to **Properties → Updates** to check for and install releases directly from this repository (automatically resolves versioned `ep_64_<version>.exe` / `ep_arm64_<version>.exe` releases via the GitHub Releases API).
* **Manual update:** Download the latest `ep_64_<version>.exe` (x64) or `ep_arm64_<version>.exe` (ARM64) from the [Latest Release](https://github.com/testednation/ExplorerPatcher/releases/latest) and run it.

## Credits & Upstream

Based on [valinet/ExplorerPatcher](https://github.com/valinet/ExplorerPatcher) by Valentin-Gabriel Radu and Amrsatrio, licensed under GPLv2.
For general ExplorerPatcher documentation and upstream sponsorship:
* [Upstream Wiki](https://github.com/valinet/ExplorerPatcher/wiki)
* [Sponsor Upstream Development](https://github.com/valinet/ExplorerPatcher?sponsor)

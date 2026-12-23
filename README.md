# ExplorerPatcher (Windows Server & XP Address Bar Edition)

This fork of [valinet/ExplorerPatcher](https://github.com/valinet/ExplorerPatcher) enhances the working environment on Windows 10, Windows 11, and **Windows Server** (2019, 2022, 2025, and 2028/vNext), adds a **Windows XP-style global Address Bar** with direct web browser access from anywhere in Windows, and automatically tracks changing Windows Server builds.

## Highlights

- **Windows XP-Style Global Address Bar (Browser Available Anywhere in Windows)**
  - Restores the classic Windows XP **Address** toolbar (`Address` label, grip handle, autocomplete dropdown history, and green-arrow **Go** button) right on the taskbar or floating anywhere on screen.
  - Works on both the **Windows 10 (ExplorerPatcher)** taskbar and the **Windows 11** taskbar.
  - Press **`Win+Alt+A`** (automatic fallback: `Ctrl+Alt+A`) from any window anywhere in Windows to immediately focus or summon the Address Bar.
  - Smart navigation:
    - **Web URLs & Bare Domains** (`https://...`, `github.com`, `localhost:3000`, `192.168.1.1`) open directly in your default web browser.
    - **Web Searches** (any query text) open in your default browser using your chosen search engine (Google, DuckDuckGo, Bing, or Direct Open Only).
    - **Local Paths & UNC Shares** (`C:\Windows`, `%USERPROFILE%`, `\\server\share`) open in File Explorer.
    - **Commands & URIs** (`notepad`, `cmd`, `powershell`, `wt`, `ms-settings:...`, `shell:...`) execute directly.
  - Built-in Windows Shell **`SHAutoComplete`** for URLs and filesystem paths, persistent MRU history (`HKCU\Software\ExplorerPatcher\XPAddressBarHistory`), automatic Dark/Light theme matching, and a right-click context menu.
- **Latest Windows Server Support**
  - Updated for **Windows Server 2025** (`26100.34034`), **Windows Server 2028 / vNext** (`29xxx`), **Windows Server 2022** (`20348.6019`), and **Windows Server 2019** (`17763.9625`).
  - Accurate Windows Server OS detection and edition naming in startup logs and Properties → About (`Windows Server 2028`, `Windows Server 2025`, `Windows Server 23H2`, `Windows Server 2022`, `Windows Server 2019`, `Windows Server 2016`).
  - Built in CI on the latest non-deprecated `windows-2025` runner image (`10.0.26100.34034`).
- **Automated Changing-Build Tracking**
  - See [`WINDOWS_SERVER_BUILDS.md`](WINDOWS_SERVER_BUILDS.md) and [`windows-server-builds.json`](windows-server-builds.json) for the live matrix of Windows Server releases, Hotpatch builds, Flight Hub `29xxx` previews, GitHub runner images, upstream ExplorerPatcher / `ep_taskbar` releases, and chronological change history.
  - Automatically updated daily via [`.github/workflows/track-windows-server-builds.yml`](.github/workflows/track-windows-server-builds.yml) and [`scripts/track_windows_server_builds.py`](scripts/track_windows_server_builds.py).

## How to Install

1. Download the latest setup program or standalone binary archive from the [Releases page](https://github.com/testednation/ExplorerPatcher/releases/latest):
   * **Installers:** `ep_setup.exe` (x64) or `ep_setup_arm64.exe` (ARM64).
   * **Portable Binaries:** `ep_binaries_x64.zip` (x64 + IA-32 DLLs/EXEs) or `ep_binaries_arm64.zip` (ARM64 + IA-32 DLLs/EXEs), plus `ep_symbols_<version>.zip` and `SHA256SUMS.txt`.
2. Run the installer. It will prompt for elevation, briefly restart `explorer.exe`, and install ExplorerPatcher.
3. Right-click the taskbar and choose **Properties**:
   * **Taskbar**: Configure Taskbar style and **XP Address Bar** (`Docked on Taskbar`, `Floating Bar`, `Hotkey Popup Only (Win+Alt+A)`, or `Disabled`), plus default browser search engine and Always on Top.
   * **Start menu**: Change the Start menu style to Windows 10 if desired.
   * **Window switcher**: Change the Alt+Tab switcher style if desired.

> **Tip:** Right-click the XP Address Bar itself at any time to switch between Taskbar Docked, Floating (drag by the left grip or `"Address"` label), and Hotkey Popup modes, change the default browser search engine, or clear history.

**Note:** Some features may be unavailable on some Windows versions.

## Versioning

Releases follow ExplorerPatcher's 4-part version format aligned to the latest tracked Windows Server build:

```text
<OSMajorBuild>.<UBR>.<EPMajor>.<EPMinor>
```

For example, **`26100.34034.72.1`** targets Windows Server 2025 build `26100.34034` (`KB5143580`), ExplorerPatcher fork release series `72.1`.

## Uninstalling

* Right-click the taskbar, click **Properties** (or search for **ExplorerPatcher**), and open the **Uninstall** section, or
* Use **Programs and Features** in Control Panel or **Apps & features** in Settings, or
* Run `ep_setup.exe /uninstall`, or
* Rename `ep_setup.exe` to `ep_uninstall.exe` and run it.

## Updating

* **Built-in updater:** Go to **Properties → Updates** to check for and install releases directly from this repository.
* **Manual update:** Download the latest [x64 installer (`ep_setup.exe`)](https://github.com/testednation/ExplorerPatcher/releases/latest/download/ep_setup.exe) or [ARM64 installer (`ep_setup_arm64.exe`)](https://github.com/testednation/ExplorerPatcher/releases/latest/download/ep_setup_arm64.exe) and run it.

## Credits & Upstream

Based on [valinet/ExplorerPatcher](https://github.com/valinet/ExplorerPatcher) by Valentin-Gabriel Radu and Amrsatrio, licensed under GPLv2.
For general ExplorerPatcher documentation and upstream sponsorship:
* [Upstream Wiki](https://github.com/valinet/ExplorerPatcher/wiki)
* [Sponsor Upstream Development](https://github.com/valinet/ExplorerPatcher?sponsor)

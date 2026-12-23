# Windows Server & Build Compatibility Tracker

Automatically maintained by [`scripts/track_windows_server_builds.py`](scripts/track_windows_server_builds.py) and [`.github/workflows/track-windows-server-builds.yml`](.github/workflows/track-windows-server-builds.yml).

- **Last Checked (UTC):** `2026-12-23T21:03:02Z`
- **Last Build Change (UTC):** `2026-12-23T21:03:02Z`
- **Upstream ExplorerPatcher Release:** `26100.9711.71.3` (HEAD `7f9e2b600e87`)
- **Latest `ep_taskbar` Release:** `v1.0.5.0`

## Windows Server Releases (Official Microsoft Learn)

| Edition | Latest Build | KB | Update Type | Release Date | Hotpatch Latest | `ep_taskbar` DLL | Extended Support End |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Windows Server 2025 | `26100.34034` | KB5143580 | 2026-12 OOB | 2026-12-10 | `26100.33917` (KB5134633) | `ep_taskbar.ge.dll` | 2034-11-14 |
| Windows Server 2022 | `20348.6019` | KB5143584 | 2026-12 OOB | 2026-12-10 | `20348.6016` (KB5133464) | `ep_taskbar.fe.dll` | 2031-10-14 |
| Windows Server 2019 (version 1809) | `17763.9625` | KB5143582 | 2026-12 OOB | 2026-12-10 | — | `ep_taskbar.rs2.dll` | 2029-01-09 |
| Windows Server 2016 (version 1607) | `14393.9784` | KB5143581 | 2026-12 OOB | 2026-12-10 | — | `unsupported (<15063)` | 2027-01-12 |

## Windows Server 2028 Insider Preview (vNext LTSC)

- **Latest Insider Build:** `29716` (2026-12-07) — [Announcing Windows Server 2028/vNext Preview Build 29716](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-2028-vnext-preview-build-29716/m-p/4580034#M4489)
- **Minimum Clean-Install Baseline:** `29531` (upgrades from older `26525` previews are unsupported by Microsoft)
- **`ep_taskbar` DLL:** `ep_taskbar.ge.dll`
- **Editions:** Standard (Desktop Experience / Server Core), Datacenter (Desktop Experience / Server Core), Datacenter: Azure Edition (VM evaluation)

| Build | Release Date | Announcement | `ep_taskbar` DLL |
| --- | --- | --- | --- |
| `29716` | 2026-12-07 | [Announcing Windows Server 2028/vNext Preview Build 29716](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-2028-vnext-preview-build-29716/m-p/4580034#M4489) | `ep_taskbar.ge.dll` |
| `29706` | 2026-11-17 | [Announcing Windows Server vNext Preview Build 29706](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-vnext-preview-build-29706/m-p/4574165#M4469) | `ep_taskbar.ge.dll` |
| `29683` | 2026-10-12 | [Announcing Windows Server vNext Preview Build 29683](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-vnext-preview-build-29683/m-p/4563923#M4461) | `ep_taskbar.ge.dll` |
| `29667` | 2026-09-22 | [Announcing Windows Server vNext Preview Build 29667](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-vnext-preview-build-29667/m-p/4559072#M4444) | `ep_taskbar.ge.dll` |
| `29659` | 2026-09-09 | [Announcing Windows Server vNext Preview Build 29659](https://techcommunity.microsoft.com/t5/windows-server-insiders/announcing-windows-server-vnext-preview-build-29659/m-p/4554949#M4437) | `ep_taskbar.ge.dll` |

## Windows Insider Preview Branches (Flight Hub)

> Windows Server 2028 Insider Preview shares the `29xxx` Future Platforms platform branch with Windows Insider Experimental flights and uses `ep_taskbar.ge.dll`.

| Branch | Latest Build | Channel | Release Date | `ep_taskbar` DLL |
| --- | --- | --- | --- | --- |
| Windows 11, Future Platforms | `29728.1002` | Experimental (Future Platforms) | 12/14/2026 | `ep_taskbar.ge.dll` |
| Windows 11, version 26H2 | `26340.10280` | Experimental | 12/16/2026 | `ep_taskbar.ge.dll` |
| Windows 11, version 26H1 | `28120.3816` | Experimental (26H1) | 12/21/2026 | `ep_taskbar.ge.dll` |
| Windows 11, version 25H2 | `26200.10066` | RP | 11/13/2026 | `ep_taskbar.ge.dll` |
| Windows 11, version 24H2 | `26100.8968` | RP | 7/20/2026 | `ep_taskbar.ge.dll` |

## GitHub Actions Windows Server Runners

| Runner Image | OS Build | Image Version | Visual Studio |
| --- | --- | --- | --- |
| `windows-2025 (VS 2026)` | `26100.34034` | `20261213.340.1` | Visual Studio Enterprise 2026 (18.13.12503.80) |
| `windows-2025 (base)` | `26100.34034` | `20261213.363.1` | Visual Studio Enterprise 2022 (17.14.37930.15) |
| `windows-2022` | `20348.6019` | `20261213.394.1` | Visual Studio Enterprise 2022 (17.14.37930.15) |

## Upstream Last-Tested Builds (`CHANGELOG.md`)

`22621.4317` `22631.7652` `26100.8037` `26300.9711` `26340.9767` `26100.33650` `28000.3231` `28120.3302` `29695.1001` `29698.1000`

## Build Change History

| Detected (UTC) | Target | Previous | Current | KB / Details | `ep_taskbar` DLL |
| --- | --- | --- | --- | --- | --- |
| `2026-12-23T21:03:02Z` | Windows Server 2028 Insider Preview (vNext LTSC) | `(initial)` | `29716` | 2026-12-07 | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2025 | `(initial)` | `26100.34034` | KB5143580 | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2025 (Hotpatch) | `(initial)` | `26100.33917` | KB5134633 | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2022 | `(initial)` | `20348.6019` | KB5143584 | `ep_taskbar.fe.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2022 (Hotpatch) | `(initial)` | `20348.6016` | KB5133464 | `ep_taskbar.fe.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2019 (version 1809) | `(initial)` | `17763.9625` | KB5143582 | `ep_taskbar.rs2.dll` |
| `2026-12-23T04:18:50Z` | Windows Server 2016 (version 1607) | `(initial)` | `14393.9784` | KB5143581 | `unsupported (<15063)` |
| `2026-12-23T04:18:50Z` | Windows 11, Future Platforms | `(initial)` | `29728.1002` | Experimental (Future Platforms) | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows 11, version 26H2 | `(initial)` | `26340.10280` | Experimental | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows 11, version 26H1 | `(initial)` | `28120.3816` | Experimental (26H1) | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows 11, version 25H2 | `(initial)` | `26200.10066` | RP | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Windows 11, version 24H2 | `(initial)` | `26100.8968` | RP | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Runner windows-2025 (VS 2026) | `(initial)` | `26100.34034 (20261213.340.1)` | Visual Studio Enterprise 2026 (18.13.12503.80) | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Runner windows-2025 (base) | `(initial)` | `26100.34034 (20261213.363.1)` | Visual Studio Enterprise 2022 (17.14.37930.15) | `ep_taskbar.ge.dll` |
| `2026-12-23T04:18:50Z` | Runner windows-2022 | `(initial)` | `20348.6019 (20261213.394.1)` | Visual Studio Enterprise 2022 (17.14.37930.15) | `ep_taskbar.fe.dll` |
| `2026-12-23T04:18:50Z` | valinet/ExplorerPatcher release | `(initial)` | `26100.9711.71.3` | — | — |
| `2026-12-23T04:18:50Z` | valinet/ExplorerPatcher master HEAD | `(initial)` | `7f9e2b600e87` | — | — |
| `2026-12-23T04:18:50Z` | ExplorerPatcher/ep_taskbar_releases | `(initial)` | `v1.0.5.0` | — | — |

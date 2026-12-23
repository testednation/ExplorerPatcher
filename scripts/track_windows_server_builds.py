#!/usr/bin/env python3
"""Track changing Windows Server builds, GitHub runner images, and upstream ExplorerPatcher releases.

Fetches live authoritative data using only the Python 3 standard library:
  - Microsoft Learn Windows Server release information (2025, 2022, 2019, 2016 + Hotpatch)
  - Microsoft Learn Windows Insider Flight Hub (29xxx Future Platforms / Server 2028 branch, 26H2, 26H1, 25H2)
  - GitHub actions/runner-images (Windows Server 2025 and 2022 CI runner OS builds)
  - Upstream valinet/ExplorerPatcher and ExplorerPatcher/ep_taskbar_releases

Updates:
  - windows-server-builds.json  (machine-readable state + append-only change_history)
  - WINDOWS_SERVER_BUILDS.md    (human-readable compatibility matrix + build change log)
"""

from __future__ import annotations

import argparse
import base64
import datetime as dt
import email.utils
import json
import os
import re
import sys
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from pathlib import Path
from typing import Any

MS_SERVER_RELEASE_INFO_URL = (
    "https://learn.microsoft.com/en-us/windows/release-health/windows-server-release-info"
)
MS_SERVER_INSIDERS_RSS_URL = (
    "https://techcommunity.microsoft.com/t5/s/gxcuf89792/rss/board?board.id=WindowsServerInsiders"
)
MS_SERVER_2028_WHATS_NEW_URL = (
    "https://learn.microsoft.com/en-us/windows-server/get-started/whats-new-windows-server-2028"
)
MS_FLIGHT_HUB_URL = "https://learn.microsoft.com/en-us/windows-insider/flight-hub/"
GITHUB_API_BASE = "https://api.github.com"

USER_AGENT = "ExplorerPatcher-WindowsServer-BuildTracker/1.0"
MAX_HISTORY_ENTRIES = 200


class TableParser(HTMLParser):
    """Extract HTML tables along with the closest preceding h2/h3 heading."""

    def __init__(self) -> None:
        super().__init__()
        self._in_heading = False
        self._heading_buf: list[str] = []
        self._current_heading = ""
        self._in_table = False
        self._in_cell = False
        self._cur_table: list[list[str]] = []
        self._cur_row: list[str] = []
        self._cur_cell: list[str] = []
        self.tables: list[tuple[str, list[list[str]]]] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag in ("h2", "h3"):
            self._in_heading = True
            self._heading_buf = []
        elif tag == "table":
            self._in_table = True
            self._cur_table = []
        elif tag == "tr" and self._in_table:
            self._cur_row = []
        elif tag in ("td", "th") and self._in_table:
            self._in_cell = True
            self._cur_cell = []

    def handle_endtag(self, tag: str) -> None:
        if tag in ("h2", "h3") and self._in_heading:
            self._in_heading = False
            heading = " ".join("".join(self._heading_buf).split())
            if heading:
                self._current_heading = heading
        elif tag in ("td", "th") and self._in_cell:
            self._in_cell = False
            self._cur_row.append(" ".join("".join(self._cur_cell).split()))
        elif tag == "tr" and self._in_table:
            if self._cur_row:
                self._cur_table.append(self._cur_row)
            self._cur_row = []
        elif tag == "table" and self._in_table:
            self._in_table = False
            if self._cur_table:
                self.tables.append((self._current_heading, self._cur_table))

    def handle_data(self, data: str) -> None:
        if self._in_heading:
            self._heading_buf.append(data)
        if self._in_cell:
            self._cur_cell.append(data)


def http_get(url: str, headers: dict[str, str] | None = None, timeout: int = 30) -> str:
    req_headers = {"User-Agent": USER_AGENT}
    if headers:
        req_headers.update(headers)
    req = urllib.request.Request(url, headers=req_headers)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read().decode("utf-8", errors="replace")


def github_api_get(path: str) -> Any:
    headers = {"Accept": "application/vnd.github+json"}
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"
    raw = http_get(f"{GITHUB_API_BASE}/{path.lstrip('/')}", headers=headers)
    return json.loads(raw)


def parse_tables(html: str) -> list[tuple[str, list[list[str]]]]:
    parser = TableParser()
    parser.feed(html)
    return parser.tables


def pick_taskbar_dll(build_str: str) -> str:
    """Mirror ExplorerPatcher/utility.h PickTaskbarDll() build mapping."""
    match = re.match(r"^(\d+)", build_str.strip())
    if not match:
        return "unknown"
    b = int(match.group(1))
    if b in (15063, 16299, 17134, 17763) or 18362 <= b <= 18363 or 19041 <= b <= 19045:
        return "ep_taskbar.rs2.dll"
    if b == 20348:
        return "ep_taskbar.fe.dll"
    if 21343 <= b <= 22000:
        return "ep_taskbar.co.dll"
    if 22621 <= b <= 22635 or 23403 <= b <= 25197:
        return "ep_taskbar.ni.dll"
    if 25201 <= b <= 25915:
        return "ep_taskbar.zn.dll"
    if b >= 25921:
        return "ep_taskbar.ge.dll"
    return "unsupported (<15063)"


def fetch_windows_server_releases() -> dict[str, Any]:
    html = http_get(MS_SERVER_RELEASE_INFO_URL)
    tables = parse_tables(html)

    summary_rows: dict[str, dict[str, str]] = {}
    history_by_major: dict[str, list[dict[str, str]]] = {}
    hotpatch_by_major: dict[str, list[dict[str, str]]] = {}

    for _heading, rows in tables:
        if not rows or len(rows) < 2:
            continue
        header = [h.lower() for h in rows[0]]

        if "windows server version" in header and "latest build" in header:
            idx_ver = header.index("windows server version")
            idx_opt = header.index("servicing option") if "servicing option" in header else -1
            idx_avail = header.index("availability date") if "availability date" in header else -1
            idx_main = (
                header.index("mainstream support end date")
                if "mainstream support end date" in header
                else -1
            )
            idx_ext = (
                header.index("extended support end date")
                if "extended support end date" in header
                else -1
            )
            idx_rev = header.index("latest revision date") if "latest revision date" in header else -1
            idx_build = header.index("latest build")

            for r in rows[1:]:
                if len(r) <= idx_build:
                    continue
                build = r[idx_build].strip()
                major = build.split(".")[0]
                summary_rows[major] = {
                    "version": r[idx_ver].strip(),
                    "servicing_option": r[idx_opt].strip() if idx_opt >= 0 else "",
                    "availability_date": r[idx_avail].strip() if idx_avail >= 0 else "",
                    "mainstream_support_end": r[idx_main].strip() if idx_main >= 0 else "",
                    "extended_support_end": r[idx_ext].strip() if idx_ext >= 0 else "",
                    "latest_revision_date": r[idx_rev].strip() if idx_rev >= 0 else "",
                    "latest_build": build,
                }

        elif (
            "servicing option" in header
            and "update type" in header
            and "build" in header
            and "kb article" in header
        ):
            idx_type = header.index("update type")
            idx_date = header.index("availability date")
            idx_build = header.index("build")
            idx_kb = header.index("kb article")
            for r in rows[1:]:
                if len(r) <= max(idx_type, idx_date, idx_build, idx_kb):
                    continue
                build = r[idx_build].strip()
                if not re.match(r"^\d+\.\d+$", build):
                    continue
                major = build.split(".")[0]
                history_by_major.setdefault(major, []).append(
                    {
                        "build": build,
                        "update_type": r[idx_type].strip(),
                        "availability_date": r[idx_date].strip(),
                        "kb": r[idx_kb].strip(),
                    }
                )

        elif (
            "month" in header
            and "type" in header
            and "build" in header
            and "kb article" in header
        ):
            idx_type = header.index("type")
            idx_date = header.index("availability date")
            idx_build = header.index("build")
            idx_kb = header.index("kb article")
            for r in rows[1:]:
                if len(r) <= max(idx_type, idx_date, idx_build, idx_kb):
                    continue
                build = r[idx_build].strip()
                if not re.match(r"^\d+\.\d+$", build):
                    continue
                major = build.split(".")[0]
                hotpatch_by_major.setdefault(major, []).append(
                    {
                        "build": build,
                        "type": r[idx_type].strip(),
                        "availability_date": r[idx_date].strip(),
                        "kb": r[idx_kb].strip(),
                    }
                )

    result: dict[str, Any] = {}
    version_keys = [
        ("26100", "windows_server_2025", "Windows Server 2025"),
        ("20348", "windows_server_2022", "Windows Server 2022"),
        ("17763", "windows_server_2019", "Windows Server 2019"),
        ("14393", "windows_server_2016", "Windows Server 2016"),
    ]

    for major, key, default_name in version_keys:
        info = summary_rows.get(major, {})
        hist = history_by_major.get(major, [])
        latest_hist = hist[0] if hist else {}
        latest_build = info.get("latest_build") or latest_hist.get("build", "")
        if not latest_build:
            continue

        hotpatches = hotpatch_by_major.get(major, [])
        hotpatches_sorted = sorted(
            hotpatches,
            key=lambda x: (x.get("availability_date", ""), x.get("build", "")),
            reverse=True,
        )
        latest_hotpatch = hotpatches_sorted[0] if hotpatches_sorted else None

        entry: dict[str, Any] = {
            "name": info.get("version") or default_name,
            "major_build": int(major),
            "latest_build": latest_build,
            "latest_kb": latest_hist.get("kb", ""),
            "latest_update_type": latest_hist.get("update_type", ""),
            "latest_date": latest_hist.get("availability_date") or info.get("latest_revision_date", ""),
            "servicing_option": info.get("servicing_option", "LTSC"),
            "mainstream_support_end": info.get("mainstream_support_end", ""),
            "extended_support_end": info.get("extended_support_end", ""),
            "taskbar_dll": pick_taskbar_dll(latest_build),
            "recent_builds": hist[:5],
        }
        if latest_hotpatch:
            entry["latest_hotpatch"] = latest_hotpatch
        result[key] = entry

    return result


def fetch_windows_server_2028_insider() -> dict[str, Any]:
    """Fetch official Windows Server 2028 / vNext Insider Preview builds from Microsoft Tech Community RSS."""
    raw_xml = http_get(MS_SERVER_INSIDERS_RSS_URL)
    root = ET.fromstring(raw_xml)
    flights: list[dict[str, str]] = []
    seen_builds: set[str] = set()

    for item in root.findall("./channel/item"):
        title = (item.findtext("title") or "").strip()
        if "announcing windows server" not in title.lower() or "build" not in title.lower():
            continue
        m = re.search(r"\bBuild\s+(\d{5}(?:\.\d+)?)\b", title, re.IGNORECASE)
        if not m:
            continue
        build_num = m.group(1)
        if build_num in seen_builds:
            continue
        seen_builds.add(build_num)

        pub_raw = (item.findtext("pubDate") or "").strip()
        release_date = pub_raw
        if pub_raw:
            try:
                parsed = email.utils.parsedate_to_datetime(pub_raw)
                release_date = parsed.strftime("%Y-%m-%d")
            except Exception:
                pass

        link = (item.findtext("link") or "").strip()
        flights.append(
            {
                "build": build_num,
                "title": title,
                "release_date": release_date,
                "announcement_url": link,
                "taskbar_dll": pick_taskbar_dll(build_num),
            }
        )

    flights.sort(key=lambda x: tuple(int(p) for p in x["build"].split(".")), reverse=True)
    if not flights:
        return {}

    latest = flights[0]
    return {
        "name": "Windows Server 2028 Insider Preview (vNext LTSC)",
        "latest_build": latest["build"],
        "latest_date": latest["release_date"],
        "latest_title": latest["title"],
        "announcement_url": latest["announcement_url"],
        "minimum_clean_install_baseline": "29531",
        "editions": [
            "Standard (Desktop Experience / Server Core)",
            "Datacenter (Desktop Experience / Server Core)",
            "Datacenter: Azure Edition (VM evaluation)",
        ],
        "taskbar_dll": latest["taskbar_dll"],
        "recent_builds": flights[:10],
    }


def fetch_flight_hub_previews() -> dict[str, Any]:
    html = http_get(MS_FLIGHT_HUB_URL)
    tables = parse_tables(html)
    previews: dict[str, Any] = {}

    for heading, rows in tables:
        if len(rows) < 2:
            continue
        header = rows[0]
        if not header or header[0].lower() != "build":
            continue

        # Grab first valid build row (table is newest-first)
        latest_row = None
        for r in rows[1:]:
            if r and re.match(r"^\d+\.\d+", r[0].strip()):
                latest_row = r
                break
        if not latest_row:
            continue

        build = latest_row[0].strip().rstrip("*")
        # Find the first non-empty date column and its channel name
        channel = ""
        release_date = ""
        for col_idx in range(1, min(len(header), len(latest_row))):
            val = latest_row[col_idx].strip()
            if val:
                channel = header[col_idx].strip()
                release_date = val
                break

        slug = re.sub(r"[^a-z0-9]+", "_", heading.lower()).strip("_")
        previews[slug] = {
            "branch": heading,
            "latest_build": build,
            "channel": channel,
            "release_date": release_date,
            "taskbar_dll": pick_taskbar_dll(build),
        }

    return previews


def fetch_runner_image_info(readme_path: str) -> dict[str, str]:
    data = github_api_get(f"repos/actions/runner-images/contents/{readme_path}")
    content = base64.b64decode(data["content"]).decode("utf-8", errors="replace")

    os_match = re.search(r"-\s*OS Version:\s*(.+)", content)
    img_match = re.search(r"-\s*Image Version:\s*(.+)", content)
    vs_match = re.search(r"\|\s*(Visual Studio [^|]+?)\s*\|\s*([0-9.]+)\s*\|", content)

    os_ver_raw = os_match.group(1).strip() if os_match else ""
    # Normalize "10.0.26100 Build 34034" -> "26100.34034"
    norm_match = re.search(r"10\.0\.(\d+)\s+Build\s+(\d+)", os_ver_raw)
    os_build = f"{norm_match.group(1)}.{norm_match.group(2)}" if norm_match else os_ver_raw

    return {
        "os_version": os_ver_raw,
        "os_build": os_build,
        "image_version": img_match.group(1).strip() if img_match else "",
        "visual_studio": f"{vs_match.group(1).strip()} ({vs_match.group(2).strip()})"
        if vs_match
        else "",
        "source_readme": f"https://github.com/actions/runner-images/blob/main/{readme_path}",
    }


def fetch_upstream_explorerpatcher() -> dict[str, Any]:
    release = github_api_get("repos/valinet/ExplorerPatcher/releases/latest")
    commits = github_api_get("repos/valinet/ExplorerPatcher/commits?per_page=1")
    ep_taskbar = github_api_get("repos/ExplorerPatcher/ep_taskbar_releases/releases/latest")

    head_commit = commits[0] if commits else {}
    return {
        "upstream_repo": "valinet/ExplorerPatcher",
        "latest_release_tag": release.get("tag_name", ""),
        "latest_release_published_at": release.get("published_at", ""),
        "head_commit_sha": head_commit.get("sha", "")[:12],
        "head_commit_date": head_commit.get("commit", {}).get("author", {}).get("date", ""),
        "head_commit_message": head_commit.get("commit", {})
        .get("message", "")
        .splitlines()[0]
        if head_commit
        else "",
        "ep_taskbar_latest_tag": ep_taskbar.get("tag_name", ""),
        "ep_taskbar_published_at": ep_taskbar.get("published_at", ""),
    }


def parse_changelog_tested_builds(changelog_path: Path) -> list[str]:
    if not changelog_path.exists():
        return []
    text = changelog_path.read_text(encoding="utf-8", errors="replace")
    m = re.search(r"^Tested on OS builds\s+(.+?)\.$", text, re.MULTILINE)
    if not m:
        return []
    return re.findall(r"\b\d{5}\.\d+\b", m.group(1))


def collect_changes(
    prev: dict[str, Any], curr: dict[str, Any], timestamp: str
) -> list[dict[str, str]]:
    changes: list[dict[str, str]] = []

    prev_srv = prev.get("windows_server", {})
    curr_srv = curr.get("windows_server", {})
    for key, entry in curr_srv.items():
        old_entry = prev_srv.get(key, {})
        old_build = old_entry.get("latest_build", "")
        new_build = entry.get("latest_build", "")
        if new_build and new_build != old_build:
            changes.append(
                {
                    "detected_at": timestamp,
                    "category": "windows_server",
                    "target": entry.get("name", key),
                    "previous": old_build or "(initial)",
                    "current": new_build,
                    "kb": entry.get("latest_kb", ""),
                    "release_date": entry.get("latest_date", ""),
                    "taskbar_dll": entry.get("taskbar_dll", ""),
                }
            )
        old_hp = (old_entry.get("latest_hotpatch") or {}).get("build", "")
        new_hp = (entry.get("latest_hotpatch") or {}).get("build", "")
        if new_hp and new_hp != old_hp:
            changes.append(
                {
                    "detected_at": timestamp,
                    "category": "windows_server_hotpatch",
                    "target": f"{entry.get('name', key)} (Hotpatch)",
                    "previous": old_hp or "(initial)",
                    "current": new_hp,
                    "kb": (entry.get("latest_hotpatch") or {}).get("kb", ""),
                    "release_date": (entry.get("latest_hotpatch") or {}).get(
                        "availability_date", ""
                    ),
                    "taskbar_dll": entry.get("taskbar_dll", ""),
                }
            )

    prev_s28 = prev.get("windows_server_2028_insider", {})
    curr_s28 = curr.get("windows_server_2028_insider", {})
    old_s28_build = prev_s28.get("latest_build", "")
    new_s28_build = curr_s28.get("latest_build", "")
    if new_s28_build and new_s28_build != old_s28_build:
        changes.append(
            {
                "detected_at": timestamp,
                "category": "windows_server_2028_insider",
                "target": curr_s28.get("name", "Windows Server 2028 Insider Preview"),
                "previous": old_s28_build or "(initial)",
                "current": new_s28_build,
                "kb": curr_s28.get("latest_date", ""),
                "release_date": curr_s28.get("latest_date", ""),
                "taskbar_dll": curr_s28.get("taskbar_dll", ""),
            }
        )

    prev_fh = prev.get("insider_previews", {})
    curr_fh = curr.get("insider_previews", {})
    for key, entry in curr_fh.items():
        old_build = prev_fh.get(key, {}).get("latest_build", "")
        new_build = entry.get("latest_build", "")
        if new_build and new_build != old_build:
            changes.append(
                {
                    "detected_at": timestamp,
                    "category": "insider_preview",
                    "target": entry.get("branch", key),
                    "previous": old_build or "(initial)",
                    "current": new_build,
                    "kb": entry.get("channel", ""),
                    "release_date": entry.get("release_date", ""),
                    "taskbar_dll": entry.get("taskbar_dll", ""),
                }
            )

    prev_runners = prev.get("github_runners", {})
    curr_runners = curr.get("github_runners", {})
    for key, entry in curr_runners.items():
        old_b = prev_runners.get(key, {}).get("os_build", "")
        old_img = prev_runners.get(key, {}).get("image_version", "")
        new_b = entry.get("os_build", "")
        new_img = entry.get("image_version", "")
        if (new_b and new_b != old_b) or (new_img and new_img != old_img):
            changes.append(
                {
                    "detected_at": timestamp,
                    "category": "github_runner",
                    "target": f"Runner {key}",
                    "previous": f"{old_b} ({old_img})" if old_b or old_img else "(initial)",
                    "current": f"{new_b} ({new_img})",
                    "kb": entry.get("visual_studio", ""),
                    "release_date": "",
                    "taskbar_dll": pick_taskbar_dll(new_b),
                }
            )

    prev_up = prev.get("upstream", {})
    curr_up = curr.get("upstream", {})
    for field, label in (
        ("latest_release_tag", "valinet/ExplorerPatcher release"),
        ("head_commit_sha", "valinet/ExplorerPatcher master HEAD"),
        ("ep_taskbar_latest_tag", "ExplorerPatcher/ep_taskbar_releases"),
    ):
        old_val = prev_up.get(field, "")
        new_val = curr_up.get(field, "")
        if new_val and new_val != old_val:
            changes.append(
                {
                    "detected_at": timestamp,
                    "category": "upstream",
                    "target": label,
                    "previous": old_val or "(initial)",
                    "current": new_val,
                    "kb": "",
                    "release_date": "",
                    "taskbar_dll": "",
                }
            )

    return changes


def render_markdown(state: dict[str, Any]) -> str:
    lines: list[str] = [
        "# Windows Server & Build Compatibility Tracker",
        "",
        "Automatically maintained by [`scripts/track_windows_server_builds.py`](scripts/track_windows_server_builds.py) "
        "and [`.github/workflows/track-windows-server-builds.yml`](.github/workflows/track-windows-server-builds.yml).",
        "",
        f"- **Last Checked (UTC):** `{state.get('last_checked_utc', '')}`",
        f"- **Last Build Change (UTC):** `{state.get('last_changed_utc', '')}`",
        f"- **Upstream ExplorerPatcher Release:** `{state.get('upstream', {}).get('latest_release_tag', 'unknown')}` "
        f"(HEAD `{state.get('upstream', {}).get('head_commit_sha', 'unknown')}`)",
        f"- **Latest `ep_taskbar` Release:** `{state.get('upstream', {}).get('ep_taskbar_latest_tag', 'unknown')}`",
        "",
        "## Windows Server Releases (Official Microsoft Learn)",
        "",
        "| Edition | Latest Build | KB | Update Type | Release Date | Hotpatch Latest | `ep_taskbar` DLL | Extended Support End |",
        "| --- | --- | --- | --- | --- | --- | --- | --- |",
    ]

    for entry in state.get("windows_server", {}).values():
        hp = entry.get("latest_hotpatch")
        hp_str = f"`{hp['build']}` ({hp['kb']})" if hp else "—"
        lines.append(
            f"| {entry['name']} | `{entry['latest_build']}` | {entry.get('latest_kb') or '—'} | "
            f"{entry.get('latest_update_type') or '—'} | {entry.get('latest_date') or '—'} | "
            f"{hp_str} | `{entry.get('taskbar_dll', '')}` | {entry.get('extended_support_end') or '—'} |"
        )

    s28 = state.get("windows_server_2028_insider", {})
    if s28:
        lines.extend(
            [
                "",
                "## Windows Server 2028 Insider Preview (vNext LTSC)",
                "",
                f"- **Latest Insider Build:** `{s28.get('latest_build', 'unknown')}` ({s28.get('latest_date', '')}) — [{s28.get('latest_title', 'Announcement')}]({s28.get('announcement_url', MS_SERVER_INSIDERS_RSS_URL)})",
                f"- **Minimum Clean-Install Baseline:** `{s28.get('minimum_clean_install_baseline', '29531')}` (upgrades from older `26525` previews are unsupported by Microsoft)",
                f"- **`ep_taskbar` DLL:** `{s28.get('taskbar_dll', 'ep_taskbar.ge.dll')}`",
                "- **Editions:** " + ", ".join(s28.get("editions", [])),
                "",
                "| Build | Release Date | Announcement | `ep_taskbar` DLL |",
                "| --- | --- | --- | --- |",
            ]
        )
        for flight in s28.get("recent_builds", []):
            lines.append(
                f"| `{flight['build']}` | {flight.get('release_date') or '—'} | "
                f"[{flight.get('title', 'Announcement')}]({flight.get('announcement_url', '')}) | "
                f"`{flight.get('taskbar_dll', 'ep_taskbar.ge.dll')}` |"
            )

    lines.extend(
        [
            "",
            "## Windows Insider Preview Branches (Flight Hub)",
            "",
            "> Windows Server 2028 Insider Preview shares the `29xxx` Future Platforms platform branch with Windows Insider Experimental flights and uses `ep_taskbar.ge.dll`.",
            "",
            "| Branch | Latest Build | Channel | Release Date | `ep_taskbar` DLL |",
            "| --- | --- | --- | --- | --- |",
        ]
    )

    for entry in state.get("insider_previews", {}).values():
        lines.append(
            f"| {entry['branch']} | `{entry['latest_build']}` | {entry.get('channel') or '—'} | "
            f"{entry.get('release_date') or '—'} | `{entry.get('taskbar_dll', '')}` |"
        )

    lines.extend(
        [
            "",
            "## GitHub Actions Windows Server Runners",
            "",
            "| Runner Image | OS Build | Image Version | Visual Studio |",
            "| --- | --- | --- | --- |",
        ]
    )

    for name, entry in state.get("github_runners", {}).items():
        lines.append(
            f"| `{name}` | `{entry.get('os_build') or '—'}` | `{entry.get('image_version') or '—'}` | "
            f"{entry.get('visual_studio') or '—'} |"
        )

    tested = state.get("upstream_changelog_tested_builds", [])
    if tested:
        lines.extend(
            [
                "",
                "## Upstream Last-Tested Builds (`CHANGELOG.md`)",
                "",
                " ".join(f"`{b}`" for b in tested),
            ]
        )

    lines.extend(
        [
            "",
            "## Build Change History",
            "",
            "| Detected (UTC) | Target | Previous | Current | KB / Details | `ep_taskbar` DLL |",
            "| --- | --- | --- | --- | --- | --- |",
        ]
    )

    for item in state.get("change_history", [])[:50]:
        lines.append(
            f"| `{item['detected_at']}` | {item['target']} | `{item['previous']}` | "
            f"`{item['current']}` | {item.get('kb') or '—'} | "
            f"{'`' + item['taskbar_dll'] + '`' if item.get('taskbar_dll') else '—'} |"
        )

    lines.append("")
    return "\n".join(lines)


def _extract_ubr(build_str: str) -> int | None:
    m = re.match(r"^\d+\.(\d+)", (build_str or "").strip())
    return int(m.group(1)) if m else None


def _extract_major(build_str: str) -> int | None:
    m = re.match(r"^(\d+)", (build_str or "").strip())
    return int(m.group(1)) if m else None


def sync_build_guard_header(repo_root: Path, state: dict[str, Any]) -> bool:
    """Keep verified ceilings in ExplorerPatcher/BuildGuard.h aligned with tracked builds."""
    header_path = repo_root / "ExplorerPatcher" / "BuildGuard.h"
    if not header_path.is_file():
        return False

    ws = state.get("windows_server", {})
    s28 = state.get("windows_server_2028_insider", {})
    ip = state.get("insider_previews", {})

    replacements: dict[str, int] = {}
    for key, macro in (
        ("windows_server_2025", "EP_BG_SERVER2025_UBR"),
        ("windows_server_2022", "EP_BG_SERVER2022_UBR"),
        ("windows_server_2019", "EP_BG_SERVER2019_UBR"),
    ):
        ubr = _extract_ubr(ws.get(key, {}).get("latest_build", ""))
        if ubr is not None:
            replacements[macro] = ubr

    s28_maj = _extract_major(s28.get("latest_build", ""))
    if s28_maj is not None and s28_maj >= 29531:
        replacements["EP_BG_SERVER2028_INSIDER_BUILD"] = s28_maj

    max_vnext = s28_maj or 0
    for entry in ip.values():
        maj = _extract_major(entry.get("latest_build", ""))
        if maj is not None and maj >= 29000 and maj > max_vnext:
            max_vnext = maj
    if max_vnext:
        replacements["EP_BG_SERVER2028_BUILD"] = max_vnext

    text = header_path.read_text(encoding="utf-8")
    updated = text
    for macro, val in replacements.items():
        pattern = re.compile(rf"^(#define\s+{macro}\s+)(\d+)u(.*)$", re.MULTILINE)
        def _sub(match: re.Match[str], new_val: int = val) -> str:
            cur_val = int(match.group(2))
            return f"{match.group(1)}{max(cur_val, new_val)}u{match.group(3)}"
        updated = pattern.sub(_sub, updated)

    if updated != text:
        header_path.write_text(updated, encoding="utf-8")
        return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser(description="Track changing Windows Server and ExplorerPatcher builds.")
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parent.parent,
        help="Path to the ExplorerPatcher repository root.",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Check for changes without modifying files (exits 2 if changes are detected).",
    )
    parser.add_argument(
        "--sync-build-guard",
        action="store_true",
        help="Update verified build ceilings in ExplorerPatcher/BuildGuard.h when newer builds are tracked.",
    )
    parser.add_argument(
        "--github-output",
        type=Path,
        default=None,
        help="Optional path to GitHub Actions GITHUB_OUTPUT file.",
    )
    args = parser.parse_args()

    repo_root: Path = args.repo_root
    json_path = repo_root / "windows-server-builds.json"
    md_path = repo_root / "WINDOWS_SERVER_BUILDS.md"

    prev_state: dict[str, Any] = {}
    if json_path.exists():
        prev_state = json.loads(json_path.read_text(encoding="utf-8"))

    now_utc = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    errors: list[str] = []

    windows_server = prev_state.get("windows_server", {})
    try:
        fetched_srv = fetch_windows_server_releases()
        if fetched_srv:
            windows_server = fetched_srv
    except Exception as exc:
        errors.append(f"Microsoft Learn Windows Server fetch failed: {exc}")

    windows_server_2028_insider = prev_state.get("windows_server_2028_insider", {})
    try:
        fetched_s28 = fetch_windows_server_2028_insider()
        if fetched_s28:
            windows_server_2028_insider = fetched_s28
    except Exception as exc:
        errors.append(f"Microsoft Tech Community Server 2028 Insider fetch failed: {exc}")

    insider_previews = prev_state.get("insider_previews", {})
    try:
        fetched_fh = fetch_flight_hub_previews()
        if fetched_fh:
            insider_previews = fetched_fh
    except Exception as exc:
        errors.append(f"Microsoft Learn Flight Hub fetch failed: {exc}")

    github_runners = dict(prev_state.get("github_runners", {}))
    for label, readme in (
        ("windows-2025 (VS 2026)", "images/windows/Windows2025-VS2026-Readme.md"),
        ("windows-2025 (base)", "images/windows/Windows2025-Readme.md"),
        ("windows-2022", "images/windows/Windows2022-Readme.md"),
    ):
        try:
            github_runners[label] = fetch_runner_image_info(readme)
        except Exception as exc:
            errors.append(f"Runner image {label} fetch failed: {exc}")

    upstream = prev_state.get("upstream", {})
    try:
        upstream = fetch_upstream_explorerpatcher()
    except Exception as exc:
        errors.append(f"Upstream ExplorerPatcher fetch failed: {exc}")

    tested_builds = parse_changelog_tested_builds(repo_root / "CHANGELOG.md")

    new_state: dict[str, Any] = {
        "schema_version": 1,
        "last_checked_utc": now_utc,
        "last_changed_utc": prev_state.get("last_changed_utc", now_utc),
        "sources": {
            "windows_server_release_info": MS_SERVER_RELEASE_INFO_URL,
            "windows_server_2028_insiders_rss": MS_SERVER_INSIDERS_RSS_URL,
            "windows_server_2028_whats_new": MS_SERVER_2028_WHATS_NEW_URL,
            "windows_insider_flight_hub": MS_FLIGHT_HUB_URL,
            "github_runner_images": "https://github.com/actions/runner-images",
            "upstream_explorerpatcher": "https://github.com/valinet/ExplorerPatcher",
            "ep_taskbar_releases": "https://github.com/ExplorerPatcher/ep_taskbar_releases",
        },
        "windows_server": windows_server,
        "windows_server_2028_insider": windows_server_2028_insider,
        "insider_previews": insider_previews,
        "github_runners": github_runners,
        "upstream": upstream,
        "upstream_changelog_tested_builds": tested_builds,
        "change_history": list(prev_state.get("change_history", [])),
    }

    changes = collect_changes(prev_state, new_state, now_utc)
    changed = bool(changes) or not json_path.exists() or not md_path.exists()

    if changes:
        new_state["last_changed_utc"] = now_utc
        new_state["change_history"] = (changes + new_state["change_history"])[:MAX_HISTORY_ENTRIES]

    summary_lines = [
        f"- **{c['target']}**: `{c['previous']}` -> `{c['current']}`"
        + (f" ({c['kb']})" if c.get("kb") else "")
        for c in changes
    ]
    summary_text = "\n".join(summary_lines) if summary_lines else "No build changes detected."

    if errors:
        for err in errors:
            print(f"WARNING: {err}", file=sys.stderr)

    print(summary_text)

    if args.github_output:
        with args.github_output.open("a", encoding="utf-8") as fh:
            fh.write(f"changed={'true' if changed else 'false'}\n")
            fh.write(f"change_count={len(changes)}\n")
            fh.write("summary<<EP_BUILD_TRACKER_EOF\n")
            fh.write(summary_text + "\n")
            fh.write("EP_BUILD_TRACKER_EOF\n")

    if args.check:
        return 2 if changed else 0

    if changed:
        json_path.write_text(json.dumps(new_state, indent=2) + "\n", encoding="utf-8")
        md_path.write_text(render_markdown(new_state), encoding="utf-8")

    if args.sync_build_guard:
        if sync_build_guard_header(repo_root, new_state):
            print("Updated ExplorerPatcher/BuildGuard.h verified build ceilings.")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

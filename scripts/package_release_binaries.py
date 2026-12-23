#!/usr/bin/env python3
"""Package ExplorerPatcher versioned release binaries (ep_64/arm64/32_<ver>), GPO templates, PDB symbols, and SHA256SUMS."""

from __future__ import annotations

import argparse
import hashlib
import shutil
import zipfile
from pathlib import Path

SKIP_RUNTIME_FILES = {
    "ep_generate_release_description.exe",
    "ep_generate_release_name.exe",
    "ep_setup_patch.exe",
    "ep_setup.exe",
}


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_runtime_zip(release_dir: Path, arch_subdir: str, out_zip: Path) -> bool:
    arch_dir = release_dir / arch_subdir
    if not arch_dir.is_dir():
        return False

    files_added = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for item in sorted(arch_dir.iterdir()):
            if (
                item.is_file()
                and item.suffix.lower() in (".dll", ".exe")
                and item.name not in SKIP_RUNTIME_FILES
            ):
                zf.write(item, item.name)
                files_added += 1

        ia32 = release_dir / "Win32" / "ExplorerPatcher.IA-32.dll"
        if ia32.is_file():
            zf.write(ia32, ia32.name)
            files_added += 1

    if files_added == 0:
        out_zip.unlink(missing_ok=True)
        return False
    print(f"Created {out_zip.name} ({out_zip.stat().st_size:,} bytes, {files_added} files)")
    return True


def build_ia32_zip(release_dir: Path, out_zip: Path) -> bool:
    win32_dir = release_dir / "Win32"
    if not win32_dir.is_dir():
        return False

    files_added = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for item in sorted(win32_dir.iterdir()):
            if item.is_file() and item.suffix.lower() in (".dll", ".exe"):
                zf.write(item, item.name)
                files_added += 1

    if files_added == 0:
        out_zip.unlink(missing_ok=True)
        return False
    print(f"Created {out_zip.name} ({out_zip.stat().st_size:,} bytes, {files_added} files)")
    return True


def build_symbols_zip(release_dir: Path, out_zip: Path) -> bool:
    files_added = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for arch in ("x64", "ARM64", "Win32"):
            arch_dir = release_dir / arch
            if not arch_dir.is_dir():
                continue
            for pdb in sorted(arch_dir.glob("*.pdb")):
                zf.write(pdb, f"{arch}/{pdb.name}")
                files_added += 1

    if files_added == 0:
        out_zip.unlink(missing_ok=True)
        return False
    print(f"Created {out_zip.name} ({out_zip.stat().st_size:,} bytes, {files_added} files)")
    return True


def build_gpo_zip(repo_root: Path, out_zip: Path) -> bool:
    gpo_dir = repo_root / "gpo"
    if not gpo_dir.is_dir():
        return False

    files_added = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for item in sorted(gpo_dir.rglob("*")):
            if item.is_file():
                zf.write(item, item.relative_to(gpo_dir).as_posix())
                files_added += 1

    if files_added == 0:
        out_zip.unlink(missing_ok=True)
        return False
    print(f"Created {out_zip.name} ({out_zip.stat().st_size:,} bytes, {files_added} files)")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="Package ExplorerPatcher release assets.")
    parser.add_argument("--release-dir", type=Path, default=Path("build/Release"))
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--tag", required=True, help="Release tag name (e.g. 26100.34034.72.3)")
    args = parser.parse_args()

    release_dir: Path = args.release_dir
    tag: str = args.tag
    staged: list[Path] = []

    x64_setup = release_dir / "x64" / "ep_setup.exe"
    if x64_setup.is_file():
        dst = release_dir / f"ep_64_{tag}.exe"
        shutil.copy2(x64_setup, dst)
        print(f"Staged {dst.name} ({dst.stat().st_size:,} bytes)")
        staged.append(dst)

    arm64_setup = release_dir / "ARM64" / "ep_setup.exe"
    if arm64_setup.is_file():
        dst = release_dir / f"ep_arm64_{tag}.exe"
        shutil.copy2(arm64_setup, dst)
        print(f"Staged {dst.name} ({dst.stat().st_size:,} bytes)")
        staged.append(dst)

    x64_zip = release_dir / f"ep_64_{tag}.zip"
    if build_runtime_zip(release_dir, "x64", x64_zip):
        staged.append(x64_zip)

    arm64_zip = release_dir / f"ep_arm64_{tag}.zip"
    if build_runtime_zip(release_dir, "ARM64", arm64_zip):
        staged.append(arm64_zip)

    ia32_zip = release_dir / f"ep_32_{tag}.zip"
    if build_ia32_zip(release_dir, ia32_zip):
        staged.append(ia32_zip)

    gpo_zip = release_dir / f"ep_gpo_templates_{tag}.zip"
    if build_gpo_zip(args.repo_root, gpo_zip):
        staged.append(gpo_zip)

    sym_zip = release_dir / f"ep_symbols_{tag}.zip"
    if build_symbols_zip(release_dir, sym_zip):
        staged.append(sym_zip)

    if staged:
        sums_path = release_dir / "SHA256SUMS.txt"
        lines = [f"{sha256_file(p)}  {p.name}" for p in staged]
        sums_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"Wrote {sums_path.name} ({len(lines)} entries)")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

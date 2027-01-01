#!/usr/bin/env python3
# SynthyBoy - packages the built MPC plugin as architecture-specific archives using the production native-skin validator.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage:
#   scripts/package-mpc-release.py --plugin-dir "<the built folder>" --out <dir> --source-url <url> [--arch all|armv7|aarch64] [--version X]
#
# Validates the built folder:
#   - plugin.json with file32 (for armv7) and/or file64 (for aarch64)
#   - VST/ binaries exist and are ELF 32-bit ARM / ELF 64-bit AArch64
#   - version.xml present
#   - Plugin Skins/ with TUI.json and Q-Links.json
#   - Content/presets/, Content/packs/<pack id>/ and Presets/*.xpl are the content of --content-root (the manifests and every listed file)
#   - no file in the folder that the archive has no place for
#
# Release packaging produces TWO separate archives by default (--arch all):
#   - SynthyBoy-MPC-<version>-armv7.zip (for 32-bit MPCs: Key 61, Live, One, X, etc.)
#   - SynthyBoy-MPC-<version>-aarch64.zip (for 64-bit MPCs: XL, Live III)
# Each archive contains exactly one top-level plugin folder holding the matching
# architecture binary, required display helper, skins, presets, INSTALL.txt, LICENSE, and mpc-plugin.json (the catalog
# identity and version the Open MPC Plugin Manager needs to offer an update to a copy installed by hand).
# Produces reproducible output (no macOS metadata, sorted entries, fixed timestamps).
# Also prints path, size, and sha256 for each archive, and writes <zip>.sha256.

import argparse
import hashlib
import importlib.util
import json
import os
import re
import stat
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG_ID = "synthyboy"
FIXED_DATE = (1980, 1, 1, 0, 0, 0)

EM_ARM = 40
EM_AARCH64 = 183
ELFCLASS32 = 1
ELFCLASS64 = 2

ARCH_ARMV7 = "armv7"
ARCH_AARCH64 = "aarch64"
ARCH_ALL = "all"

ARCH_SPECS = {
    ARCH_ARMV7: {
        "key": "file32",
        "bits": 32,
        "machine": EM_ARM,
        "name": "32-bit ARM",
        "helper": "synthyboy-overlay-gpu-arm32",
        "helper_name": "32-bit ARM GPU helper",
        "exclude_key": "file64",
        "exclude_bins": {"synthyboy-arm64.so", "synthyboy-overlay-gpu-arm64"},
        "suffix": "-armv7",
    },
    ARCH_AARCH64: {
        "key": "file64",
        "bits": 64,
        "machine": EM_AARCH64,
        "name": "64-bit AArch64",
        "helper": "synthyboy-overlay-gpu-arm64",
        "helper_name": "64-bit AArch64 GPU helper",
        "exclude_key": "file32",
        "exclude_bins": {"synthyboy-arm32.so", "synthyboy-overlay-gpu-arm32"},
        "suffix": "-aarch64",
    },
}

INSTALL_TEMPLATE = """SynthyBoy for Akai MPC
======================

Supported hardware:
{supported_hardware}

Requirements:
- MPC OS 3.10.1 or later. Older MPC OS versions cannot load external plugins.
- On the MPC, open Preferences > Enhancements (Beta) and turn on both switches:
    1. Enable Enhancements
    2. External Plugin Support
  The plugin remains hidden until both switches are turned on.

Installation:
1. Copy the folder ("{folder}") into a folder named exactly "VST2 Plugins"
   in the root of the internal drive or an attached drive (USB drive or SD card).
   Example:
       <drive>/VST2 Plugins/{folder}/plugin.json
       <drive>/VST2 Plugins/{folder}/version.xml
       <drive>/VST2 Plugins/{folder}/VST/...
2. Restart the MPC (or reboot) so the host discovers the newly added plugin.

Where the instrument appears:
- The instrument appears in the instrument list of a plugin track as "SynthyBoy"
  (on MPC OS 3.10.1: Sounds > Instruments, last page).
  Create a Plugin program on an instrument track and select SynthyBoy.

How to remove:
- Delete the "{folder}" folder from "VST2 Plugins".

Important notes and stability:
- Third-party plugins are not supported by Akai and can crash the MPC.
  Save your work often, especially before loading or editing plugins.

License:
- Licensed under the GNU Affero General Public License v3 or later (AGPL-3.0-or-later).
  See the LICENSE file in this folder for the full license text.
- Source code is available at:
  <SOURCE_URL>

Disclaimer:
Not affiliated with or endorsed by Akai Professional / inMusic Brands.
"""


class PackageError(Exception):
    pass


def check_elf_binary(path: Path, expected_bits: int, expected_machine: int, arch_name: str):
    """Verifies that path is an ELF binary with matching class and machine."""
    if not path.is_file():
        raise PackageError(f"missing binary: {path}")
    with open(path, "rb") as f:
        head = f.read(64)
    if len(head) < 52 or head[:4] != b"\x7fELF":
        raise PackageError(f"{path}: not an ELF binary")

    ei_class = head[4]
    bits = 32 if ei_class == ELFCLASS32 else (64 if ei_class == ELFCLASS64 else 0)
    if bits != expected_bits:
        class_str = f"{bits}-bit" if bits else f"unknown ({ei_class})"
        raise PackageError(
            f"{path}: wrong ELF class: expected {expected_bits}-bit for {arch_name}, got {class_str}"
        )

    if head[5] != 1:
        raise PackageError(
            f"{path}: wrong ELF endianness: expected little-endian for {arch_name}"
        )

    machine = struct.unpack_from("<H", head, 18)[0]
    if machine != expected_machine:
        raise PackageError(
            f"{path}: wrong ELF machine: expected {expected_machine} for {arch_name}, got {machine}"
        )


# The name of the environment variable the developer log reads (shell-mpc/kit/log.h, inside `#if MPCKIT_DEV_LOG`): a string the running log uses, so the
# linker keeps it in a developer build, and one that no release binary holds (with the log off the header compiles to nothing).
DEV_LOG_MARKER = b"MPCKIT_LOG_FILE"


def check_no_dev_log(path: Path):
    """Refuses a plugin binary built with the developer log (SYNTHYBOY_MPC_DEV_LOG=ON)."""
    if DEV_LOG_MARKER in path.read_bytes():
        raise PackageError(
            f"{path}: built with SYNTHYBOY_MPC_DEV_LOG=ON (the developer log is in the binary); rebuild with scripts/build-mpc.sh --release"
        )


def load_pack_verifier():
    """scripts/verify-content-pack.py as a module (its file name is not an identifier)."""
    spec = importlib.util.spec_from_file_location("verify_content_pack", ROOT / "scripts" / "verify-content-pack.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def is_os_noise(rel: Path) -> bool:
    """A file the archive never takes (AppleDouble, .DS_Store)."""
    return any(part.startswith("._") or part == ".DS_Store" for part in rel.parts)


def check_pack(verifier, staged: Path, source: Path, plugin_dir: Path):
    """The staged pack is the source pack: the same manifest, and exactly the files the manifest lists."""
    rel = staged.relative_to(plugin_dir).as_posix()
    manifest_name = verifier.MANIFEST_NAME
    if not (staged / manifest_name).is_file():
        raise PackageError(f"{rel}: {manifest_name} is missing (the pack of {source})")
    if (staged / manifest_name).read_bytes() != (source / manifest_name).read_bytes():
        raise PackageError(f"{rel}/{manifest_name} differs from {source / manifest_name}")
    try:
        errors = verifier.verify_directory(staged)
    except verifier.PackError as e:
        raise PackageError(f"{rel}: {e}")
    prefix = f"file not listed in {manifest_name}: "
    errors = [e for e in errors if not (e.startswith(prefix) and is_os_noise(Path(e[len(prefix):])))]
    if errors:
        raise PackageError(f"{rel}: " + "; ".join(errors[:8]) + (f"; and {len(errors) - 8} more" if len(errors) > 8 else ""))


def check_content(plugin_dir: Path, content_root: Path, binaries: set):
    """The content of the folder is the content of content_root, and no file is in the folder that the archive has no place for.

    content_root holds presets/ and the other packs (each a folder with contentpack.json), plus browser-presets/ with browser-presets.sha256.
    """
    verifier = load_pack_verifier()
    manifest_name = verifier.MANIFEST_NAME
    presets_src = content_root / "presets"
    if not (presets_src / manifest_name).is_file():
        raise PackageError(f"no {manifest_name} in {presets_src} (--content-root)")
    if not (plugin_dir / "Content" / "presets").is_dir():
        raise PackageError(f"Content/presets directory missing from {plugin_dir}")
    check_pack(verifier, plugin_dir / "Content" / "presets", presets_src, plugin_dir)

    packs = {}
    for manifest_path in sorted(content_root.glob(f"*/{manifest_name}")):
        if manifest_path.parent != presets_src:
            packs[json.loads(manifest_path.read_text(encoding="utf-8"))["id"]] = manifest_path.parent
    packs_dir = plugin_dir / "Content" / "packs"
    staged = {p.name for p in packs_dir.iterdir() if not is_os_noise(Path(p.name))} if packs_dir.is_dir() else set()
    if staged != set(packs):
        missing, unknown = sorted(set(packs) - staged), sorted(staged - set(packs))
        raise PackageError("Content/packs is not the pack set of %s:%s%s" % (
            content_root, f" missing {', '.join(missing)}" if missing else "", f" unknown {', '.join(unknown)}" if unknown else ""))
    for pack_id, source in packs.items():
        check_pack(verifier, packs_dir / pack_id, source, plugin_dir)

    expected = {}
    for line in (content_root / "browser-presets.sha256").read_text(encoding="utf-8").splitlines():
        digest, name = line.split("  ", 1)
        if name == "presets/contentpack.json":
            if hashlib.sha256((plugin_dir / "Content" / name).read_bytes()).hexdigest() != digest:
                raise PackageError("Content/presets/contentpack.json differs from the browser preset receipt")
            continue
        expected[Path(name).name] = digest
    browser_dir = plugin_dir / "Presets"
    found = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
             for p in (browser_dir.iterdir() if browser_dir.is_dir() else []) if p.is_file() and not is_os_noise(Path(p.name))}
    if found != expected:
        wrong = sorted(set(expected) ^ set(found)) or sorted(n for n in expected if found[n] != expected[n])
        raise PackageError(f"Presets/ is not the browser preset set of {content_root / 'browser-presets.sha256'}: "
                           f"{len(wrong)} file(s) missing, unknown or changed, first: {wrong[0]}")

    root_files = {"plugin.json", "version.xml", "INSTALL.txt", "LICENSE"}
    content_files = {"Content/colors.json", "Content/sizes.json", "Content/screen-photo-build.json"}
    checked_trees = ("Content/presets/", "Content/packs/", "Presets/")
    unknown = []
    for path in sorted(plugin_dir.rglob("*")):
        rel = path.relative_to(plugin_dir)
        if path.is_dir() and not path.is_symlink() or is_os_noise(rel):
            continue
        name = rel.as_posix()
        if name in root_files or name in content_files or name in binaries or name.startswith(checked_trees):
            continue
        if rel.parts[0] == "Plugin Skins" and rel.suffix in (".json", ".png") and not path.is_symlink():
            continue
        unknown.append(name)
    if unknown:
        raise PackageError("file(s) the package has no place for: " + ", ".join(unknown[:8])
                           + (f", and {len(unknown) - 8} more" if len(unknown) > 8 else ""))


def validate_plugin_folder(plugin_dir: Path, arch: str = ARCH_ALL, content_root: Path = ROOT / "content") -> dict:
    """Checks the plugin folder structure, binaries, metadata, skins and presets."""
    if not plugin_dir.is_dir():
        raise PackageError(f"plugin directory not found or not a directory: {plugin_dir}")

    manifest_path = plugin_dir / "plugin.json"
    if not manifest_path.is_file():
        raise PackageError(f"plugin.json missing from {plugin_dir}")

    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except ValueError as e:
        raise PackageError(f"plugin.json in {plugin_dir} is not valid JSON: {e}")

    if not isinstance(manifest, dict):
        raise PackageError(f"plugin.json in {plugin_dir} is not a JSON object")

    if arch == ARCH_ALL:
        arch_keys = [ARCH_ARMV7, ARCH_AARCH64]
    elif arch in ARCH_SPECS:
        arch_keys = [arch]
    else:
        raise PackageError(f"unknown architecture: {arch}")

    for a_key in arch_keys:
        spec = ARCH_SPECS[a_key]
        key = spec["key"]
        expected_bits = spec["bits"]
        expected_mach = spec["machine"]
        name = spec["name"]

        if key not in manifest or not isinstance(manifest[key], str) or not manifest[key].strip():
            if arch == ARCH_ALL:
                other_name = ARCH_ARMV7 if key == "file64" else ARCH_AARCH64
                raise PackageError(
                    f"plugin.json without {key} in {manifest_path} (--arch all requires both binaries; specify --arch {other_name} to package single architecture)"
                )
            raise PackageError(f"plugin.json without {key} in {manifest_path}")

        rel_str = manifest[key].strip()
        rel_path = Path(rel_str)
        if rel_path.is_absolute() or ".." in rel_path.parts:
            raise PackageError(
                f"plugin.json {key} must be a relative path inside plugin folder: {rel_str}"
            )
        bin_path = plugin_dir / rel_path
        if not bin_path.is_file():
            raise PackageError(f"missing binary: {name} binary not found at {bin_path}")
        check_elf_binary(bin_path, expected_bits, expected_mach, name)
        check_no_dev_log(bin_path)

        helper = plugin_dir / "VST" / spec["helper"]
        if not helper.is_file():
            raise PackageError(f"{helper}: required GPU helper is missing")
        check_elf_binary(helper, expected_bits, expected_mach, spec["helper_name"])
        if not helper.stat().st_mode & 0o111:
            raise PackageError(f"{helper}: the GPU helper is not executable")

    version_xml = plugin_dir / "version.xml"
    if not version_xml.is_file():
        raise PackageError(f"version.xml missing from {plugin_dir}")

    skins_dir = plugin_dir / "Plugin Skins"
    if not skins_dir.is_dir():
        raise PackageError(f"Plugin Skins directory missing from {plugin_dir}")

    tui = skins_dir / "TUI.json"
    if not tui.is_file():
        raise PackageError(f"skin file TUI.json missing from {skins_dir}")

    qlinks = skins_dir / "Q-Links.json"
    if not qlinks.is_file():
        raise PackageError(f"skin file Q-Links.json missing from {skins_dir}")

    skin_check = subprocess.run([sys.executable, str(ROOT / "scripts/validate_synthyboy_skin.py"), str(plugin_dir)],
                                capture_output=True, text=True)
    if skin_check.returncode:
        raise PackageError(skin_check.stderr.strip())

    binaries = {f"VST/{spec['helper']}" for spec in ARCH_SPECS.values()}
    binaries |= {Path(manifest[key].strip()).as_posix() for key in ("file32", "file64") if isinstance(manifest.get(key), str)}
    check_content(plugin_dir, content_root, binaries)

    return manifest


def generate_install_text(folder_name: str, source_url: str, arch: str = None) -> str:
    """Renders INSTALL.txt with the folder name, source URL, and architecture."""
    if arch == ARCH_ARMV7:
        hw = "- 32-bit: MPC X, X SE, Live, Live II, One, One+, Key 61, Key 37, Force"
    elif arch == ARCH_AARCH64:
        hw = "- 64-bit: MPC Live III, MPC XL"
    else:
        hw = (
            "- 32-bit: MPC X, X SE, Live, Live II, One, One+, Key 61, Key 37, Force\n"
            "- 64-bit: MPC Live III, MPC XL"
        )
    return (
        INSTALL_TEMPLATE.replace("{folder}", folder_name)
        .replace("<SOURCE_URL>", source_url)
        .replace("{supported_hardware}", hw)
    )


def package_single_arch_zip(
    plugin_dir: Path,
    out_dir: Path,
    source_url: str,
    version: str,
    folder_name: str,
    license_bytes: bytes,
    manifest: dict,
    target_arch: str,
) -> dict:
    """Creates a reproducible zip for a single target architecture (armv7 or aarch64)."""
    spec = ARCH_SPECS.get(target_arch)
    if spec:
        suffix = spec["suffix"]
        exclude_bins = spec["exclude_bins"]
        clean_manifest = {k: v for k, v in manifest.items() if k != spec["exclude_key"]}
    else:
        suffix = ""
        exclude_bins = set()
        clean_manifest = manifest

    manifest_bytes = json.dumps(clean_manifest, indent=2, ensure_ascii=False).encode("utf-8") + b"\n"
    install_content = generate_install_text(folder_name=folder_name, source_url=source_url, arch=target_arch)
    install_bytes = install_content.encode("utf-8")

    # The Plugin Manager reads the installed version only from this file; without it the version is unknown and no update is offered.
    catalog_manifest = {"schema": 1, "id": CATALOG_ID, "version": version, "arch": target_arch}
    catalog_bytes = json.dumps(catalog_manifest, indent=2).encode("utf-8") + b"\n"

    entries = []

    # Collect files from plugin_dir, excluding macOS metadata files, excluded binaries, and root duplicates
    for dirpath, dirnames, filenames in os.walk(plugin_dir):
        dirnames[:] = [d for d in dirnames if not (d.startswith("._") or d == ".DS_Store")]
        dirnames.sort()
        names_to_process = sorted(
            filenames + [d for d in dirnames if (Path(dirpath) / d).is_symlink()]
        )
        for f in names_to_process:
            if f.startswith("._") or f == ".DS_Store":
                continue
            if Path(dirpath) == plugin_dir and f in ("INSTALL.txt", "LICENSE", "plugin.json"):
                continue
            if f in exclude_bins:
                continue
            full = Path(dirpath) / f
            rel = full.relative_to(plugin_dir).as_posix()
            arcname = f"{folder_name}/{rel}"
            is_link = full.is_symlink()
            st = full.lstat() if is_link else full.stat()
            mode = 0o777 if is_link else (0o755 if (st.st_mode & 0o111) else 0o644)
            entries.append((arcname, full, mode))

    entries.append((f"{folder_name}/plugin.json", manifest_bytes, 0o644))
    entries.append((f"{folder_name}/mpc-plugin.json", catalog_bytes, 0o644))
    entries.append((f"{folder_name}/INSTALL.txt", install_bytes, 0o644))
    entries.append((f"{folder_name}/LICENSE", license_bytes, 0o644))

    # Sort entries deterministically
    entries.sort(key=lambda e: e[0])

    zip_filename = f"SynthyBoy-MPC-{version}{suffix}.zip"
    out_dir.mkdir(parents=True, exist_ok=True)
    target = out_dir / zip_filename
    tmp = target.with_name(zip_filename + ".part")

    try:
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, allowZip64=True) as zf:
            for arcname, item, mode in entries:
                info = zipfile.ZipInfo(arcname, date_time=FIXED_DATE)
                info.create_system = 3  # Unix
                info.compress_type = zipfile.ZIP_DEFLATED
                if isinstance(item, Path) and item.is_symlink():
                    info.external_attr = (stat.S_IFLNK | 0o777) << 16
                    zf.writestr(
                        info,
                        os.readlink(item),
                        compress_type=zipfile.ZIP_DEFLATED,
                        compresslevel=9,
                    )
                    continue
                info.external_attr = (stat.S_IFREG | mode) << 16
                if isinstance(item, bytes):
                    zf.writestr(info, item, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
                else:
                    with open(item, "rb") as sf:
                        zf.writestr(
                            info, sf.read(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9
                        )
        os.replace(tmp, target)
    finally:
        if tmp.exists():
            tmp.unlink()

    h = hashlib.sha256()
    with open(target, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    digest = h.hexdigest()

    sha_file = out_dir / f"{zip_filename}.sha256"
    sha_file.write_text(f"{digest}  {zip_filename}\n", encoding="utf-8")

    return {
        "file": zip_filename,
        "path": target,
        "size": target.stat().st_size,
        "sha256": digest,
        "sha_path": sha_file,
    }


def package_mpc(
    plugin_dir: Path,
    out_dir: Path,
    source_url: str,
    version: str = None,
    license_path: Path = None,
    arch: str = ARCH_ALL,
    repo_root: Path = ROOT,
    content_root: Path = None,
) -> list:
    """Validates the plugin folder and creates the release zip archive(s) and sha256 checksum(s)."""
    plugin_dir = Path(str(plugin_dir).rstrip("/\\")).resolve()
    out_dir = Path(out_dir).resolve()

    if not plugin_dir.exists():
        raise PackageError(f"plugin directory not found: {plugin_dir}")

    try:
        out_dir.relative_to(plugin_dir)
        raise PackageError(f"--out directory ({out_dir}) cannot be inside --plugin-dir ({plugin_dir})")
    except ValueError:
        pass

    if arch not in (ARCH_ARMV7, ARCH_AARCH64, ARCH_ALL):
        raise PackageError(f"invalid arch: {arch}; choices are armv7, aarch64, all")

    manifest = validate_plugin_folder(plugin_dir, arch=arch, content_root=Path(content_root).resolve() if content_root else repo_root / "content")

    if not source_url or not source_url.strip():
        raise PackageError("--source-url is required and must not be empty")
    source_url = source_url.strip()

    if version is not None and not str(version).strip():
        version = None
    if not version:
        version_xml = plugin_dir / "version.xml"
        if version_xml.is_file():
            m = re.search(r"<version>\s*(\d+\.\d+\.\d+)\.0\s*</version>", version_xml.read_text(encoding="utf-8"))
            if m:
                version = m.group(1)
    if not version:
        raise PackageError("version could not be determined; specify --version")
    version = str(version).strip()
    if "/" in version or "\\" in version or "\0" in version:
        raise PackageError(f"invalid version string: {version}")

    # Determine LICENSE
    if license_path:
        lic_file = Path(license_path).resolve()
    elif (plugin_dir / "LICENSE").is_file():
        lic_file = (plugin_dir / "LICENSE").resolve()
    elif (repo_root / "LICENSE").is_file():
        lic_file = (repo_root / "LICENSE").resolve()
    else:
        raise PackageError("LICENSE file not found in plugin dir or repo root")

    if not lic_file.is_file():
        raise PackageError(f"LICENSE file not found: {lic_file}")

    license_bytes = lic_file.read_bytes()

    folder_name = plugin_dir.name
    if not folder_name or folder_name in (".", ".."):
        raise PackageError(f"invalid plugin directory name: {plugin_dir}")
    if folder_name.startswith("._") or folder_name == ".DS_Store":
        raise PackageError(f"plugin directory name cannot be macOS metadata: {folder_name}")

    targets = (ARCH_ARMV7, ARCH_AARCH64) if arch == ARCH_ALL else (arch,)
    return [
        package_single_arch_zip(
            plugin_dir=plugin_dir,
            out_dir=out_dir,
            source_url=source_url,
            version=version,
            folder_name=folder_name,
            license_bytes=license_bytes,
            manifest=manifest,
            target_arch=target,
        )
        for target in targets
    ]


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Packages the built MPC plugin folder as architecture-specific release zip(s)"
    )
    parser.add_argument("--plugin-dir", required=True, help="the built MPC plugin folder")
    parser.add_argument("--out", required=True, help="output directory for the release zip(s)")
    parser.add_argument(
        "--source-url",
        required=True,
        help="source code repository URL for AGPL-3.0-or-later compliance",
    )
    parser.add_argument(
        "--arch",
        choices=["all", "armv7", "aarch64"],
        default="all",
        help="target architecture: all (default: two zips: armv7 and aarch64), armv7, aarch64",
    )
    parser.add_argument("--version", help="release version (default: from version.xml)")
    parser.add_argument("--license", help="path to LICENSE file (default: from repo or plugin dir)")
    parser.add_argument("--content-root", help="the content the folder must hold: presets/, the other packs, browser-presets/ and browser-presets.sha256 (default: content/ of the repository)")

    args = parser.parse_args(argv)

    try:
        results = package_mpc(
            plugin_dir=Path(args.plugin_dir),
            out_dir=Path(args.out),
            source_url=args.source_url,
            version=args.version,
            license_path=Path(args.license) if args.license else None,
            arch=args.arch,
            content_root=Path(args.content_root) if args.content_root else None,
        )
    except (PackageError, OSError, ValueError) as e:
        print(f"package-mpc-release: {e}", file=sys.stderr)
        return 1

    for res in results:
        print(f"{res['path']}  {res['size']} bytes  sha256 {res['sha256']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

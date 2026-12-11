# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Publish a verified hardware frame, or capture a temporary comparison."""
from contextlib import contextmanager
import html
import importlib.util
import json
from pathlib import Path, PurePosixPath
import re
import shlex
import subprocess
import sys
import tempfile
import uuid

from PIL import Image

from screen_freshness import CAPTURE_VERSION, PACKAGE_PROOF, build_inputs, digest, read_catalog
from screen_images import CATALOG, ROOT, atomic_write, encode_screen, screen_path

DEVICES = {
    "k61": ("MPC Key 61", "arm32", "/sdcard/VST2 Plugins", "DEVICE-LOCK"),
    "xl": ("MPC XL", "arm64", "/nvme/VST2 Plugins", "DEVICE-LOCK-XL"),
}


@contextmanager
def directory_lock(path):
    try:
        path.mkdir()
    except FileExistsError as error:
        raise ValueError(f"{path.name} is already held, wait for the other capture to finish") from error
    try:
        yield
    finally:
        path.rmdir()


def normalize(value):
    return re.sub(r"[^a-z0-9]", "", value.lower())


def catalog_row(name):
    rows = read_catalog()["screens"]
    term = normalize(name)
    matches = [row for row in rows if term in (normalize(row["name"]), normalize(row["title"]))]
    if not matches:
        matches = [row for row in rows if "page_top" not in row and term == normalize(row["capture_view"])]
    if len(matches) != 1:
        raise ValueError(f"Unknown or ambiguous screen {name!r}. Use a name from scripts/screen-catalog.json.")
    return matches[0]


def check_view(status, row):
    view = row["capture_view"]
    if status.get("state") != "visible" or status.get("view") != view:
        raise ValueError(f"Expected visible {view} for {row['name']}, got {status.get('view', 'no view')}")
    if status.get("dimmed") != "no" or status.get("qlink_panel") != "no":
        raise ValueError("Wake the screen and close the Q-Link panel before capturing")
    if status.get("list") != "closed" or status.get("choice_list_open") != "0":
        raise ValueError("Close the open menus before capturing")
    if status.get("page_top", "0") != str(row.get("page_top", 0)) or (
        "page_top" not in status and status.get("ui_depth") != "0"
    ):
        raise ValueError(f"Open the {row['title']} view before capturing")


def baked_oscillator(status):
    """The settled OSC waveform lives in the host buffer while its plane is off."""
    buffers = status.get("rest_buffers", "")
    return (status.get("view") in ("osca", "oscb", "oscc", "oscd")
            and status.get("rest_phase") == "resting" and buffers.isdecimal() and int(buffers) > 0)


def installed_build(dev, device_name, row, expected):
    label, arch, directory, _ = DEVICES[device_name]
    package = shlex.quote(directory + "/Safian - VST - SynthyBoy")
    try:
        data = dev._ssh(f"cd {package} && cat {PACKAGE_PROOF}", text=False)
        proof = json.loads(data)
        if proof["version"] != CAPTURE_VERSION or proof["screens"][row["name"]] != expected:
            raise ValueError("the installed UI fingerprint differs from the checkout")
        if not re.fullmatch(r"[a-f0-9]{40,64}", proof["source"]) or type(proof["dirty_ui"]) is not bool:
            raise ValueError("invalid package source state")
        files = {**proof["skin_files"], **proof["binaries"][arch]}
        required = {f"VST/synthyboy-{arch}.so", f"VST/synthyboy-overlay-gpu-{arch}",
                    "Plugin Skins/TUI.json", "Plugin Skins/Q-Links.json", "Content/colors.json", "Content/sizes.json"}
        if not required <= files.keys():
            raise ValueError("the package is missing its skin or binary checksums")
        for path, checksum in files.items():
            posix = PurePosixPath(path)
            if posix.is_absolute() or ".." in posix.parts or "\n" in path or "\r" in path or "\\" in path:
                raise ValueError("invalid package checksum path")
            if not re.fullmatch(r"[a-f0-9]{64}", checksum):
                raise ValueError("invalid package checksum")
        # Pass names as data. The installer uses the same standard checksum format.
        manifest = "".join(f"{checksum}  {path}\n" for path, checksum in sorted(files.items()))
        verify = f"""set -eu
cd {package}
sha256sum -c - >/dev/null
binary=$(readlink -f 'VST/synthyboy-{arch}.so')
inode=$(stat -c %i "$binary")
for pid in $(pidof MPC); do
    awk -v file="$binary" -v inode="$inode" '
        ("i" $5 == "i" inode) && substr($0, index($0, "/")) == file {{ found = 1 }}
        END {{ exit !found }}
    ' "/proc/$pid/maps" && exit 0
done
exit 1
"""
        subprocess.run(dev._argv(verify), input=manifest, capture_output=True, text=True, check=True)
    except subprocess.CalledProcessError:
        raise ValueError(f"{label} package checksums or the mapped plugin binary differ. "
                         "Install the current package or capture with --temp.") from None
    except (KeyError, OSError, TypeError, ValueError) as error:
        raise ValueError(f"{label} is not running a verified current photo package ({error}). "
                         "Build and install the standard package or capture with --temp.") from error
    return proof["source"], digest(data), proof["dirty_ui"]


def control_outputs(rows, name, jpeg):
    module_path = ROOT / "scripts/build-control-reference.py"
    spec = importlib.util.spec_from_file_location("build_control_reference", module_path)
    renderer = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(renderer)
    screens, caption, names = renderer.read_data(rows, (name,))
    return renderer.render(screens, caption, names, {name: jpeg})


def update_gallery(row, checksum):
    gallery = ROOT / "docs/ui-components/native-katalogus.html"
    text = gallery.read_text(encoding="utf-8")
    name = row["name"]
    # The gallery is a hand-maintained page. Only update the block for this
    # picture; some catalogued detail pages appear solely in the manual.
    section = re.compile(r'<section id="' + re.escape(name) + r'">.*?</section>', flags=re.S)
    count = 0

    def replace(match):
        nonlocal count
        changed, count = re.subn(r"(<h2>.*?</h2>\s*<p>).*?(</p>)",
                                 lambda m: m[1] + html.escape(row["status"]) + m[2], match[0],
                                 count=1, flags=re.S)
        if count != 1:
            raise ValueError(f"Gallery section {name} has no photo provenance paragraph")
        changed, paths = re.subn(r"(\.\./screens/" + re.escape(name) + r"\.jpg)(?:\?v=[0-9a-f]+)?",
                                 lambda m: m[1] + "?v=" + checksum[:12], changed)
        if paths != 2:
            raise ValueError(f"Gallery section {name} needs an image and a link to it")
        return changed

    updated = section.sub(replace, text)
    return {gallery: updated.encode()} if count else {}


def publish(row, image, device, build, ui):
    name = row["name"]
    label, arch, _, _ = DEVICES[device]
    path = screen_path(name)
    jpeg = encode_screen(image, path)
    checksum = digest(jpeg)
    source, package, dirty = build
    catalog = read_catalog()
    destination = next(item for item in catalog["screens"] if item["name"] == name)
    if {key: destination.get(key) for key in ("capture_view", "page_top", "confirm_photo", "skin_tabs")} != {
            key: row.get(key) for key in ("capture_view", "page_top", "confirm_photo", "skin_tabs")}:
        raise ValueError("Screen catalog mapping changed during capture. Capture again.")
    revision = source[:12] + ("-dirty" if dirty else "")
    destination["status"] = f"{label} hardware capture · {'ARMv7' if arch == 'arm32' else 'AArch64'} {revision}"
    destination["capture"] = {"version": CAPTURE_VERSION, "device": device, "screen": name, "dirty_ui": dirty,
                              "view": row["capture_view"], "page_top": row.get("page_top", 0),
                              "source": source, "receipt": uuid.uuid4().hex,
                              "package_sha256": package, "ui_sha256": ui, "photo_sha256": checksum}
    outputs = {path: jpeg, CATALOG: (json.dumps(catalog, indent=2, ensure_ascii=False) + "\n").encode()}
    outputs.update(update_gallery(destination, checksum))
    outputs.update(control_outputs(catalog["screens"], name, jpeg))
    originals = {file: file.read_bytes() if file.is_file() else None for file in outputs}
    changed = []
    try:
        for file, data in outputs.items():
            if originals[file] != data:
                atomic_write(file, data)
                changed.append(file)
    except BaseException:
        for file in reversed(changed):
            if originals[file] is None:
                file.unlink(missing_ok=True)
            else:
                atomic_write(file, originals[file])
        raise
    print(f"mpc-screen: updated {path.relative_to(ROOT)} and its references")


def capture(dev, device_name, name, temp, tools, shot_dir, navigate, sleep):
    row = catalog_row(name)
    _, _, _, lock = DEVICES[device_name]
    working = Path(shot_dir).resolve()
    if working.is_relative_to(ROOT):
        raise ValueError("MPC_SHOT_DIR must be outside the repository")
    with directory_lock(Path(tools) / lock):
        view = row["capture_view"]
        if not row.get("confirm_photo") and not row.get("page_top"):
            navigate(dev, view)
        # Detailed pages must already be on screen. Never guess a button or
        # navigate away from the editor the caller prepared.
        sleep(1)
        if temp:
            if dev.status()[1] != view:
                raise ValueError(f"Open the {row['title']} view before capturing")
            folder = Path(tempfile.mkdtemp(prefix="synthyboy-photo-", dir=working))
            path, note = dev.photo(str(folder / row["name"]))
            print(f"mpc-screen: temporary photo {path} ({note})")
            return
        ui = build_inputs()["screens"][row["name"]]
        build = installed_build(dev, device_name, row, ui)
        before = dev.status_fields()
        check_view(before, row)
        with tempfile.TemporaryDirectory(prefix="synthyboy-photo-", dir=working) as folder:
            path, note = dev.photo(str(Path(folder) / row["name"]), allow_fallback=False)
            after = dev.status_fields()
            check_view(after, row)
            if not note.startswith("overlay composed") and not (baked_oscillator(before) and baked_oscillator(after)):
                raise ValueError(f"Cannot save a canonical photo: {note}")
            with Image.open(path) as image:
                if image.size != (1280, 800):
                    raise ValueError("The capture must contain the complete MPC screen")
                if row.get("confirm_photo"):
                    # Current status cannot distinguish these variants. A
                    # human checks the actual frame before it can be saved.
                    print(f"Inspect {path} to confirm it shows {row['title']}.", flush=True)
                    if not sys.stdin.isatty() or input(f"Enter {row['name']} to save: ").strip() != row["name"]:
                        raise ValueError(f"Canonical {row['name']} capture needs visual confirmation")
                if installed_build(dev, device_name, row, ui) != build:
                    raise ValueError("Installed package changed during capture")
                with directory_lock(Path(tools) / "SCREEN-PUBLISH-LOCK"):
                    if build_inputs()["screens"][row["name"]] != ui:
                        raise ValueError("The checkout changed during capture")
                    publish(row, image, device_name, build, ui)

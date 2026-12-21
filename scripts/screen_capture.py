# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Publish a verified hardware frame, or capture a temporary comparison."""
from contextlib import contextmanager
from functools import lru_cache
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

from device_config import lock_name
from screen_freshness import CAPTURE_VERSION, PACKAGE_PROOF, build_inputs, digest, read_catalog
import product_version
from screen_images import CATALOG, MPC_SCREEN_SIZE, ROOT, atomic_write, encode_screen, screen_path, stamp_version

DEVICES = {
    "k61": ("MPC Key 61", "arm32", "/sdcard/VST2 Plugins", lock_name("k61")),
    "xl": ("MPC XL", "arm64", "/nvme/VST2 Plugins", lock_name("xl")),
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
    expected_list = "open" if row.get("list_open") is True else "closed"
    if status.get("list") != expected_list or status.get("choice_list_open") != "0":
        raise ValueError(f"{'Open the catalogued drawer' if expected_list == 'open' else 'Close the open menus'} before capturing")
    for key, wanted in row.get("status_is", {}).items():
        if status.get(key) != wanted:
            raise ValueError(f"Open the {row['title']} view before capturing ({key} is {status.get(key, 'missing')}, expected {wanted})")
    if status.get("page_top", "0") != str(row.get("page_top", 0)) or (
        "page_top" not in status and status.get("ui_depth") != "0"
    ):
        raise ValueError(f"Open the {row['title']} view before capturing")


def host_drawer(dev, status, row):
    """A catalogued drawer the host draws: its popup hides the plugin view, so the host frame identifies it and a person confirms its level."""
    return (row.get("list_open") is True and row.get("confirm_photo") is True
            and status.get("view") == "none" and dev.on_host_choice_popup())


def baked_oscillator(status):
    """The settled OSC waveform lives in the host buffer while its plane is off."""
    buffers = status.get("rest_buffers", "")
    return (status.get("view") in ("osca", "oscb", "oscc", "oscd", "oscnoise")
            and status.get("rest_phase") == "resting" and buffers.isdecimal() and int(buffers) > 0)


def complete_frame(row, note, before, after):
    if note.startswith("overlay composed") or (baked_oscillator(before) and baked_oscillator(after)):
        return True
    # Native detail pages may have a successfully read, completely transparent plane.
    return (row.get("host_draws_screen") is True
            and note.startswith("overlay plane is transparent:")
            and all(status.get("host_background") == "on (sentinel read)" for status in (before, after)))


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
        proof_hash = digest(data)
        sorted_paths = sorted(files.keys())
        cached = getattr(dev, "_verified_pkg", None)
        if cached and cached[0] == (package, arch, proof_hash):
            stat_args = " ".join(shlex.quote(p) for p in sorted_paths)
            fast_verify = f"""set -eu
cd {package}
stat -c '%i %s %Y' {stat_args}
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
            fast = subprocess.run(dev._argv(fast_verify), capture_output=True, text=True)
            if fast.returncode == 0 and fast.stdout == cached[1]:
                return proof["source"], proof_hash, proof["dirty_ui"]
        manifest = "".join(f"{checksum}  {path}\n" for path, checksum in sorted(files.items()))
        stat_args = " ".join(shlex.quote(p) for p in sorted_paths)
        verify = f"""set -eu
cd {package}
sha256sum -c - >/dev/null
binary=$(readlink -f 'VST/synthyboy-{arch}.so')
inode=$(stat -c %i "$binary")
for pid in $(pidof MPC); do
    awk -v file="$binary" -v inode="$inode" '
        ("i" $5 == "i" inode) && substr($0, index($0, "/")) == file {{ found = 1 }}
        END {{ exit !found }}
    ' "/proc/$pid/maps" && {{ stat -c '%i %s %Y' {stat_args}; exit 0; }}
done
exit 1
"""
        res = subprocess.run(dev._argv(verify), input=manifest, capture_output=True, text=True, check=True)
        dev._verified_pkg = ((package, arch, proof_hash), res.stdout)
    except subprocess.CalledProcessError:
        raise ValueError(f"{label} package checksums or the mapped plugin binary differ. "
                         "Install the current package or capture with --temp.") from None
    except (KeyError, OSError, TypeError, ValueError) as error:
        raise ValueError(f"{label} is not running a verified current photo package ({error}). "
                         "Build and install the standard package or capture with --temp.") from error
    return proof["source"], digest(data), proof["dirty_ui"]


def photo_build(dev, device_name, row, inputs):
    """The build a photo is recorded against: the installed package's proof when it matches the checkout,
    else the checkout itself. A photo is taken on request; a mismatch never blocks it."""
    try:
        return installed_build(dev, device_name, row, inputs["screens"][row["name"]])
    except ValueError as error:
        print(f"mpc-screen: installed package not verified ({error}); recording the checkout", flush=True)
        return inputs["source"], digest(b"unverified"), inputs["dirty_ui"]


@lru_cache(maxsize=1)
def _control_renderer():
    module_path = ROOT / "scripts/build-control-reference.py"
    spec = importlib.util.spec_from_file_location("build_control_reference", module_path)
    renderer = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(renderer)
    return renderer


def control_outputs(rows, name, jpeg):
    renderer = _control_renderer()
    screens, caption, names = renderer.read_data(rows, (name,))
    return renderer.render(screens, caption, names, {name: jpeg})


def publish(row, image, device, build, ui):
    name = row["name"]
    label, arch, _, _ = DEVICES[device]
    path = screen_path(name)
    source, package, dirty = build
    revision = source[:12] + ("-dirty" if dirty else "")
    jpeg = encode_screen(stamp_version(image, f"{product_version.at_revision(source)}  {revision}"), path)
    checksum = digest(jpeg)
    catalog = read_catalog()
    destination = next(item for item in catalog["screens"] if item["name"] == name)
    mapping = ("capture_view", "page_top", "confirm_photo", "skin_tabs", "host_draws_screen",
               "pending", "list_open", "status_is", "prepare")
    if any(destination.get(key) != row.get(key) for key in mapping):
        raise ValueError("Screen catalog mapping changed during capture. Capture again.")
    destination.pop("pending", None)
    destination["status"] = f"{label} hardware capture · {'ARMv7' if arch == 'arm32' else 'AArch64'} {revision}"
    destination["capture"] = {"version": CAPTURE_VERSION, "device": device, "screen": name, "dirty_ui": dirty,
                              "view": row["capture_view"], "page_top": row.get("page_top", 0),
                              "source": source, "receipt": uuid.uuid4().hex,
                              "package_sha256": package, "ui_sha256": ui, "photo_sha256": checksum}
    if package != digest(b"unverified"):
        destination["capture"]["frame_sha256"] = digest(image.tobytes())
    if row.get("list_open") is True:
        destination["capture"]["list_open"] = True
    if row.get("status_is"):
        destination["capture"]["status_is"] = row["status_is"]
    outputs = {path: jpeg, CATALOG: (json.dumps(catalog, indent=2, ensure_ascii=False) + "\n").encode()}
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


def capture(dev, device_name, name, temp, tools, shot_dir, navigate, sleep, *, prepare=False):
    row = catalog_row(name)
    _, _, _, lock = DEVICES[device_name]
    working = Path(shot_dir).resolve()
    if working.is_relative_to(ROOT):
        raise ValueError("MPC_SHOT_DIR must be outside the repository")
    with directory_lock(Path(tools) / lock):
        view = row["capture_view"]
        if prepare:
            if view != "oscb" or not row.get("prepare"):
                raise ValueError("This screen has no automatic preparation")
            from screen_osc import prepare_oscillator
            installed_build(dev, device_name, row, build_inputs()["screens"][row["name"]])
            prepare_oscillator(dev, row, navigate, sleep, check_view)
            if not temp and sys.stdin.isatty():
                reference = json.loads((ROOT / "docs/usermanual/controls/controls.json").read_text(encoding="utf-8"))
                entry = next(screen for screen in reference["screens"] if screen["image"] == row["name"])
                print(entry.get("note", ""), flush=True)
                input("Osc B is prepared. Adjust any remaining controls, then press Enter to take the photo. ")
        elif not row.get("confirm_photo") and not row.get("page_top") and "yes" not in row.get("status_is", {}).values():
            navigate(dev, view)
        # Detailed pages must already be on screen. Never guess a button or
        # navigate away from the editor the caller prepared.
        sleep(0.35)
        if temp:
            if dev.status()[1] != view:
                raise ValueError(f"Open the {row['title']} view before capturing")
            folder = Path(tempfile.mkdtemp(prefix="synthyboy-photo-", dir=working))
            path, note = dev.photo(str(folder / row["name"]))
            print(f"mpc-screen: temporary photo {path} ({note})")
            return
        inputs = build_inputs()
        ui = inputs["screens"][row["name"]]
        build = photo_build(dev, device_name, row, inputs)
        before = dev.status_fields()
        drawer = host_drawer(dev, before, row)
        if not drawer:
            check_view(before, row)
        with tempfile.TemporaryDirectory(prefix="synthyboy-photo-", dir=working) as folder:
            path, note = dev.photo(str(Path(folder) / row["name"]), allow_fallback=False)
            after = dev.status_fields()
            if drawer and not host_drawer(dev, after, row):
                raise ValueError("The drawer closed during the capture")
            if not drawer:
                check_view(after, row)
            if not drawer and not complete_frame(row, note, before, after):
                raise ValueError(f"Cannot save a canonical photo: {note}")
            with Image.open(path) as image:
                if image.size != MPC_SCREEN_SIZE:
                    raise ValueError("The capture must contain the complete MPC screen")
                if row.get("confirm_photo"):
                    # Current status cannot distinguish these variants. A
                    # human checks the actual frame before it can be saved.
                    print(f"Inspect {path} to confirm it shows {row['title']}.", flush=True)
                    if row.get("pending"):
                        reference = json.loads((ROOT / "docs/usermanual/controls/controls.json").read_text(encoding="utf-8"))
                        entry = next(screen for screen in reference["screens"] if screen["image"] == row["name"])
                        print(entry.get("note", ""), flush=True)
                        preview = control_outputs(read_catalog()["screens"], row["name"], encode_screen(image, screen_path(row["name"])))
                        plate = ROOT / "docs/usermanual/controls/images" / f"{entry['id']}.jpg"
                        marked = Path(folder) / "numbered-preview.jpg"
                        marked.write_bytes(preview[plate])
                        print(f"Inspect {marked} to verify every marker before saving.", flush=True)
                    if not sys.stdin.isatty() or input(f"Enter {row['name']} to save: ").strip() != row["name"]:
                        raise ValueError(f"Canonical {row['name']} capture needs visual confirmation")
                if photo_build(dev, device_name, row, inputs) != build:
                    raise ValueError("Installed package changed during capture")
                with directory_lock(Path(tools) / "SCREEN-PUBLISH-LOCK"):
                    if build_inputs()["screens"][row["name"]] != ui:
                        raise ValueError("The checkout changed during capture")
                    publish(row, image, device_name, build, inputs["photos"][row["name"]])

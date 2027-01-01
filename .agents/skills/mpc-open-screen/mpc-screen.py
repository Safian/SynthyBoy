#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Open and photograph a SynthyBoy screen on the MPC Key 61 or MPC XL.

  mpc-screen.py open <screen>     open the screen: a view id (osca, filter2, voice) or a tab name ("Osc A", "Filter 2", "Voice");
                                  it opens the test project first if the device shows the project selector
  mpc-screen.py open              only open the test project and wait for the plugin
  mpc-screen.py open <screen> --photo OUT
                                  open the screen and then take the picture: OUT.png is what the user sees (the host picture with the
                                  plugin's overlay plane composed over it), OUT-host.png the host alone
  mpc-screen.py capture SCREEN [--temp] [--prepare]
                                  save a verified reference in docs/screens and refresh its documentation;
                                  --temp takes a comparison photo in scratch without updating the reference
  mpc-screen.py photo OUT         only the picture of what is on screen now
  mpc-screen.py status            what is on screen: the plugin view, a recognised startup screen, or unknown
  mpc-screen.py footer [N]        what the six footer cells show (key, active, arrow, empty) and the plugin page; with N (1..6) it
                                  first taps that cell if the screen shows a key or an arrow there (a diagnosis step for a page the
                                  plugin does not report, e.g. an empty host tab); combine with --photo
  mpc-screen.py tap X Y --page VIEW [--hold MS]
  mpc-screen.py drag X1 Y1 X2 Y2 --page VIEW   one finger drag (Key 61), only while the plugin reports the page VIEW and both points are inside the page body
                                  tap the screen point (X, Y) of the 1280x800 picture, but only while the plugin reports exactly the page VIEW
                                  (a view id) and only inside the page body (y 110..735, never the footer or the host header); prints the page the
                                  plugin reports afterwards. --hold MS keeps the finger down for MS milliseconds (a long press, 100..3000). Look at a photo of VIEW first and take the point from it; combine with --photo.
                                  --page list: the plugin's list panel is open (its status file says `list: open`); the point may be anywhere
                                  (a row, or beside the drawer to close it)
    --page numeric confirms the XL numeric keypad; take digit and confirmation coordinates from a photo.
  mpc-screen.py route STEP...     several steps over one connection, each only on its page: open:VIEW, page:VIEW (wait for it), tap:X:Y:PAGE[:HOLD_MS],
                                  drag:X1:Y1:X2:Y2:PAGE; waits for the screen itself (uiwait), not for a time; the first refused step ends the route. Combine with --photo.
  mpc-screen.py list              every screen with its tab name, footer key and sub-tab
  --device k61|xl                 the device (default: MPC_DEVICE or k61); both profiles are checked on their device

Before opening the editor, one deadline covers the project selector, missing-sample prompt, Main and Instruments.
The tool recognises each host screen from a fresh frame, selects Sbtest by its visible label, and waits without tapping during
unrecognised frames. The visible editor is confirmed by its status file or by the matching pair of native skin markers.

The TABS table below is a copy of the tab list of skin/TUI.json (tabName, fnKeyIndex, fnKeySubIndex); update it in the same change whenever tabs are
added, removed or renamed (`mpc-screen.py list` prints it).
Footer (y 770): six cells at x 107, 319, 532, 745, 958, 1172. Which cell holds which function key differs by device and page
(Key 61: keys 1..5 and ">", then "<" and keys 6..10; XL: a window of four keys between "<" and ">"), so the tool reads the footer from
the screen before every tap (the red bar marks the shown screen's key, grey bars the other keys, the arrow buttons are grey boxes).
Pressing the key of the shown screen again steps to its next sub-tab.
A status file older than 10 s is what a previous run of the app left behind and is not taken as a shown screen.
The device tools (pgrab, drmgrab, mtouch, xtouch, uiwait: sources and build in tools/mpc-device/) are expected in the folder MPC_TOOLS names
(default: .hw-local/mpc-tools in the nearest folder above the checkout, scripts/workspace_path.py); tools/mpc-device/build.sh builds them there.
"""
import gzip
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager
from functools import lru_cache
from pathlib import Path

HERE = str(Path(__file__).resolve().parent)
ROOT = Path(HERE).parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from device_config import host_key

SHOT_DIR = os.environ.get("MPC_SHOT_DIR", os.environ.get("TMPDIR", "/tmp"))
STATUS = "/tmp/synthyboy-overlay-status.txt"
SSH_COMMAND_TIMEOUT_S = 20
BODY_Y = (110, 735)       # the page body of the 1280x800 picture: `tap` never touches the host header above or the footer below
STATUS_MAX_AGE_S = 10    # the plugin rewrites its status file about once a second while it runs; the file outlives an app restart
def shared_tools():
    if tools := os.environ.get("MPC_TOOLS"):
        return tools
    from workspace_path import find
    return str(find("mpc-tools"))


TOOLS = shared_tools()  # holds the device tools built by tools/mpc-device/build.sh

# Device profiles: host, verification status, rotation, footer geometry, reference image
PROFILES = {
    "k61": {
        "host_var": host_key("k61"),
        "verified": True,
        "rotation": "cw90",
        "footer_x": (107, 319, 532, 745, 958, 1172),
        "key_y": 770,
        "recent_project": (187, 640),
        "host_menu": (60, 420),          # the main screen's left menu, the second icon from the bottom (the Key 61's menu has four icons, the XL's five): the INSTRUMENTS screen (the plugin switcher)
        "host_main_ref": "host-main-ref-k61.png",
        "standby_host_match": True,
        "edit_button": (1172, 770),      # EDIT INSTRUMENT at the bottom right of the INSTRUMENTS screen: opens the plugin's editor
        "ref": "select-project-ref.png",
        "touch": ("/tmp/mtouch", "mtouch"),  # the touch injector on the device (path, local binary to copy when missing)
        "drmgrab": "drmgrab",            # the host screen grabber (copied to /tmp/drmgrab when missing: an app restart or an install clears /tmp)
        "uiwait": "uiwait-arm32",
        "pgrab": "pgrab-arm32",          # the grabber of one display plane (the plugin's overlay), copied to /tmp/pgrab when missing
    },
    "xl": {
        "host_var": host_key("xl"),
        "verified": True,                # checked on the XL: the project selector, opening the project, screens, footer reading, photo
        "rotation": "ccw90",             # the XL panel is mounted the other way round (status file: rotation 270)
        "footer_x": (107, 319, 532, 745, 958, 1172),
        "key_y": 770,
        "recent_project": (187, 640),
        "host_menu": (60, 545),
        "host_main_ref": "host-main-ref.png",
        "standby_host_match": True,
        "standby_factor": 1.0,
        "standby_editor_wake": (640, 400),  # blank PLAY background, clear of the header, controls and footer
        "edit_button": (1172, 770),
        "ref": "select-project-ref-xl.png",
        "numeric_ref": "host-numeric-overlay-xl-ref.png",
        "touch": ("/tmp/xtouch", "xtouch-arm64"),   # the XL touch panel is turned 180 degrees against the Key 61: its own injector
        "drmgrab": "arm64/drmgrab",
        "uiwait": "uiwait-arm64",
        "pgrab": "pgrab-arm64",
    },
}


class Device:
    """A device backed by a profile dict."""

    def __init__(self, profile):
        self.profile = profile
        self._cached_host = None
        self._cached_ssh_options = None
        self._control_path = None

    @contextmanager
    def open_session(self):
        """Reuse one SSH master connection across repeated device calls; fall back silently if unavailable."""
        if self._control_path is not None:
            yield
            return
        sock_dir = tempfile.mkdtemp(prefix="mpc-ssh-")
        sock = os.path.join(sock_dir, "ctrl")
        started = False
        try:
            cmd = ["ssh", *self._ssh_options(), "-MNf",
                   "-o", "ControlMaster=yes", "-o", f"ControlPath={sock}", "-o", "ControlPersist=30",
                   self._host()]
            res = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, timeout=SSH_COMMAND_TIMEOUT_S)
            if res.returncode == 0:
                self._control_path = sock
                started = True
        except (OSError, subprocess.TimeoutExpired):
            pass
        try:
            yield
        finally:
            self._control_path = None
            if started:
                try:
                    subprocess.run(["ssh", "-O", "exit", "-o", f"ControlPath={sock}", self._host()],
                                   stdin=subprocess.DEVNULL, capture_output=True, timeout=5)
                except (OSError, subprocess.TimeoutExpired):
                    pass
            shutil.rmtree(sock_dir, ignore_errors=True)

    def _host(self):
        """The device address: scripts/device-env.sh reads the environment or devices.env and names both when it is missing."""
        if self._cached_host is None:
            reader = os.path.join(HERE, "..", "..", "..", "scripts", "device-env.sh")
            done = subprocess.run(["bash", reader, self.profile["host_var"]], capture_output=True, text=True,
                                  env={**os.environ, "MPC_TOOLS": TOOLS})
            if done.returncode != 0:
                raise SystemExit(done.stderr.strip())
            self._cached_host = done.stdout.strip()
        return self._cached_host

    def _ssh_options(self):
        """The ssh options of every device connection: scripts/device-env.sh --ssh-options."""
        if self._cached_ssh_options is None:
            reader = os.path.join(HERE, "..", "..", "..", "scripts", "device-env.sh")
            self._cached_ssh_options = subprocess.run(
                ["bash", reader, "--ssh-options"], capture_output=True, text=True, check=True
            ).stdout.split()
        return list(self._cached_ssh_options)

    def _argv(self, command):
        extra = ["-o", "ControlMaster=auto", "-o", f"ControlPath={self._control_path}"] if self._control_path else []
        return ["ssh"] + self._ssh_options() + extra + [self._host(), command]

    def _run_remote(self, command, *, text=True, input=None):
        argv = self._argv(command)
        try:
            return subprocess.run(argv, capture_output=True, text=text, input=input, timeout=SSH_COMMAND_TIMEOUT_S)
        except subprocess.TimeoutExpired:
            message = f"SSH command timed out after {SSH_COMMAND_TIMEOUT_S} seconds"
            output, error = ("", message) if text else (b"", message.encode())
            return subprocess.CompletedProcess(argv, 124, output, error)

    def _ssh(self, command, text=True):
        """Runs one shell command line on the device; returns its stdout (str, or bytes with text=False)."""
        return self._run_remote(command, text=text).stdout

    def _ensure_tool(self, device_path, local_name):
        """Copies a helper binary of the tools folder to the device when it is missing there."""
        ready = "_have_" + os.path.basename(device_path)
        if not local_name or getattr(self, ready, False):
            return True
        found = self._run_remote(f"test -x {device_path}")
        if found.returncode == 1:
            staging_path = f"{device_path}.upload"
            with open(os.path.join(TOOLS, local_name), "rb") as f:
                found = self._run_remote(
                    f"cat > {staging_path} && chmod +x {staging_path} && mv -f {staging_path} {device_path}",
                    input=f.read(), text=False)
        if found.returncode != 0:
            return False
        setattr(self, ready, True)
        return True

    def status_fields(self):
        """Read one status snapshot, ignoring files from an earlier run."""
        out = self._ssh(f"mtime=$(stat -c %Y {STATUS} 2>/dev/null) || exit 0; "
                        # right after a restart the file is still the one of the ended application, which may have written it in the second of the restart
                        "pid=$(pidof MPC) || exit 0; begun=$(sed 's/.*) //' /proc/${pid%% *}/stat | cut -d' ' -f20); "
                        "[ $mtime -gt $(( $(sed -n 's/^btime //p' /proc/stat) + begun / 100 + 1 )) ] || exit 0; "
                        f"echo age $(( $(date +%s) - mtime )); cat {STATUS} 2>/dev/null")
        lines = out.splitlines()
        try:
            age = int(lines[0].split()[1])
        except (IndexError, ValueError):
            return {}
        if age > STATUS_MAX_AGE_S:
            return {"state": f"stale status file ({age} s old)"}
        return {key: value.strip() for key, separator, value in (line.partition(":") for line in lines[1:]) if separator}

    def status(self):
        """Return the visible view, if any, alongside the device state."""
        fields = self.status_fields()
        state, view = fields.get("state"), fields.get("view")
        if state is None or not state.startswith("visible") or view in (None, "none"):
            return state, None
        return state, view

    def list_state(self):
        """The `list:` line of the plugin's status file (`open` while the list panel is up, else `closed`), or None when the file has none."""
        for line in self._ssh("cat %s 2>/dev/null" % STATUS).splitlines():
            if line.startswith("list:"):
                return line.split(":", 1)[1].strip()
        return None

    def _until_still(self, command):
        """`command` (a touch), then the device waits until the host's picture has changed and rests (tools/mpc-device/uiwait.c)."""
        ready = self._ensure_tool(UIWAIT, self.profile.get("uiwait"))
        return f"{UIWAIT} still {ROUTE_STILL_MS} {command}" if ready else f"{command} && sleep 1"

    def settle(self):
        """Wait for a resting picture without a touch."""
        self._run_remote(self._until_still("/bin/true"))

    def tap(self, x, y, hold_ms=0):
        tool, local = self.profile.get("touch", ("/tmp/mtouch", None))
        if not self._ensure_tool(tool, local):
            sys.exit("mpc-screen: touch helper unavailable")
        result = self._run_remote(self._until_still(f"{tool} tap {x:d} {y:d}" + (f" {hold_ms:d}" if hold_ms else "")))
        if result.returncode:
            sys.exit(f"mpc-screen: touch failed: {result.stderr.strip() or result.returncode}")

    def drag(self, x1, y1, x2, y2, ms=400):
        tool, local = self.profile.get("touch", ("/tmp/mtouch", None))
        if not self._ensure_tool(tool, local):
            sys.exit("mpc-screen: touch helper unavailable")
        result = self._run_remote(self._until_still(f"{tool} drag {x1:d} {y1:d} {x2:d} {y2:d} {ms:d}"))
        if result.returncode:
            sys.exit(f"mpc-screen: touch failed: {result.stderr.strip() or result.returncode}")

    def screenshot(self, name):
        """Grabs the screen into <MPC_SHOT_DIR>/<name>.png and returns that path; a failed grab writes no file."""
        path = os.path.join(SHOT_DIR, name + ".png")
        try:
            self._host_frame().save(path)
        except (ValueError, OSError):
            if os.path.exists(path):
                os.remove(path)      # never leave an older picture that would be mistaken for this grab
        return path

    def photo(self, outbase, allow_fallback=True):
        """Writes <outbase>.png (the host picture with the plugin's overlay plane composed over it: what the user sees) and
        <outbase>-host.png (the host alone). Returns (path of the composed picture, a note). When the overlay plane cannot be grabbed
        (no plugin screen, the app just restarted, no grabber for this device) the composed picture is the host alone and the note says so."""
        outbase = outbase[:-4] if outbase.lower().endswith(".png") else outbase
        if not self._ensure_tool("/tmp/drmgrab", self.profile.get("drmgrab")):
            raise ValueError("screen capture helper unavailable")
        self._ensure_tool("/tmp/pgrab", self.profile.get("pgrab"))
        # the DRM card number changes after a reboot: the first card whose host grab works; the plane id comes from the plugin's status file; a release build writes none: the plane of the Key 61, then of the XL
        capture = self._run_remote("""S=%s; rm -f /tmp/h.raw /tmp/p.raw
planes="$(sed -n 's/^display_overlay_plane: *\\([0-9][0-9]*\\).*/\\1/p' $S 2>/dev/null) $(sed -n 's/^display_overlay_candidates: *//p' $S 2>/dev/null) %s"
card=; for c in /dev/dri/card*; do /tmp/drmgrab $c >/tmp/h.raw 2>/dev/null && [ -s /tmp/h.raw ] && { card=$c; break; }; done
[ -n "$card" ] || exit 0
[ -x /tmp/pgrab ] || exit 0
n=0; while [ $n -lt 8 ]; do
  for p in $planes; do /tmp/pgrab $card $p >/tmp/p.raw 2>/dev/null && [ -s /tmp/p.raw ] && break 2; done
  rm -f /tmp/p.raw; n=$((n+1)); [ $n -lt 8 ] && sleep 0.3
done
[ -s /tmp/p.raw ] && /tmp/drmgrab $card >/tmp/h.raw 2>/dev/null; true""" % (STATUS, "38 46" if allow_fallback else ""))
        if capture.returncode:
            raise ValueError(capture.stderr.strip() or f"screen capture exited with {capture.returncode}")
        host = _maybe_gunzip(self._ssh("gzip -1 -c /tmp/h.raw 2>/dev/null || cat /tmp/h.raw 2>/dev/null", text=False))
        plane = _maybe_gunzip(self._ssh("[ -s /tmp/p.raw ] && (gzip -1 -c /tmp/p.raw 2>/dev/null || cat /tmp/p.raw 2>/dev/null)", text=False))
        picture, note = compose(host, plane, self.profile["rotation"])     # ValueError when the host grab itself is unusable
        decode_raw(host, self.profile["rotation"]).save(outbase + "-host.png")
        picture.save(outbase + ".png")
        return outbase + ".png", note

    def _host_frame(self):
        """The host picture now as an upright PIL image (ValueError when the grab fails)."""
        if not self._ensure_tool("/tmp/drmgrab", self.profile.get("drmgrab")):
            raise ValueError("screen capture helper unavailable")
        data = _maybe_gunzip(self._ssh(
            "for c in /dev/dri/card*; do /tmp/drmgrab $c >/tmp/hf.raw 2>/dev/null && [ -s /tmp/hf.raw ] && "
            "{ gzip -1 -c /tmp/hf.raw 2>/dev/null || cat /tmp/hf.raw; rm -f /tmp/hf.raw; break; }; done",
            text=False,
        ))
        return decode_raw(data, self.profile["rotation"])

    def footer(self):
        """What the six footer cells show now, read from the host picture: 'arrow' (the "<" / ">" button), 'active' (the key of the
        shown screen: red bar), 'key' (another function key: grey bar) or 'empty'. The footer pages differently on the devices
        (Key 61: five keys and ">" / "<" and five keys; XL: a window of four keys between "<" and ">"), so it is read, not assumed."""
        return read_footer(self._host_frame(), self.profile)

    def on_project_selector(self):
        return self._match_startup_screen("project selector")

    def _matches(self, ref_name, box, **options):
        from PIL import Image

        path = self.screenshot("mpc-screen-check")
        try:
            with Image.open(path) as image:
                frame = image.convert("RGB")
        except OSError:
            return False, path
        return self._reference_match(frame, ref_name, box, **options) is not None, path

    def _reference_match(self, frame, ref_name, box, limit=12.0, standby_factors=(), standby_blur=4, standby_limit=3.0):
        """Return awake, standby or None, using the supplied frame for every comparison."""
        from PIL import Image, ImageChops, ImageFilter, ImageStat

        got = frame.crop(box)
        try:
            with Image.open(os.path.join(HERE, ref_name)) as image:
                ref = image.convert("RGB")
        except OSError:
            return None
        if got.size != ref.size:
            return None

        def distance(template):
            return sum(ImageStat.Stat(ImageChops.difference(got, template)).mean) / 3.0

        awake_error = distance(ref)
        if self.profile.get("standby_host_match") and standby_factors:
            blurred = ref.filter(ImageFilter.BoxBlur(standby_blur))
            for factor in standby_factors:
                template = blurred.point(lambda value: int(value * factor))
                error = distance(template)
                if error < standby_limit * factor and error < awake_error:
                    return "standby"
        return "awake" if awake_error < limit else None

    def _startup_signatures(self):
        profile = self.profile
        standby = (profile.get("standby_factor", 0.5),)
        return {
            "missing samples": ("host-sample-missing-ref.png", (70, 196, 470, 266), 12.0, standby),
            "project selector": (profile["ref"], (0, 0, 400, 110), 8.0, (0.5, 1.0)),
            "instruments": ("host-instruments-ref.png", (0, 0, 430, 110), 12.0, standby),
            "sounds": ("host-edit-instrument-ref.png", (1072, 750, 1272, 790), 4.0, ()),   # the same screen inside a preset folder: the folder's name stands in the header
            "main": (profile["host_main_ref"], (10, 130, 110, 700), 12.0, standby),
        }

    def _match_startup_screen(self, screen):
        reference, box, limit, factors = self._startup_signatures()[screen]
        return self._matches(reference, box, limit=limit, standby_factors=factors)

    def _startup_screen_with_frame(self):
        """Identify a host screen from one frame and return that frame for reuse."""
        try:
            frame = self._host_frame().convert("RGB")
        except (OSError, ValueError):
            return None, None, None, None
        for screen, (reference, box, limit, factors) in self._startup_signatures().items():
            match = self._reference_match(frame, reference, box, limit=limit, standby_factors=factors)
            if match:
                project = self._sbtest_tile(frame) if screen == "project selector" else None
                return screen, match, project, frame
        view = view_from_markers(frame)
        if view:
            return view, "awake", None, frame
        reference, box = HOST_HEADER
        match = self._reference_match(frame, reference, box, limit=8.0, standby_factors=(self.profile.get("standby_factor", 0.5),))
        if match:
            return "main, other menu", match, None, frame
        point = self._track_edit_icon(frame)
        if point:
            return "app menu", "awake", point, frame
        if self.profile.get("standby_editor_wake") and all(
                self._reference_match(frame, reference, box, limit=limit)
                for reference, box, limit in XL_PLAY_STANDBY_SIGNATURES):
            return "play1", "standby", None, frame
        return None, None, None, frame

    def _track_edit_icon(self, frame):
        """The point of the TRACK EDIT icon on the host's grid menu, whose icons the user can move; None on any other screen."""
        for y in APP_MENU_LABELS_Y:
            for x in APP_MENU_X:
                if self._reference_match(frame, "host-track-edit-label.png", (x - 48, y - 9, x + 48, y + 9), limit=8.0):
                    return x, y - APP_MENU_ICON_ABOVE
        return None

    def startup_screen(self):
        """Identify a host screen from one frame. Dialogs take precedence over their backdrop."""
        screen, appearance, project, _ = self._startup_screen_with_frame()
        return screen, appearance, project

    def _sbtest_tile(self, frame):
        """Locate the label in the six visible recent-project slots. The host puts the row at the bottom, or at the top when it lists no templates above it."""
        first_x, tap_y = self.profile["recent_project"]
        hits = [(x, tap_y + dy) for dy in (0, RECENT_ROW_AT_TOP) for x in range(first_x, first_x + 6 * 181, 181)
                if self._reference_match(frame, "sbtest-recent-label.png", (x - 60, 683 + dy, x + 60, 716 + dy),
                                         limit=2.5, standby_factors=(0.5, 1.0), standby_limit=2.5)]
        return hits[0] if len(hits) == 1 else None

    def on_host_main(self):
        """The host's main screen (project name on top, the menu icons on the left): the left menu is compared with host-main-ref.png."""
        return self._match_startup_screen("main")

    def on_missing_samples(self):
        """The host's "SAMPLE NOT FOUND" dialog while a project loads: its header is compared with host-sample-missing-ref.png."""
        return self._match_startup_screen("missing samples")

    def on_host_numeric_overlay(self):
        """Recognize the XL numeric keypad from the fixed digit grid, independent of the value being edited."""
        reference = self.profile.get("numeric_ref")
        return bool(reference and self._matches(reference, (875, 42, 1205, 395), limit=2.0)[0])

    def on_host_choice_popup(self):
        """Recognize the native SELECT drawer after it hides the plugin view markers."""
        return self._matches("host-choice-popup-ref.png", (50, 42, 159, 71),
                             standby_factors=(0.5,), standby_blur=3, standby_limit=6.0)[0]

    def on_host_instruments(self):
        """The host's INSTRUMENTS screen (the plugin switcher): its header is compared with host-instruments-ref.png."""
        return self._match_startup_screen("instruments")


def _maybe_gunzip(data):
    return gzip.decompress(data) if data.startswith(b"\x1f\x8b") else data


def decode_raw(data, rotation):
    """Decode raw drmgrab bytes into a PIL Image.

    `data` is bytes: one header line ``<w> <h> <pitch> <fourcc> <hex>\\n``
    (decimal w, h, pitch; any 4 characters for fourcc; a hex string),
    followed by ``h`` rows of ``pitch`` bytes; each pixel is 4 bytes in
    the order B, G, R, X; only the first ``w * 4`` bytes of a row are pixels.

    ``rotation == "none"``: the image is ``w`` wide and ``h`` high and
    pixel ``(x, y)`` is source pixel ``(x, y)``.

    ``rotation == "cw90"``: the image is ``h`` wide and ``w`` high and
    pixel ``(X, Y)`` is source pixel ``(sx = Y, sy = h - 1 - X)``.

    A header that does not match raises ``ValueError``.
    """
    from PIL import Image

    head, sep, raw = data.partition(b"\n")
    parts = head.split()
    if not sep or len(parts) != 5 or len(parts[3]) != 4:
        raise ValueError("not a drmgrab frame: bad header")
    try:
        w, h, pitch = int(parts[0]), int(parts[1]), int(parts[2])
    except ValueError:
        raise ValueError("not a drmgrab frame: bad header")
    if w <= 0 or h <= 0 or pitch < w * 4 or len(raw) < (h - 1) * pitch + w * 4:
        raise ValueError("not a drmgrab frame: %d x %d, pitch %d, %d bytes" % (w, h, pitch, len(raw)))
    if rotation not in ("none", "cw90", "ccw90"):
        raise ValueError("unknown rotation %r" % (rotation,))
    raw = raw + bytes(max(0, h * pitch - len(raw)))          # the last row may come without its padding
    im = Image.frombuffer("RGB", (w, h), raw, "raw", "BGRX", pitch, 1)
    # cw90: destination (X, Y) is source (Y, h - 1 - X), a quarter turn clockwise
    if rotation == "cw90":
        return im.transpose(Image.ROTATE_270)
    if rotation == "ccw90":      # destination (X, Y) is source (w - 1 - Y, X), a quarter turn anticlockwise
        return im.transpose(Image.ROTATE_90)
    return im.copy()


@lru_cache(maxsize=1)
def view_marker_pairs():
    layout = json.loads((ROOT / "shell-mpc/overlay/overlay_layout.json").read_text())
    tab_y = layout["tabOriginY"]
    return {
        view["name"]: tuple(((marker["x"] + marker["w"] // 2, tab_y + marker["y"] + marker["h"] // 2),
                             tuple(bytes.fromhex(marker["rgb"]))) for marker in view["markers"])
        for view in layout["views"] if view["name"] in KEY_OF
    }


def view_from_markers(frame):
    """Confirm a release editor by both native skin markers, with no colour tolerance."""
    if frame.size != (1280, 800):
        return None
    hits = [view for view, markers in view_marker_pairs().items()
            if all(frame.getpixel(point) == rgb for point, rgb in markers)]
    return hits[0] if len(hits) == 1 else None


def _editor_screen_with_frame(dev, reported_view):
    """Read XL standby from the frame even when the developer status still names the visible tab, returning any grabbed frame."""
    if reported_view in KEY_OF and not dev.profile.get("standby_editor_wake"):
        return reported_view, None, None
    screen, appearance, _, frame = dev._startup_screen_with_frame()
    if screen in KEY_OF:
        return screen, appearance, frame
    return (reported_view if reported_view in KEY_OF else screen), None, frame


def editor_screen(dev, reported_view):
    """Read XL standby from the frame even when the developer status still names the visible tab."""
    screen, appearance, _ = _editor_screen_with_frame(dev, reported_view)
    return screen, appearance


def editor_view(dev):
    _, view = dev.status()
    screen, _ = editor_screen(dev, view)
    return screen if screen in KEY_OF else None


def compose(host, plane, rotation):
    """The host frame with the overlay plane over it (both raw drmgrab / pgrab dumps; the plane is B, G, R, A with premultiplied
    colour, as the display adds it). Returns (PIL RGB image, note). A missing, broken or differently sized plane gives the host alone."""
    from PIL import Image, ImageChops

    base = decode_raw(host, rotation)
    try:
        head, _, raw = plane.partition(b"\n")
        parts = head.split()
        w, h, pitch = int(parts[0]), int(parts[1]), int(parts[2])
        if len(parts) != 5 or pitch < w * 4 or len(raw) < (h - 1) * pitch + w * 4:
            raise ValueError("short plane")
        raw = raw + bytes(max(0, h * pitch - len(raw)))
        over = Image.frombuffer("RGBA", (w, h), raw, "raw", "BGRA", pitch, 1)
        over = over.transpose({"cw90": Image.ROTATE_270, "ccw90": Image.ROTATE_90}[rotation]) if rotation != "none" else over.copy()
        if over.size != base.size:
            raise ValueError("plane size differs")
    except (ValueError, IndexError):
        return base, "overlay plane not available (no plugin screen, the app just restarted, or no grabber): the picture is the host alone"
    alpha = over.getchannel("A")
    if alpha.getextrema()[1] == 0:
        return base, "overlay plane is transparent: the picture is the host alone"
    keep = ImageChops.invert(alpha)
    under = ImageChops.multiply(base, Image.merge("RGB", (keep, keep, keep)))
    out = ImageChops.add(over.convert("RGB"), under)
    opaque = sum(alpha.histogram()[255:]) * 100.0 / (alpha.size[0] * alpha.size[1])
    return out, "overlay composed (%.1f %% of it opaque)" % opaque


# (view id of the status file, tab name, function key, sub-tab)
TABS = [
    ("play1", "Play", 0, 0), ("macros", "Macros", 0, 1), ("arpseq", "Arp", 0, 2),
    ("osca", "Osc A", 1, 0), ("oscb", "Osc B", 1, 1), ("oscc", "Osc C", 1, 2), ("oscd", "Osc D", 1, 3), ("oscnoise", "Noise", 1, 4),
    ("env1", "Env 1", 2, 0), ("env2", "Env 2", 2, 1), ("env3", "Env 3", 2, 2), ("env4", "Env 4", 2, 3), ("env5", "Env 5", 2, 4), ("env6", "Env 6", 2, 5),
    ("lfo1", "LFO 1", 3, 0), ("lfo2", "LFO 2", 3, 1), ("lfo3", "LFO 3", 3, 2), ("lfo4", "LFO 4", 3, 3), ("lfo5", "LFO 5", 3, 4), ("lfo6", "LFO 6", 3, 5),
    ("lfo7", "LFO 7", 3, 6), ("lfo8", "LFO 8", 3, 7),
    ("lfo9", "LFO 9", 4, 0), ("lfo10", "LFO 10", 4, 1), ("rnd1", "RND 1", 4, 2), ("rnd2", "RND 2", 4, 3), ("rnd3", "RND 3", 4, 4), ("rnd4", "RND 4", 4, 5),
    ("fx", "FX", 5, 0), ("mixer", "Mix", 6, 0),
    ("filter1", "Filter 1", 7, 0), ("filter2", "Filter 2", 7, 1), ("filternote", "Note", 7, 2), ("filtervelo", "Velo", 7, 3),
    ("mod", "Mod", 8, 0), ("master", "Master", 9, 0), ("tuning", "Tuning", 9, 1), ("voice", "Voice", 9, 2),
]
KEY_OF = {v: k for v, _, k, _ in TABS}
N_KEYS = max(KEY_OF.values()) + 1


def resolve(name):
    """A view id or a tab name (any case, spaces ignored) -> the view id."""
    key = name.replace(" ", "").replace("_", "").lower()
    for view, tab, _, _ in TABS:
        if key in (view, tab.replace(" ", "").lower()):
            return view
    sys.exit("mpc-screen: unknown screen %r (see `mpc-screen.py list`)" % name)


def read_footer(image, profile):
    """The six footer cells of a host picture (see Device.footer). Pixels measured on both devices: 6 px under the tab
    edge, at the cell's centre, the bar is red (211, 17, 69) for the shown key, grey (36, 36, 40) for another key and black for no key;
    80 px left of the centre, on the key row, an arrow button is grey (23, 23, 23) where a key cell is black."""
    cells = []
    bar_y = profile["key_y"] - 28
    for x in profile["footer_x"]:
        bar = image.getpixel((x, bar_y))
        side = image.getpixel((x - 80, profile["key_y"]))
        if bar[0] > 150 and bar[1] < 90:
            cells.append("active")
        elif bar[0] > 20:
            cells.append("key")
        elif side[0] > 12:
            cells.append("arrow")
        else:
            cells.append("empty")
    return cells


HOST_HEADER = ("host-header-ref.png", (30, 20, 190, 50))     # the grid icon and the PROJECT caption at the top left of the host's screens, whatever stands in the left menu
HOST_GRID_ICON = (60, 52)                # opens the grid menu
APP_MENU_X = (415, 641, 867, 1093)       # the grid menu: the centres of its columns and of its labels
APP_MENU_LABELS_Y = (216, 352, 488, 624)
APP_MENU_ICON_ABOVE = 56                 # from the label to the middle of its icon
MISSING_SAMPLES_RESOLVE = (745, 770)     # RESOLVE at the bottom of the "SAMPLE NOT FOUND" dialog (both devices)
XL_PLAY_STANDBY_SIGNATURES = (
    ("xl-play-standby-footer.png", (0, 735, 220, 800), 2.0),
    ("xl-play-standby-controls.png", (0, 115, 1280, 170), 4.0),
)


def wake_editor(dev, sleep):
    """Wake a confirmed standby PLAY page and wait for an awake editor frame before using its footer."""
    print("mpc-screen: waking the editor", flush=True)
    dev.tap(*dev.profile["standby_editor_wake"])
    for _ in range(6):
        sleep(0.5)
        view, appearance, _ = dev.startup_screen()
        if view in KEY_OF and appearance == "awake":
            return view
    sys.exit("mpc-screen: the editor did not wake. Screenshot: " + dev.screenshot("mpc-screen-check"))


def navigate(dev, target, sleep=time.sleep, clock=time.monotonic):
    """Open the test project or the active editor, then navigate using its verified footer."""
    target = resolve(target) if target is not None else None
    profile = dev.profile
    xs, y = profile["footer_x"], profile["key_y"]

    view = open_project_editor(dev, sleep, clock)
    if target is None:
        return view

    want = KEY_OF[target]
    odd = 0          # times the status and the footer disagreed (the status follows the screen with a delay)
    for _ in range(60):
        _, reported_view = dev.status()
        view, appearance, frame = _editor_screen_with_frame(dev, reported_view)
        if view not in KEY_OF:
            sleep(0.5)
            continue
        if appearance == "standby" and view != target:
            view = wake_editor(dev, sleep)
            frame = None
        if view == target:
            print("mpc-screen: on %s" % view)
            return view
        cells = read_footer(frame, profile) if frame is not None else dev.footer()
        if os.environ.get("MPC_SCREEN_DEBUG"):
            print("mpc-screen: debug: view %s, footer %s" % (view, " ".join(cells)))
        keys = [c for c in range(6) if cells[c] in ("key", "active")]
        if not keys:
            sys.exit("mpc-screen: the footer shows no function key; nothing tapped. Screenshot: " + dev.screenshot("mpc-screen-check"))
        if "active" in cells:
            act = cells.index("active")
            shown = {c: KEY_OF[view] + (c - act) for c in keys}      # the function keys stand in their order, without gaps
            hit = [c for c in keys if shown[c] == want]
            if hit:
                dev.tap(xs[hit[0]], y)                                # the key of the target (again: its next sub-tab)
            else:
                cell = 5 if want > max(shown.values()) else 0
                if cells[cell] != "arrow":
                    odd += 1         # the status still names the screen before the last tap: read both again
                    if odd > 5:
                        sys.exit("mpc-screen: the footer has no page towards %s. Screenshot: %s" % (target, dev.screenshot("mpc-screen-check")))
                    sleep(0.2)
                    continue
                dev.tap(xs[cell], y)
                continue
        else:
            dev.tap(xs[keys[0]], y)      # the shown screen's key is on another footer page: any key here tells where this page stands
        seen = _wait_change(dev, view, sleep)
        if not seen:
            sys.exit("mpc-screen: after the tap no plugin page is shown. Screenshot: " + dev.screenshot("mpc-screen-check"))
        view = seen
    sys.exit("mpc-screen: could not reach %s (now on %s). Screenshot: %s" % (target, view, dev.screenshot("mpc-screen-check")))


HOST_LOAD_WAIT_S = 120
STARTUP_POLL_S = 0.75
UIWAIT = "/tmp/uiwait"      # tools/mpc-device/uiwait.c
ROUTE_WAIT_MS = 6000       # a route step gives up when its page is not on screen by then
ROUTE_STILL_MS = 2000      # a screen that never rests after a touch (a meter, an animation) holds the route no longer
SELECTOR_RETRY_DELAY_S = 3.0
RECENT_ROW_AT_TOP = 271 - 683   # vertical shift of the recent-project row when no template row is shown above it
SELECTOR_WAKE = (640, 55)   # the title bar of the project selector: wakes the dimmed, blurred screen of the screen saver, opens nothing
STARTUP_RETRY_WINDOW_S = 6.0


def open_project_editor(dev, sleep, clock):
    """Use one deadline for boot, project loading, modal resolution and editor startup."""
    profile = dev.profile
    points = {
        "missing samples": MISSING_SAMPLES_RESOLVE,
        "main": profile["host_menu"],
        "instruments": profile["edit_button"],
        "sounds": profile["edit_button"],
        "main, other menu": HOST_GRID_ICON,      # the left menu was rearranged: TRACK EDIT of the grid menu opens the editor of the track's plugin
    }
    deadline = clock() + HOST_LOAD_WAIT_S
    attempted = set()
    retry = None
    woken = False
    last_screen = "unknown"
    while clock() < deadline:
        _, view = dev.status()
        if view in KEY_OF:
            return view
        screen, appearance, found = dev.startup_screen()     # found: the Sbtest tile of the selector, the TRACK EDIT icon of the grid menu
        if screen in KEY_OF:
            return screen
        now = clock()
        if now >= deadline:
            break
        if screen == "project selector" and appearance == "standby" and found is None and not woken:
            # The screen saver blurs the tiles, so the Sbtest label is not readable: wake the confirmed selector once and read it again.
            print("mpc-screen: waking the project selector", flush=True)
            dev.tap(*SELECTOR_WAKE)
            woken = True
            sleep(1.5)
            continue
        point = found if screen in ("project selector", "app menu") else points.get(screen)
        if retry and (screen, point) != retry[:2]:
            retry = None
        if screen is not None:
            last_screen = screen if point else "project selector without a visible Sbtest tile"
        may_retry = retry is not None and retry[2] <= now <= retry[3] and appearance == "awake"
        if point and (screen not in attempted or may_retry):
            print("mpc-screen: opening Sbtest" if screen == "project selector" else f"mpc-screen: {screen}", flush=True)
            dev.tap(*point)
            retry = None
            if screen not in attempted and (appearance == "standby" or screen == "project selector"):
                delay = 0.0 if appearance == "standby" else SELECTOR_RETRY_DELAY_S
                retry = (screen, point, now + delay, now + STARTUP_RETRY_WINDOW_S)
            attempted.add(screen)
        sleep(min(STARTUP_POLL_S, max(0.0, deadline - clock())))
    path = dev.screenshot("mpc-screen-check")
    sys.exit(f"mpc-screen: timed out waiting for the plugin editor (last recognized screen: {last_screen}). Screenshot: {path}")


def _wait_change(dev, before, sleep):
    """The view after a key tap. The plugin's status follows the screen with a delay of up to a few seconds, and a key tap always
    changes the view (another key, or the next sub-tab), so the old view is not accepted until it has stayed for the poll window."""
    view = None
    for _ in range(40):
        view = editor_view(dev)
        if view and view != before:
            return view
        sleep(0.1)
    return view


def tap_refusal(dev, x, y, page):
    """Why a tap at x, y must not be sent while the caller expects `page` (a view id, `list` or `numeric`); None when it may be sent."""
    _, view = dev.status()
    if page == "list":     # the list panel of the page: the plugin says whether it is up
        list_state = dev.list_state()
        if list_state != "open" and (view or not dev.on_host_choice_popup()):
            return "no list panel on screen (the plugin says list: %s): nothing tapped" % list_state
    elif page == "numeric":
        if view or not dev.on_host_numeric_overlay():
            return "no XL numeric keypad on screen: nothing tapped"
    elif view != resolve(page) or not (0 <= x < 1280 and BODY_Y[0] <= y <= BODY_Y[1]):
        return "the plugin shows %s and the point is %d,%d (page body y %d..%d): nothing tapped" % (view or "no page", x, y, *BODY_Y)
    if not (0 <= x < 1280 and 0 <= y < 800):
        return "the point %d,%d is outside the screen: nothing tapped" % (x, y)
    return None


def run_route(dev, steps):
    """Steps `open:VIEW`, `page:VIEW` (only waits for it), `tap:X:Y:PAGE[:HOLD_MS]`, `drag:X1:Y1:X2:Y2:PAGE` over one connection, driven by the screen and not by delays:
    uiwait on the device sleeps until the plugin reports the page, and after the touch until the host's picture has changed and rests.
    The first refused step ends the route."""
    touch, local = dev.profile["touch"]
    with dev.open_session():
        if not dev._ensure_tool(touch, local) or not dev._ensure_tool(UIWAIT, dev.profile["uiwait"]):
            sys.exit("mpc-screen: device helper unavailable")
        in_list = False
        for number, step in enumerate(steps, 1):
            kind, *rest = step.split(":")
            if kind == "open" and len(rest) == 1:
                navigate(dev, rest[0])
                in_list = False
                continue
            if kind == "page" and len(rest) == 1:
                if dev._run_remote(f"{UIWAIT} view {resolve(rest[0])} {ROUTE_WAIT_MS}").returncode:
                    sys.exit("mpc-screen: route step %d (%s): the plugin does not show it" % (number, step))
                in_list = False
                continue
            if not (kind == "tap" and len(rest) in (3, 4) or kind == "drag" and len(rest) == 5):
                sys.exit("mpc-screen: unknown route step %d: %s" % (number, step))
            count = 2 if kind == "tap" else 4
            points, page, hold = [int(v) for v in rest[:count]], rest[count], [int(v) for v in rest[count + 1:]]
            pairs = list(zip(points[::2], points[1::2]))
            on_page = page not in ("list", "numeric")
            if on_page:
                if not all(0 <= x < 1280 and BODY_Y[0] <= y <= BODY_Y[1] for x, y in pairs):
                    sys.exit("mpc-screen: route step %d (%s): outside the page body" % (number, step))
                ready = f"{UIWAIT} view {resolve(page)} {ROUTE_WAIT_MS} && "
            else:      # a drawer that was recognised stays the same drawer while no page of the plugin comes back
                known = page == "list" and in_list and dev._run_remote(f"{UIWAIT} view none 0").returncode == 0
                refused = None if known else next(filter(None, (tap_refusal(dev, x, y, page) for x, y in pairs)), None)
                if refused:
                    sys.exit("mpc-screen: route step %d (%s): %s" % (number, step, refused))
                ready = ""
            in_list = page == "list"
            values = points + (hold if kind == "tap" else [400])
            done = dev._run_remote(f"{ready}{UIWAIT} still {ROUTE_STILL_MS} {touch} {kind} " + " ".join(map(str, values)))
            if done.returncode:
                sys.exit("mpc-screen: route step %d (%s): %s" % (number, step, done.stderr.strip() or "the plugin does not show %s" % page))


def main(argv):
    args = list(argv)
    device_name = os.environ.get("MPC_DEVICE", "k61")
    photo = page = None
    hold_ms = 0
    prepare = False
    temp = False
    rest = []
    i = 0
    while i < len(args):
        if args[i] in ("--device", "--photo", "--page", "--hold"):
            if i + 1 >= len(args):
                sys.exit("mpc-screen: %s requires a value" % args[i])
            if args[i] == "--device":
                device_name = args[i + 1]
            elif args[i] == "--page":
                page = args[i + 1]
            elif args[i] == "--hold":
                if not args[i + 1].isdecimal() or not 100 <= int(args[i + 1]) <= 3000:
                    sys.exit("mpc-screen: --hold takes milliseconds, 100..3000")
                hold_ms = int(args[i + 1])
            else:
                photo = args[i + 1]
            i += 2
        elif args[i] == "--prepare":
            prepare = True
            i += 1
        elif args[i] == "--temp":
            temp = True
            i += 1
        elif args[i].startswith("--") and args[i] not in ("--help",):
            sys.exit("mpc-screen: unknown option %s" % args[i])
        else:
            rest.append(args[i])
            i += 1
    args = rest
    if device_name not in PROFILES:
        sys.exit("mpc-screen: unknown device %r" % device_name)
    profile = PROFILES[device_name]

    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if (temp or prepare) and args[0] != "capture":
        sys.exit("mpc-screen: --temp and --prepare are only available for capture")
    if args[0] == "list":
        for v, name, key, sub in TABS:
            print("%-11s %-9s key %d  sub-tab %d  footer page %d" % (v, name, key + 1, sub + 1, key // 5 + 1))
        return 0
    if not profile["verified"]:
        print("mpc-screen: the %s profile is not verified on the device; check the result on the screenshot" % device_name)
    dev = Device(profile)
    with dev.open_session():
        return run_command(dev, device_name, args, photo, page, hold_ms, temp, prepare)


def run_command(dev, device_name, args, photo, page, hold_ms, temp, prepare):
    """One command of the usage text on the device; returns the exit code."""
    profile = dev.profile
    if args[0] == "capture":
        if len(args) < 2 or photo is not None or page is not None:
            sys.exit("usage: mpc-screen.py [--device k61|xl] capture SCREEN [--temp] [--prepare]")
        from screen_capture import capture
        try:
            capture(dev, device_name, " ".join(args[1:]), temp, TOOLS, SHOT_DIR, navigate, time.sleep, prepare=prepare)
        except (OSError, ValueError) as error:
            sys.exit(f"mpc-screen: capture failed: {error}")
        return 0
    if args[0] == "status":
        state, view = dev.status()
        screen, appearance = editor_screen(dev, view)
        if screen in KEY_OF:
            suffix = " (standby)" if appearance == "standby" else ""
            print(f"plugin page: {screen}{suffix}")
        elif screen:
            print(screen)
        else:
            print(f"unknown screen (plugin state: {state}). Screenshot: {dev.screenshot('mpc-screen-check')}")
    elif args[0] in ("open", "page"):
        view = navigate(dev, " ".join(args[1:]) if len(args) >= 2 else None)
        if len(args) == 1:
            print("mpc-screen: plugin screen %s" % view)
    elif args[0] == "footer" and len(args) <= 2:
        n = int(args[1]) - 1 if len(args) == 2 else None
        if n is not None and not 0 <= n < 6:
            sys.exit(f"mpc-screen: footer cell {args[1]} is outside 1..6; nothing tapped")
        if n is not None and profile.get("standby_editor_wake"):
            _, view = dev.status()
            _, appearance = editor_screen(dev, view)
            if appearance == "standby":
                wake_editor(dev, time.sleep)
        cells = dev.footer()
        if n is not None:      # tap only where the screen shows a key or an arrow
            if cells[n] == "empty":
                sys.exit("mpc-screen: footer cell %s shows no key (%s); nothing tapped" % (args[1], " ".join(cells)))
            dev.tap(profile["footer_x"][n], profile["key_y"])
            cells = dev.footer()
        state, view = dev.status()
        print("mpc-screen: footer %s; plugin page: %s" % (" ".join(cells), view or "none (%s)" % state))
    elif args[0] == "tap" and len(args) == 3 and page:
        x, y = int(args[1]), int(args[2])
        refused = tap_refusal(dev, x, y, page)
        if refused:
            sys.exit("mpc-screen: " + refused)
        dev.tap(x, y, hold_ms) if hold_ms else dev.tap(x, y)
        _, view = dev.status()
        print("mpc-screen: tapped %d,%d on %s; plugin page now: %s" % (x, y, page, view or "none"))
    elif args[0] == "drag" and len(args) == 5 and page:
        x1, y1, x2, y2 = (int(v) for v in args[1:])
        _, view = dev.status()
        if view != resolve(page) or not all(0 <= x < 1280 and BODY_Y[0] <= y <= BODY_Y[1] for x, y in ((x1, y1), (x2, y2))):
            sys.exit("mpc-screen: the plugin shows %s and the drag is %d,%d -> %d,%d (page body y %d..%d): nothing touched" % (view or "no page", x1, y1, x2, y2, *BODY_Y))
        dev.drag(x1, y1, x2, y2)
        _, view = dev.status()
        print("mpc-screen: dragged %d,%d -> %d,%d on %s; plugin page now: %s" % (x1, y1, x2, y2, page, view or "none"))
    elif args[0] == "route" and len(args) >= 2:
        run_route(dev, args[1:])
        print("mpc-screen: route of %d steps done; plugin page now: %s" % (len(args) - 1, dev.status()[1] or "none"))
    elif args[0] == "photo" and len(args) == 2 and photo is None:
        photo = args[1]
    else:
        sys.exit("usage: mpc-screen.py [--device k61|xl] open [<screen>] [--photo OUT] | capture SCREEN [--temp] [--prepare] | photo OUT | footer [N] | tap X Y --page VIEW | drag X1 Y1 X2 Y2 --page VIEW | route STEP... | status | list")
    if photo is not None:
        if args[0] != "route":   # a route has already waited for a resting picture
            dev.settle()
        try:
            path, note = dev.photo(photo)
        except ValueError as e:
            sys.exit("mpc-screen: no picture: %s" % e)
        print("mpc-screen: photo %s (%s)" % (path, note))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

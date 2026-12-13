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
  mpc-screen.py capture SCREEN [--temp]
                                  save a verified reference in docs/screens and refresh its documentation;
                                  --temp takes a comparison photo in scratch without updating the reference
  mpc-screen.py photo OUT         only the picture of what is on screen now
  mpc-screen.py status            what is on screen: the plugin screen, the project selector, or unknown
  mpc-screen.py footer [N]        what the six footer cells show (key, active, arrow, empty) and the plugin page; with N (1..6) it
                                  first taps that cell if the screen shows a key or an arrow there (a diagnosis step for a page the
                                  plugin does not report, e.g. an empty host tab); combine with --photo
  mpc-screen.py tap X Y --page VIEW
                                  tap the screen point (X, Y) of the 1280x800 picture, but only while the plugin reports exactly the page VIEW
                                  (a view id) and only inside the page body (y 110..735, never the footer or the host header); prints the page the
                                  plugin reports afterwards. Look at a photo of VIEW first and take the point from it; combine with --photo.
                                  --page list: the plugin's list panel is open (its status file says `list: open`); the point may be anywhere
                                  (a row, or beside the drawer to close it)
    --page numeric confirms the XL numeric keypad; take digit and confirmation coordinates from a photo.
  mpc-screen.py list              every screen with its tab name, footer key and sub-tab
  --device k61|xl                 the device (default: MPC_DEVICE or k61); both profiles are checked on their device

Every step is checked: the plugin's own status file (/tmp/synthyboy-overlay-status.txt: `state`, `view`) says which screen is shown,
and the project selector is recognised from a screenshot (compared with select-project-ref.png next to this file). If the device
shows neither (a host dialog, another mode), the tool stops, saves a screenshot and taps nothing.

The TABS table below is a copy of the tab list of skin/TUI.json (tabName, fnKeyIndex, fnKeySubIndex); update it in the same change whenever tabs are
added, removed or renamed (`mpc-screen.py list` prints it).
Footer (y 770): six cells at x 107, 319, 532, 745, 958, 1172. Which cell holds which function key differs by device and page
(Key 61: keys 1..5 and ">", then "<" and keys 6..10; XL: a window of four keys between "<" and ">"), so the tool reads the footer from
the screen before every tap (the red bar marks the shown screen's key, grey bars the other keys, the arrow buttons are grey boxes).
Pressing the key of the shown screen again steps to its next sub-tab.
A status file older than 10 s is what a previous run of the app left behind and is not taken as a shown screen.
The device tools (pgrab, drmgrab, mtouch, xtouch: sources and build in tools/mpc-device/) are expected in the folder MPC_TOOLS names
(default: .hw-local/mpc-tools next to the checkout); tools/mpc-device/build.sh builds them there.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = str(Path(__file__).resolve().parent)
ROOT = Path(HERE).parents[2]
SHOT_DIR = os.environ.get("MPC_SHOT_DIR", os.environ.get("TMPDIR", "/tmp"))
STATUS = "/tmp/synthyboy-overlay-status.txt"
BODY_Y = (110, 735)       # the page body of the 1280x800 picture: `tap` never touches the host header above or the footer below
STATUS_MAX_AGE_S = 10    # the plugin rewrites its status file about once a second while it runs; the file outlives an app restart
def shared_tools():
    if tools := os.environ.get("MPC_TOOLS"):
        return tools
    try:
        common = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "--path-format=absolute",
                                          "--git-common-dir"], text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return str(ROOT.parent / ".hw-local/mpc-tools")
    return str(Path(common).resolve().parents[1] / ".hw-local/mpc-tools")


TOOLS = shared_tools()  # holds the device tools built by tools/mpc-device/build.sh

# Device profiles: host, verification status, rotation, footer geometry, reference image
PROFILES = {
    "k61": {
        "host_var": "MPC_K61_HOST",   # the address comes from scripts/device-env.sh (environment or ${MPC_TOOLS}/devices.env)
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
        "pgrab": "pgrab-arm32",          # the grabber of one display plane (the plugin's overlay), copied to /tmp/pgrab when missing
    },
    "xl": {
        "host_var": "MPC_XL_HOST",
        "verified": True,                # checked on the XL: the project selector, opening the project, screens, footer reading, photo
        "rotation": "ccw90",             # the XL panel is mounted the other way round (status file: rotation 270)
        "footer_x": (107, 319, 532, 745, 958, 1172),
        "key_y": 770,
        "recent_project": (187, 640),
        "host_menu": (60, 545),
        "host_main_ref": "host-main-ref.png",
        "standby_host_match": True,
        "standby_factor": 1.0,
        "edit_button": (1172, 770),
        "ref": "select-project-ref-xl.png",
        "numeric_ref": "host-numeric-overlay-xl-ref.png",
        "touch": ("/tmp/xtouch", "xtouch-arm64"),   # the XL touch panel is turned 180 degrees against the Key 61: its own injector
        "drmgrab": "arm64/drmgrab",
        "pgrab": "pgrab-arm64",
    },
}


class Device:
    """A device backed by a profile dict."""

    def __init__(self, profile):
        self.profile = profile

    def _host(self):
        """The device address: scripts/device-env.sh reads the environment or devices.env and names both when it is missing."""
        reader = os.path.join(HERE, "..", "..", "..", "scripts", "device-env.sh")
        done = subprocess.run(["bash", reader, self.profile["host_var"]], capture_output=True, text=True,
                              env={**os.environ, "MPC_TOOLS": TOOLS})
        if done.returncode != 0:
            raise SystemExit(done.stderr.strip())
        return done.stdout.strip()

    def _argv(self, command):
        return ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
                "-o", "LogLevel=ERROR", "-o", "ConnectTimeout=8", self._host(), command]

    def _ssh(self, command, text=True):
        """Runs one shell command line on the device; returns its stdout (str, or bytes with text=False)."""
        return subprocess.run(self._argv(command), capture_output=True, text=text).stdout

    def _ensure_tool(self, device_path, local_name):
        """Copies a helper binary of the tools folder to the device when it is missing there."""
        if not local_name or getattr(self, "_have_" + os.path.basename(device_path), False):
            return
        if "ok" not in self._ssh("test -x %s && echo ok" % device_path):
            with open(os.path.join(TOOLS, local_name), "rb") as f:
                subprocess.run(self._argv("cat > %s && chmod +x %s" % (device_path, device_path)), input=f.read(), capture_output=True)
        setattr(self, "_have_" + os.path.basename(device_path), True)

    def status_fields(self):
        """Read one status snapshot, ignoring files from an earlier run."""
        out = self._ssh("echo age $(( $(date +%%s) - $(stat -c %%Y %s 2>/dev/null || echo 0) )); cat %s 2>/dev/null" % (STATUS, STATUS))
        lines = out.splitlines()
        try:
            age = int(lines[0].split()[1])
        except (IndexError, ValueError):
            age = 1 << 30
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

    def tap(self, x, y):
        tool, local = self.profile.get("touch", ("/tmp/mtouch", None))
        if local and not getattr(self, "_touch_ready", False):
            if "ok" not in self._ssh("test -x %s && echo ok" % tool):
                with open(os.path.join(TOOLS, local), "rb") as f:
                    subprocess.run(self._argv("cat > %s && chmod +x %s" % (tool, tool)), input=f.read(), capture_output=True)
            self._touch_ready = True
        self._ssh("%s tap %d %d" % (tool, x, y))

    def screenshot(self, name):
        self._ensure_tool("/tmp/drmgrab", self.profile.get("drmgrab"))
        """Grabs the screen into <MPC_SHOT_DIR>/<name>.png and returns that path; a failed grab writes no file."""
        path = os.path.join(SHOT_DIR, name + ".png")
        data = self._ssh("for c in /dev/dri/card*; do /tmp/drmgrab $c 2>/dev/null && break; done", text=False)
        try:
            decode_raw(data, self.profile["rotation"]).save(path)
        except (ValueError, OSError):
            if os.path.exists(path):
                os.remove(path)      # never leave an older picture that would be mistaken for this grab
        return path

    def photo(self, outbase, allow_fallback=True):
        """Writes <outbase>.png (the host picture with the plugin's overlay plane composed over it: what the user sees) and
        <outbase>-host.png (the host alone). Returns (path of the composed picture, a note). When the overlay plane cannot be grabbed
        (no plugin screen, the app just restarted, no grabber for this device) the composed picture is the host alone and the note says so."""
        outbase = outbase[:-4] if outbase.lower().endswith(".png") else outbase
        self._ensure_tool("/tmp/drmgrab", self.profile.get("drmgrab"))
        grabber = self.profile.get("pgrab")
        if grabber and "ok" not in self._ssh("test -x /tmp/pgrab && echo ok"):
            with open(os.path.join(TOOLS, grabber), "rb") as f:
                subprocess.run(self._argv("cat > /tmp/pgrab && chmod +x /tmp/pgrab"), input=f.read(), capture_output=True)
        # the DRM card number changes after a reboot: the first card whose host grab works; the plane id comes from the plugin's status file
        self._ssh("""S=%s; rm -f /tmp/h.raw /tmp/p.raw
planes="$(sed -n 's/^display_overlay_plane: *\\([0-9][0-9]*\\).*/\\1/p' $S 2>/dev/null) $(sed -n 's/^display_overlay_candidates: *//p' $S 2>/dev/null) %s"
card=; for c in /dev/dri/card*; do /tmp/drmgrab $c >/tmp/h.raw 2>/dev/null && [ -s /tmp/h.raw ] && { card=$c; break; }; done
[ -n "$card" ] || exit 0
[ -x /tmp/pgrab ] || exit 0
n=0; while [ $n -lt 6 ]; do
  for p in $planes; do /tmp/pgrab $card $p >/tmp/p.raw 2>/dev/null && [ -s /tmp/p.raw ] && break 2; done
  rm -f /tmp/p.raw; n=$((n+1)); sleep 1
done
[ -s /tmp/p.raw ] && /tmp/drmgrab $card >/tmp/h.raw 2>/dev/null; true""" % (STATUS, "38" if allow_fallback else ""))
        host = self._ssh("cat /tmp/h.raw 2>/dev/null", text=False)
        plane = self._ssh("cat /tmp/p.raw 2>/dev/null", text=False)
        picture, note = compose(host, plane, self.profile["rotation"])     # ValueError when the host grab itself is unusable
        decode_raw(host, self.profile["rotation"]).save(outbase + "-host.png")
        picture.save(outbase + ".png")
        return outbase + ".png", note

    def _host_frame(self):
        """The host picture now as an upright PIL image (ValueError when the grab fails)."""
        self._ensure_tool("/tmp/drmgrab", self.profile.get("drmgrab"))
        data = self._ssh("for c in /dev/dri/card*; do /tmp/drmgrab $c 2>/dev/null && break; done", text=False)
        return decode_raw(data, self.profile["rotation"])

    def footer(self):
        """What the six footer cells show now, read from the host picture: 'arrow' (the "<" / ">" button), 'active' (the key of the
        shown screen: red bar), 'key' (another function key: grey bar) or 'empty'. The footer pages differently on the devices
        (Key 61: five keys and ">" / "<" and five keys; XL: a window of four keys between "<" and ">"), so it is read, not assumed."""
        return read_footer(self._host_frame(), self.profile)

    def on_project_selector(self):
        return self._matches(self.profile["ref"], (0, 0, 400, 110), limit=8.0,
                             standby_factors=(0.5, 1.0))

    def _matches(self, ref_name, box, limit=12.0, standby_factors=(), standby_blur=4, standby_limit=3.0):
        from PIL import Image, ImageChops, ImageFilter, ImageStat
        path = self.screenshot("mpc-screen-check")
        try:
            got = Image.open(path).convert("RGB").crop(box)
            ref = Image.open(os.path.join(HERE, ref_name)).convert("RGB")
        except OSError:
            return False, path
        if got.size != ref.size:
            return False, path

        def distance(template):
            return sum(ImageStat.Stat(ImageChops.difference(got, template)).mean) / 3.0

        if distance(ref) < limit:
            return True, path
        if self.profile.get("standby_host_match") and standby_factors:
            # Both hosts soften the image in standby. Match the blurred controls
            # with a tight tolerance at the observed brightness.
            blurred = ref.filter(ImageFilter.BoxBlur(standby_blur))
            for factor in standby_factors:
                template = blurred.point(lambda value: int(value * factor))
                if distance(template) < standby_limit * factor:
                    return True, path
        return False, path

    def on_host_main(self):
        """The host's main screen (project name on top, the menu icons on the left): the left menu is compared with host-main-ref.png."""
        return self._matches(self.profile.get("host_main_ref", "host-main-ref.png"), (10, 130, 110, 700),
                             standby_factors=(self.profile.get("standby_factor", 0.5),))

    def on_missing_samples(self):
        """The host's "SAMPLE NOT FOUND" dialog while a project loads: its header is compared with host-sample-missing-ref.png."""
        return self._matches("host-sample-missing-ref.png", (70, 196, 470, 266),
                             standby_factors=(self.profile.get("standby_factor", 0.5),))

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
        return self._matches("host-instruments-ref.png", (0, 0, 430, 110))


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
    ("play1", "Play", 0, 0), ("macros", "Macros", 0, 1),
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


MISSING_SAMPLES_RESOLVE = (745, 770)     # RESOLVE at the bottom of the "SAMPLE NOT FOUND" dialog (both devices)


def navigate(dev, target, sleep=time.sleep):
    """Opens the project if the device shows the project selector, then goes to `target` (a view id or a tab name; None: only open
    the project). Returns the view id shown at the end. Every step is confirmed from the plugin's status and the footer is read from
    the screen before every tap; on a screen that is neither a plugin screen nor the project selector nothing is tapped."""
    target = resolve(target) if target is not None else None
    profile = dev.profile
    xs, y = profile["footer_x"], profile["key_y"]

    _, view = dev.status()
    if not view:
        selector, path = dev.on_project_selector()
        if selector:
            dev.tap(*profile["recent_project"])
            if profile.get("standby_host_match"):
                sleep(1)
                if dev.on_project_selector()[0]:
                    dev.tap(*profile["recent_project"])   # the first tap may only wake the selector
                sleep(7)
            else:
                sleep(8)
            view = _wait_view(dev, sleep)
        if not view and dev.on_missing_samples()[0]:
            dev.tap(*MISSING_SAMPLES_RESOLVE)    # the test project names samples that are gone: RESOLVE drops the references and the project loads
            sleep(1)
            if dev.on_missing_samples()[0]:
                dev.tap(*MISSING_SAMPLES_RESOLVE)    # the first tap may only wake the dialog
            sleep(3)
            view = _wait_view(dev, sleep)
        if not view:
            view = open_editor_from_host(dev, sleep)
    if target is None:
        return view

    want = KEY_OF[target]
    odd = 0          # times the status and the footer disagreed (the status follows the screen with a delay)
    for _ in range(60):
        _, now = dev.status()
        if now:
            view = now
        if view == target:
            print("mpc-screen: on %s" % view)
            return view
        cells = dev.footer()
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
                    sleep(1.5)
                    continue
                dev.tap(xs[cell], y)
                sleep(1.0)
                continue
        else:
            dev.tap(xs[keys[0]], y)      # the shown screen's key is on another footer page: any key here tells where this page stands
        sleep(1.0)
        seen = _wait_change(dev, view, sleep)
        if not seen:
            sys.exit("mpc-screen: after the tap no plugin page is shown. Screenshot: " + dev.screenshot("mpc-screen-check"))
        view = seen
    sys.exit("mpc-screen: could not reach %s (now on %s). Screenshot: %s" % (target, view, dev.screenshot("mpc-screen-check")))


HOST_LOAD_WAIT_S = 60   # how long open waits for the host's main screen after an install or a restart


def open_editor_from_host(dev, sleep):
    """From the host's main screen to the plugin's editor, the way a user does it: the second icon from the bottom of the
    left menu opens the INSTRUMENTS screen (the plugin switcher), EDIT INSTRUMENT at its bottom right opens the editor of the plugin of the
    track. Each screen is recognised from the picture before the next tap; on any other screen nothing is tapped. Returns the plugin's view."""
    profile = dev.profile
    for _ in range(HOST_LOAD_WAIT_S):    # right after an install or a host restart the host is still loading: wait for its main screen
        main, path = dev.on_host_main()
        if main:
            break
        sleep(1.0)
    if not main:
        sys.exit("mpc-screen: the screen is neither a plugin page, the project selector nor the host's main screen; nothing tapped. Screenshot: " + path)
    dev.tap(*profile["host_menu"])
    for attempt in range(8):
        sleep(1.0)
        instruments, path = dev.on_host_instruments()
        if instruments:
            break
        if attempt == 0 and profile.get("standby_host_match") and dev.on_host_main()[0]:
            dev.tap(*profile["host_menu"])   # the first tap may only wake Main
    else:
        sys.exit("mpc-screen: the main screen's menu icon did not open the INSTRUMENTS screen; nothing more tapped. Screenshot: " + path)
    dev.tap(*profile["edit_button"])
    sleep(3.0)
    view = _wait_view(dev, sleep)
    if not view:
        sys.exit("mpc-screen: EDIT INSTRUMENT was tapped but no plugin page appeared. Screenshot: " + dev.screenshot("mpc-screen-check"))
    return view


def _wait_change(dev, before, sleep):
    """The view after a key tap. The plugin's status follows the screen with a delay of up to a few seconds, and a key tap always
    changes the view (another key, or the next sub-tab), so the old view is not accepted until it has stayed for six polls."""
    view = None
    for _ in range(6):
        _, view = dev.status()
        if view and view != before:
            return view
        sleep(1.0)
    return view


def _wait_view(dev, sleep):
    for _ in range(40):
        _, view = dev.status()
        if view:
            return view
        sleep(1.0)
    return None


def main(argv):
    args = list(argv)
    device_name = os.environ.get("MPC_DEVICE", "k61")
    photo = page = None
    temp = False
    rest = []
    i = 0
    while i < len(args):
        if args[i] in ("--device", "--photo", "--page"):
            if i + 1 >= len(args):
                sys.exit("mpc-screen: %s requires a value" % args[i])
            if args[i] == "--device":
                device_name = args[i + 1]
            elif args[i] == "--page":
                page = args[i + 1]
            else:
                photo = args[i + 1]
            i += 2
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
    if temp and args[0] != "capture":
        sys.exit("mpc-screen: --temp is only available for capture")
    if args[0] == "list":
        for v, name, key, sub in TABS:
            print("%-11s %-9s key %d  sub-tab %d  footer page %d" % (v, name, key + 1, sub + 1, key // 5 + 1))
        return 0
    if not profile["verified"]:
        print("mpc-screen: the %s profile is not verified on the device; check the result on the screenshot" % device_name)
    dev = Device(profile)
    if args[0] == "capture":
        if len(args) < 2 or photo is not None or page is not None:
            sys.exit("usage: mpc-screen.py [--device k61|xl] capture SCREEN [--temp]")
        sys.path.insert(0, str(ROOT / "scripts"))
        from screen_capture import capture
        try:
            capture(dev, device_name, " ".join(args[1:]), temp, TOOLS, SHOT_DIR, navigate, time.sleep)
        except (OSError, ValueError) as error:
            sys.exit(f"mpc-screen: capture failed: {error}")
        return 0
    if args[0] == "status":
        state, view = dev.status()
        if view:
            print("plugin page: %s" % view)
        else:
            selector, path = dev.on_project_selector()
            print("project selector" if selector else "unknown screen (plugin state: %s). Screenshot: %s" % (state, path))
    elif args[0] in ("open", "page"):
        view = navigate(dev, " ".join(args[1:]) if len(args) >= 2 else None)
        if len(args) == 1:
            print("mpc-screen: plugin screen %s" % view)
    elif args[0] == "footer" and len(args) <= 2:
        cells = dev.footer()
        if len(args) == 2:      # tap one footer cell (1..6), only where the screen shows a key or an arrow there
            n = int(args[1]) - 1
            if not 0 <= n < 6 or cells[n] == "empty":
                sys.exit("mpc-screen: footer cell %s shows no key (%s); nothing tapped" % (args[1], " ".join(cells)))
            dev.tap(profile["footer_x"][n], profile["key_y"])
            time.sleep(2.0)
            cells = dev.footer()
        state, view = dev.status()
        print("mpc-screen: footer %s; plugin page: %s" % (" ".join(cells), view or "none (%s)" % state))
    elif args[0] == "tap" and len(args) == 3 and page:
        x, y = int(args[1]), int(args[2])
        _, view = dev.status()
        if page == "list":     # the list panel of the page: the plugin says whether it is up
            list_state = dev.list_state()
            if list_state != "open" and (view or not dev.on_host_choice_popup()):
                sys.exit("mpc-screen: no list panel on screen (the plugin says list: %s): nothing tapped" % list_state)
            if not (0 <= x < 1280 and 0 <= y < 800):
                sys.exit("mpc-screen: the point %d,%d is outside the screen: nothing tapped" % (x, y))
        elif page == "numeric":
            if view or not dev.on_host_numeric_overlay():
                sys.exit("mpc-screen: no XL numeric keypad on screen: nothing tapped")
            if not (0 <= x < 1280 and 0 <= y < 800):
                sys.exit("mpc-screen: the point %d,%d is outside the screen: nothing tapped" % (x, y))
        elif view != resolve(page) or not (0 <= x < 1280 and BODY_Y[0] <= y <= BODY_Y[1]):
            sys.exit("mpc-screen: the plugin shows %s and the point is %d,%d (page body y %d..%d): nothing tapped" % (view or "no page", x, y, *BODY_Y))
        dev.tap(x, y)
        time.sleep(2.0)
        _, view = dev.status()
        print("mpc-screen: tapped %d,%d on %s; plugin page now: %s" % (x, y, page, view or "none"))
    elif args[0] == "photo" and len(args) == 2 and photo is None:
        photo = args[1]
    else:
        sys.exit("usage: mpc-screen.py [--device k61|xl] open [<screen>] [--photo OUT] | capture SCREEN [--temp] | photo OUT | footer [N] | tap X Y --page VIEW | status | list")
    if photo is not None:
        time.sleep(1.0)      # the page settles after the last tap
        try:
            path, note = dev.photo(photo)
        except ValueError as e:
            sys.exit("mpc-screen: no picture: %s" % e)
        print("mpc-screen: photo %s (%s)" % (path, note))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

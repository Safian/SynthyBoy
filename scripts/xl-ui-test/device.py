# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""XL native framebuffer, status and touch adapter. Only the operator-selected XL is contacted."""
import csv
from contextlib import contextmanager, suppress
import gzip
import io
import json
import math
from functools import lru_cache
from pathlib import Path
import re
import runpy
import shlex
import subprocess
from tempfile import TemporaryDirectory
import time

from PIL import Image, ImageChops, ImageOps


@lru_cache(maxsize=1)
def ssh_options():
    """The ssh options of every device connection: scripts/device-env.sh --ssh-options."""
    reader = Path(__file__).resolve().parents[1] / "device-env.sh"
    return tuple(subprocess.check_output(["bash", str(reader), "--ssh-options"], text=True).split())

class Unavailable(Exception):
    """A prerequisite or independent oracle is unavailable."""


class NoOverlayPlane(Unavailable):
    """No active AR24 plane on the selected card."""


class XL:
    card = 0
    footer_profile = "xl"
    rotation = Image.Transpose.ROTATE_90

    def __init__(self, host, tool_dir):
        if not re.fullmatch(r"[A-Za-z0-9_@.:-]+", host) or host.startswith("-"):
            raise ValueError("invalid SSH host")
        self.host = host
        self.control_options = ()
        self.auto_card = True
        self.touch = shlex.quote(tool_dir.rstrip("/") + "/xtouch")
        self.grab = shlex.quote(tool_dir.rstrip("/") + "/drmgrab")
        self.plane_grab = shlex.quote(tool_dir.rstrip("/") + "/pgrab")

    def require_helpers(self, overlay=False):
        tools = [self.touch, self.grab]
        if overlay:
            tools.append(self.plane_grab)
        for tool in tools:
            if self.remote(f"test -x {tool} && printf ok || :") != b"ok":
                raise Unavailable(f"MPC helper {tool} is missing; see the hardware test setup")

    def remote(self, command, timeout=15):
        output = subprocess.run(["ssh", *ssh_options(), *self.control_options, self.host, command],
                                capture_output=True, timeout=timeout)
        if output.returncode:
            raise RuntimeError(f"XL SSH {output.returncode}: {output.stderr.decode(errors='replace')[:500]}")
        return output.stdout

    @contextmanager
    def connection(self):
        """Reuse the SSH connection for the observations in one test run."""
        with TemporaryDirectory(prefix="sb-ui-ssh-", dir="/tmp") as tmp:
            socket = Path(tmp) / "control"
            self.control_options = ("-o", "ControlMaster=auto", "-o", "ControlPersist=30", "-S", str(socket))
            try:
                yield
            finally:
                if socket.exists():
                    with suppress(OSError, subprocess.TimeoutExpired):
                        subprocess.run(["ssh", "-S", str(socket), "-O", "exit", self.host],
                                       capture_output=True, timeout=3)
                self.control_options = ()

    def status(self):
        raw = self.remote("cat /tmp/synthyboy-overlay-status.txt").decode()
        state = dict(line.split(": ", 1) for line in raw.splitlines() if ": " in line)
        if not state.get("view"):
            raise Unavailable("no active SynthyBoy overlay status")
        return state

    def image(self):
        # DRM numbering can change after a restart. Only cache a card after decoding its frame.
        cards = (self.card, 1 - self.card) if self.auto_card and self.card in (0, 1) else (self.card,)
        for card in cards:
            data = gzip.decompress(self.remote(f"{self.grab} /dev/dri/card{card} 2>/dev/null | gzip -1"))
            if data:
                image = self.decode(data).convert("RGB")
                self.card = card
                return image
        raise Unavailable(f"no active MPC framebuffer on DRM cards {cards}")

    @classmethod
    def decode(cls, data):
        header, raw = data.split(b"\n", 1)
        w, h, pitch = map(int, header.split()[:3])
        if (w, h) != (800, 1280) or len(raw) != pitch * h:
            raise Unavailable(f"unexpected XL framebuffer {header!r}")
        return Image.frombytes("RGBA", (w, h), raw, "raw", "BGRA", pitch).transpose(cls.rotation)

    def overlay(self):
        state = self.remote(f"cat /sys/kernel/debug/dri/{self.card}/state").decode()
        planes = [p for p in re.split(r"(?=plane\[\d+\]:)", state) if p.startswith("plane[") and
                  re.search(r"\n\s+fb=[1-9]", p) and re.search(r"\n\s+size=800x1280", p) and
                  re.search(r"\n\s+format=AR24", p)]
        if not planes:
            raise NoOverlayPlane("no active AR24 plane")
        if len(planes) != 1:
            raise Unavailable(f"expected one active AR24 plane, found {len(planes)}")
        plane = int(re.match(r"plane\[(\d+)", planes[0]).group(1))
        return self.decode(gzip.decompress(self.remote(f"{self.plane_grab} /dev/dri/card{self.card} {plane} 2>/dev/null | gzip -1")))

    @staticmethod
    def compose(primary, overlay):
        alpha = overlay.getchannel("A")
        background = Image.composite(Image.new("RGB", primary.size), primary, alpha)
        return ImageChops.add(background, overlay.convert("RGB"))

    def gesture(self, *args, **kwargs):
        self.send_gesture(*args, **kwargs)
        # Legacy adapters without a screen or parameter oracle still depend on this.
        time.sleep(0.45)

    def send_gesture(self, x, y, dx=None, dy=None, duration=350, *, hold=None):
        x, y = int(x), int(y)
        points = [(x, y)] if dx is None else [(x, y), (x + int(dx), y + int(dy))]
        if any(not (0 <= x < 1280 and 0 <= y < 800) for x, y in points):
            raise ValueError(f"touch outside screen {points}")
        args = f"tap {x} {y}" if dx is None else f"drag {x} {y} {points[1][0]} {points[1][1]} {int(duration)}"
        if hold is not None:
            if dx is not None or not isinstance(hold, int) or not 100 <= hold <= 3000:
                raise ValueError("tap hold must be an integer from 100 to 3000 ms")
            args += f" {hold}"
        self.remote(f"{self.touch} {args}")

    def snapshot(self, display=False, *, vst=False, slot=None):
        cmd = r"""set -eu
cd /tmp
lock=synthyboy-xl-ui-dump-lock
mkdir "$lock" || exit 27
request=synthyboy-play-log-dump
output=$request.txt
if test -e "$request"; then rmdir "$lock"; exit 28; fi
had=0
if test -e synthyboy-play-log; then had=1; fi
cleanup() {
 rm -f "$request"
 rm -f "$lock/request"
 if test "$had" = 0; then rm -f synthyboy-play-log; fi
 if test -e "$lock/prior" && test ! -s "$output"; then mv "$lock/prior" "$output"; fi
 rm -f "$lock/prior"
 rmdir "$lock"
}
trap cleanup EXIT
if test -e "$output"; then mv "$output" "$lock/prior"; fi
if test "$mode" = plain; then
 : > "$lock/request"
else
 if test -z "$slot"; then slot=$(sed -n 's/^instance_slot: \([0-9][0-9]*\)$/\1/p' synthyboy-overlay-status.txt); fi
 test -n "$slot" || exit 30
 printf '%s %s\n' "$mode" "$slot" > "$lock/request"
fi
touch synthyboy-play-log
mv "$lock/request" "$request"
for i in $(seq 1 35); do
 if test ! -e "$request" && test -s "$output" && grep -aq '^chunk [0-9]' "$output"; then cat "$output"; exit; fi
 sleep .2
done
exit 29"""
        try:
            mode = "display" if display else "vst" if vst else "plain"
            # A native popup can hide the slot in status. Its opener may pin the known instance.
            pinned = "" if slot is None else str(int(slot))
            payload = self.remote(f"mode={mode}\nslot={pinned}\n" + cmd)
        except RuntimeError as e:
            raise Unavailable(f"engine parameter dump unavailable ({e})") from e
        if not hasattr(self, "_parameter_keys"):
            manifest = Path(__file__).resolve().parents[2] / "docs/params.json"
            self._parameter_keys = [p["key"] for p in json.loads(manifest.read_text())["params"]]
        state = parse_dump(payload, self._parameter_keys)
        if (vst or display) and not state["vst"]:   # the host list is shorter than the engine list: the host hides engine parameters
            raise Unavailable("debug plugin did not return the requested normalized VST snapshot")
        if display and len(state.get("display", {})) != len(state["vst"]):
            raise Unavailable("debug plugin did not return every requested VST display string")
        return state

    def params(self):
        return self.snapshot()["engine"]


class Key61(XL):
    card = 1
    footer_profile = "k61"
    rotation = Image.Transpose.ROTATE_270

    def __init__(self, host, tool_dir="/tmp"):
        super().__init__(host, tool_dir)
        self.touch = shlex.quote(tool_dir.rstrip("/") + "/mtouch")


def parse_dump(payload, expected_keys):
    marker = re.search(rb"^chunk (\d+)\n", payload, re.MULTILINE)
    if not marker or len(payload) - marker.end() != int(marker[1]) + 1 or not payload.endswith(b"\n"):
        raise Unavailable("incomplete engine dump state chunk")
    engine, vst, displays = {}, {}, {}
    for line in payload[:marker.start()].decode().splitlines():
        if line.startswith("display "):
            _, index, value = line.split(" ", 2)
            displays[int(index)] = value
            continue
        fields = line.split()
        if not fields or fields[0] not in ("p", "v"):
            continue
        try:
            index = int(fields[1])
            value = float(fields[-1])
            if not math.isfinite(value):
                raise ValueError("nonfinite value")
            if fields[0] == "p":
                if len(fields) != 4 or index != len(engine) or fields[2] != expected_keys[index]:
                    raise ValueError("parameter index/key mismatch")
                engine[fields[2]] = value
            else:
                if len(fields) != 3 or index != len(vst):
                    raise ValueError("incomplete VST index sequence")
                vst[index] = value
        except (IndexError, ValueError) as error:
            raise Unavailable(f"invalid dump row {line!r}: {error}") from error
    if len(engine) != len(expected_keys):
        raise Unavailable(f"incomplete engine parameter snapshot: {len(engine)}/{len(expected_keys)}")
    return {"engine": engine, "vst": vst, **({"display": displays} if displays else {})}


def recognise_word(image, alphabet=None):
    enlarged = image.convert("L").resize((image.width * (8 if alphabet else 4), image.height * (8 if alphabet else 4)), Image.Resampling.LANCZOS)
    letters = enlarged.point(lambda pixel: 255 if pixel > (90 if alphabet else 110) else 0)
    box = letters.getbbox()
    if not box:
        return ""
    word = ImageOps.expand(ImageOps.invert(letters.crop(box)), border=16 if alphabet else 20, fill=255)
    return " ".join(row["text"] for row in recognise(word, mode=7 if alphabet else 8, alphabet=alphabet) if row["text"].strip())


def recognise(image, mode=11, alphabet=None):
    buf = io.BytesIO()
    image.save(buf, "PNG")
    config = ["-c", "tessedit_char_whitelist=" + alphabet] if alphabet else []
    result = subprocess.run(["tesseract", "stdin", "stdout", "--psm", str(mode), *config, "tsv"], input=buf.getvalue(),
                            capture_output=True, check=True, timeout=12)
    return list(csv.DictReader(io.StringIO(result.stdout.decode()), delimiter="\t"))


ALIASES = [{"PLAY", "MACROS"}, {"OSC", "OSC A", "OSCA", "OSC B", "OSC C", "OSC D", "OSCB", "OSCC", "OSCD", "NOISE"}, {"ENV", "ENV 1", "ENV 2", "ENV 3", "ENV 4", "ENV 5", "ENV 6"},
           {"LFO", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8"}, {"LFO 9", "LFO 10", "RND 1", "RND 2", "RND 3", "RND 4"},
           {"FX"}, {"MIX", "MIXER"}, {"FILTER", "FILTER 1", "FILTER 2", "NOTE", "VELO"}, {"MOD"}, {"MASTER", "TUNING", "VOICE"}]


def footer_labels(image):
    labels = {}
    for word in recognise(image.crop((0, 740, 1280, 799))):
        text = word["text"].strip().upper().strip(":.|")
        for i, names in enumerate(ALIASES):
            if text in names:
                labels[i] = int(word["left"]) + int(word["width"]) // 2
    return labels


def wait_until(read, accept, deadline, error):
    """Read immediately. Only wait between observations that miss the predicate."""
    while True:
        observed = read()
        if accept(observed):
            return observed
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise error(observed)
        time.sleep(min(.1, remaining))


def is_select_drawer(image):
    words = [row["text"].strip().upper() for row in recognise(image.crop((30, 20, 320, 100))) if row["text"].strip()]
    return words == ["SELECT"]


def dismiss_select_drawer(dev, image):
    """Close a confirmed native SELECT drawer by touching outside it."""
    if footer_labels(image) or not is_select_drawer(image):
        return False
    dev.send_gesture(1000, 400)
    wait_until(lambda: footer_labels(dev.image()), bool, time.monotonic() + 4,
               lambda _: Unavailable("the SELECT list did not close"))
    return True


def dismiss_fx_menu(dev, image):
    if footer_labels(image):
        return False
    # The factory picker captures the screen. Its labelled header dismisses it without choosing an effect.
    words = [row["text"].strip().upper() for row in recognise(image.crop((30, 20, 320, 84))) if row["text"].strip()]
    if words != ["FX", "ADD", "EFFECT"]:
        return False
    dev.send_gesture(106, 49)
    wait_until(lambda: footer_labels(dev.image()), bool, time.monotonic() + 4,
               lambda _: Unavailable("FX ADD EFFECT picker did not restore the native editor footer"))
    return True


@lru_cache(maxsize=1)
def screen_workflow():
    skill = Path(__file__).resolve().parents[2] / ".agents/skills/mpc-open-screen/mpc-screen.py"
    return runpy.run_path(str(skill))


def navigate(dev, tabs, target):
    workflow = screen_workflow()
    profile = workflow["PROFILES"][dev.footer_profile]
    wanted = tabs[target]["group"]
    attempts = []
    state = dev.status()
    image = None
    footer_deadline = time.monotonic() + 5

    def visible(status):
        return status.get("state") == "visible" and status["view"] in tabs and status.get("list") != "open"

    def settled(deadline):
        # The status file trails the screen: one read after a tap can still name the page before it, and the next tap would then step past the target.
        last = dev.status()
        while True:
            time.sleep(0.15)
            now = dev.status()
            if visible(now) and now["view"] == last.get("view"):
                return now
            if time.monotonic() >= deadline:
                raise Unavailable(f"the editor view does not settle towards {target}: {last.get('view')}, {now.get('view')}")
            last = now

    def footer_frame(frame):
        return frame.crop((0, 738, 1280, 800)).tobytes()

    for _ in range(18):
        view = state["view"]
        if view in ("fx", "none"):
            image = image or dev.image()
            dismiss = dismiss_fx_menu if view == "fx" else dismiss_select_drawer
            if dismiss(dev, image):
                state = wait_until(dev.status, visible, time.monotonic() + 4,
                                   lambda last: Unavailable(f"no editor view after modal close: {last.get('view')}"))
                image = None
                continue
        if not visible(state):
            raise Unavailable(f"no confirmed editor view before navigation: {view}, list={state.get('list')}")
        if view == target:
            return state
        image = image or dev.image()
        cells = workflow["read_footer"](image, profile)
        keys = [cell for cell, kind in enumerate(cells) if kind in ("key", "active")]
        attempts.append((view, cells))
        if not keys:
            if view != "fx" and dismiss_fx_menu(dev, image):
                state = wait_until(dev.status, visible, time.monotonic() + 4,
                                   lambda last: Unavailable(f"no editor view after FX picker: {last.get('view')}"))
                image = None
                continue
            raise Unavailable(f"no confirmed footer keys; observed {attempts[-1]}")

        arrow = False
        key61_page = len(keys) == 5 and cells.count("arrow") == 1 and dev.footer_profile == "k61"
        if "active" not in cells and not key61_page:
            # A dimmed footer or a different footer page may show keys without an active marker.
            cell = keys[0]
        else:
            if key61_page:
                # The arrow end identifies the bank even during a stale status read.
                groups = dict(enumerate(keys, start=5 if cells[0] == "arrow" else 0))
            else:
                active = cells.index("active")
                first_group = tabs[view]["group"] - active
                groups = {first_group + cell: cell for cell in keys}
            if wanted in groups:
                cell = groups[wanted]
            else:
                arrow = True
                cell = len(cells) - 1 if wanted > max(groups) else 0
                if cells[cell] != "arrow":
                    if time.monotonic() >= footer_deadline:
                        raise Unavailable(f"confirmed footer has no arrow towards {target}; observed {attempts[-1]}")
                    # The host can repaint the active footer before the overlay
                    # reports the new page. Re-read both before sending input.
                    state, image = dev.status(), dev.image()
                    continue

        old_footer = footer_frame(image) if arrow else None
        dev.send_gesture(profile["footer_x"][cell], profile["key_y"])
        deadline = time.monotonic() + 5
        if arrow:
            def changed_page(frame):
                kinds = workflow["read_footer"](frame, profile)
                return any(k in ("key", "active") for k in kinds) and footer_frame(frame) != old_footer
            image = wait_until(dev.image, changed_page, deadline,
                               lambda _: Unavailable(f"footer page did not change towards {target}"))
            state = settled(deadline)
        elif "active" not in cells and not key61_page:
            def read_wake():
                return dev.status(), dev.image()

            def woke(observed):
                status, frame = observed
                return visible(status) and (status["view"] != view or
                       "active" in workflow["read_footer"](frame, profile))

            state, image = wait_until(read_wake, woke, deadline,
                                      lambda _: Unavailable(f"footer did not wake or change from {view}"))
            state = settled(deadline)
        else:
            state = wait_until(dev.status, lambda status: visible(status) and status["view"] != view, deadline,
                               lambda _: Unavailable(f"editor view did not change from {view} towards {target}"))
            state = settled(deadline)
            image = None
        footer_deadline = time.monotonic() + 5
    raise AssertionError(f"failed to enter {target} after {attempts}")

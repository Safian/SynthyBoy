#!/usr/bin/env python3
"""Open a SynthyBoy screen on the MPC Key 61 without blind taps (project skill mpc-open-screen).

  mpc-screen.py open <screen>     open the screen: a view id (osca, filter2, voice) or a tab name ("Osc A", "Filter 2", "Voice");
                                  it opens the test project first if the device shows the project selector
  mpc-screen.py open              only open the test project and wait for the plugin
  mpc-screen.py status            what is on screen: the plugin screen, the project selector, or unknown
  mpc-screen.py list              every screen with its tab name, footer key and sub-tab

Every step is checked: the plugin's own status file (/tmp/synthyboy-overlay-status.txt: `state`, `view`) says which screen is shown,
and the project selector is recognised from a screenshot (compared with select-project-ref.png next to this file). If the device
shows neither (a host dialog, another mode), the tool stops, saves a screenshot and taps nothing.

The table below is the tab list of skin/TUI.json (tabName, fnKeyIndex, fnKeySubIndex); update it in the same change whenever tabs are
added, removed or renamed:
  python3 - <<'PY'
  import re; s=open('skin/TUI.json',encoding='utf-8').read(); i=s.index('"tabs"')
  print(re.findall(r'"tabName": "([^"]*)"[\\s\\S]{0,400}?"fnKeyIndex": (\\d+)[\\s\\S]{0,200}?"fnKeySubIndex": (\\d+)', s[i:]))
  PY
Footer (y 770), two pages of five function keys: page 1 shows keys 1..5 at x 107, 319, 532, 745, 958 and ">" at x 1172;
page 2 shows "<" at x 107 and keys 6..10 at x 319, 532, 745, 958, 1172 (seen on the device, 2026-11-29).
Pressing the key of the shown screen again steps to its next sub-tab.
Device tools (touch injection, screenshot) live outside the repository in MPC_TOOLS (default: the shared .hw-local/mpc-tools).
"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.environ.get("MPC_TOOLS", "/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-tools")
HOST = os.environ.get("K61_HOST", "root@192.168.0.30")
SSH = ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
       "-o", "LogLevel=ERROR", "-o", "ConnectTimeout=8", HOST]
STATUS = "/tmp/synthyboy-overlay-status.txt"
STATUS_MAX_AGE_S = 10     # the plugin rewrites its status file about once a second while it runs
SHOT_DIR = os.environ.get("MPC_SHOT_DIR", os.environ.get("TMPDIR", "/tmp"))
RECENT_PROJECT = (187, 640)     # the first entry of "OPEN A RECENT PROJECT" (Sbtest.xpj on this device)
KEY_Y = 770
FOOTER_X = (107, 319, 532, 745, 958, 1172)   # six footer cells


def key_xy(key):
    """Where function key `key` (0-based) is on its footer page."""
    return (FOOTER_X[key % 5 + (1 if key >= 5 else 0)], KEY_Y)


def page_switch_xy(page):
    """The cell that leaves footer page `page`: ">" on page 0, "<" on page 1."""
    return (FOOTER_X[5], KEY_Y) if page == 0 else (FOOTER_X[0], KEY_Y)

# (view id of the status file, tab name, function key, sub-tab)
TABS = [
    ("play1", "Play", 0, 0), ("macros", "Macros", 0, 1),
    ("osca", "Osc A", 1, 0), ("oscb", "Osc B", 1, 1), ("oscc", "Osc C", 1, 2), ("oscsub", "Sub", 1, 3), ("oscnoise", "Noise", 1, 4),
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
N_PAGES = (N_KEYS + 4) // 5


def dev(cmd):
    return subprocess.run(SSH + [cmd], capture_output=True, text=True).stdout


def tap(x, y):
    dev("/tmp/mtouch tap %d %d" % (x, y))


def status():
    """(state, view) of the plugin, or (None, None) when the plugin shows no page."""
    # the file outlives the app: after a restart it still says what the previous run showed, so its age is checked first
    out = dev("echo age $(( $(date +%%s) - $(stat -c %%Y %s 2>/dev/null || echo 0) )); cat %s 2>/dev/null" % (STATUS, STATUS))
    lines = out.splitlines()
    try:
        age = int(lines[0].split()[1])
    except (IndexError, ValueError):
        age = 1 << 30
    state = view = None
    if age > STATUS_MAX_AGE_S:
        return "stale status file (%d s old)" % age, None
    for line in lines[1:]:
        if line.startswith("state:"):
            state = line.split(":", 1)[1].strip()
        elif line.startswith("view:"):
            view = line.split(":", 1)[1].strip()
    if state is None or not state.startswith("visible") or view in (None, "none"):
        return state, None
    return state, view


def screenshot(name):
    env = dict(os.environ, MPC_SHOT_DIR=SHOT_DIR)
    subprocess.run([os.path.join(TOOLS, "shot.sh"), name], env=env, capture_output=True)
    return os.path.join(SHOT_DIR, name + ".png")


def on_project_selector():
    from PIL import Image, ImageChops, ImageStat
    path = screenshot("mpc-screen-check")
    try:
        got = Image.open(path).convert("RGB").crop((0, 0, 400, 110))
        ref = Image.open(os.path.join(HERE, "select-project-ref.png")).convert("RGB")
    except OSError:
        return False, path
    diff = sum(ImageStat.Stat(ImageChops.difference(got, ref)).mean) / 3.0
    return diff < 10.0, path


def wait_view(seconds):
    end = time.time() + seconds
    while time.time() < end:
        _, view = status()
        if view:
            return view
        time.sleep(1.0)
    return None


def open_project():
    _, view = status()
    if view:
        return view
    selector, path = on_project_selector()
    if not selector:
        sys.exit("mpc-screen: the screen is neither a plugin page nor the project selector; nothing tapped. Screenshot: " + path)
    tap(*RECENT_PROJECT)
    time.sleep(8)
    view = wait_view(40)
    if view:
        return view
    # the project is open but the host shows another page of the track: the footer key of Osc A brings a plugin page
    tap(*key_xy(1))
    view = wait_view(15)
    if not view:
        sys.exit("mpc-screen: the project was tapped but no plugin page appeared. Screenshot: " + screenshot("mpc-screen-check"))
    return view


def resolve(name):
    """A view id or a tab name (any case, spaces ignored) -> the view id."""
    key = name.replace(" ", "").replace("_", "").lower()
    for view, tab, _, _ in TABS:
        if key in (view, tab.replace(" ", "").lower()):
            return view
    sys.exit("mpc-screen: unknown screen %r (see `mpc-screen.py list`)" % name)


def goto(target):
    target = resolve(target)
    view = open_project()
    page = KEY_OF[view] // 5          # the footer page we assume is shown
    for _ in range(40):
        if view == target:
            print("mpc-screen: on %s" % view)
            return
        want = KEY_OF[target]
        if want // 5 != page:
            tap(*page_switch_xy(page))
            page = 1 - page
            time.sleep(1.0)
            continue
        tap(*key_xy(want))
        time.sleep(2.0)
        seen = wait_view(6)
        if not seen:
            sys.exit("mpc-screen: after the tap no plugin page is shown. Screenshot: " + screenshot("mpc-screen-check"))
        if KEY_OF.get(seen) != want:
            # the footer showed the other page of keys than assumed: a key of that page answered, or the tap hit its "<" / ">" cell
            page = KEY_OF[seen] // 5 if seen != view else 1 - page
        view = seen
    sys.exit("mpc-screen: could not reach %s (now on %s). Screenshot: %s" % (target, view, screenshot("mpc-screen-check")))


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return
    if args[0] == "list":
        for v, name, key, sub in TABS:
            print("%-11s %-9s key %d  sub-tab %d  footer page %d" % (v, name, key + 1, sub + 1, key // 5 + 1))
    elif args[0] == "status":
        state, view = status()
        if view:
            print("plugin page: %s" % view)
        else:
            selector, path = on_project_selector()
            print("project selector" if selector else "unknown screen (plugin state: %s). Screenshot: %s" % (state, path))
    elif args[0] == "open" and len(args) == 1:
        print("mpc-screen: plugin screen %s" % open_project())
    elif args[0] in ("open", "page") and len(args) >= 2:
        goto(" ".join(args[1:]))
    else:
        sys.exit("usage: mpc-screen.py open [<screen>] | status | list")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Measure SynthyBoy screen-switch latency on the device itself: tabs AND the sub-tabs inside a tab.

The whole timed loop runs in ONE busybox shell on the device (no SSH round trip in the timing: over Wi-Fi the RTT is ~150 ms and
jitters). It reads the clock from /proc/uptime (10 ms grid, shell builtin `read`, no fork) and polls the plugin status file with `read`
too. A step is: clock, tap on a footer key (the touch injector), poll `view:` until it is one of the views of that key and differs from the
previous view, clock. Pressing the key of the shown tab steps to its next sub-tab (mpc-screen.py), so one pass over a footer page covers
every tab and every sub-tab on it.

Output per step: kind (tab = another key, sub = same key again), the view reached, ms from the start of the tap command, and ms of the
tap command itself (the injector's own time is part of the first number). The status file names the view the plugin has DETECTED on the
host framebuffer (detection grid 100 ms), so this is "tap -> plugin knows the new screen".

  python3 mpc-switch-latency.py [--device k61|xl] [--passes 2] [--pages 1,2] [--raw FILE]
  python3 mpc-switch-latency.py --device xl --between TAB_A,TAB_B --count N     # N switches alternating B, A, B, ... (two tabs on one footer page, different footer keys): the same step, the same table
"""

import argparse
import importlib.util
import os
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "scripts"))
from device_config import lock_name

MPC_SCREEN_PATH = os.path.normpath(os.path.join(HERE, "..", "mpc-open-screen", "mpc-screen.py"))
# the device tools and the device locks: the environment variable MPC_TOOLS, else the workspace store (scripts/workspace_path.py)
LOCK_DIR_BASE = os.environ.get("MPC_TOOLS") or subprocess.check_output(
    [sys.executable, os.path.join(HERE, "..", "..", "..", "scripts", "workspace_path.py"), "mpc-tools"], text=True).strip()
STATUS = "/tmp/synthyboy-overlay-status.txt"

SCRIPT_HEAD = r'''#!/bin/sh
STATUS=@STATUS@
TOUCH=@TOUCH@
trace() { echo "SW $(grep '^switch_' $STATUS | tr '\n' ' ')"; }
# step <x> <y> <prev> <allowed views separated by space>
step() {
  x=$1; y=$2; prev=$3; shift 3
  read t0 _ < /proc/uptime
  $TOUCH tap $x $y
  read t1 _ < /proc/uptime
  v=""; t2=$t1
  while : ; do
    { read _l; read v; } < $STATUS
    v=${v#view: }
    read t2 _ < /proc/uptime
    if [ "$v" != "$prev" ]; then
      for a in "$@"; do [ "$v" = "$a" ] && { echo "STEP $prev $v $t0 $t1 $t2"; LAST=$v; trace; return; }; done
    fi
    d=$(( ${t2%.*}${t2#*.} - ${t0%.*}${t0#*.} ))
    [ $d -gt 500 ] && break
  done
  echo "STEP $prev TIMEOUT:$v $t0 $t1 $t2"; LAST=$v
}
'''


def load_mpc_screen():
    spec = importlib.util.spec_from_file_location("mpc_screen", MPC_SCREEN_PATH)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def page_keys(ms, dev, target_view):
    """Go to a view (safe navigation), read the footer and return {key index: x} of the function keys on this footer page."""
    ms.navigate(dev, target_view)
    deadline = time.monotonic() + 5.0
    while True:
        cells = dev.footer()
        view = dev.status()[1]
        if view == target_view and cells.count("active") == 1:
            break
        if time.monotonic() >= deadline:
            raise SystemExit(f"No stable active footer for {target_view} (view={view}, cells={cells}); measurement skipped")
        time.sleep(0.1)
    act = cells.index("active")
    keys = {}
    for c, name in enumerate(cells):
        if name in ("key", "active"):
            keys[ms.KEY_OF[view] + (c - act)] = dev.profile["footer_x"][c]
    return keys, view


def hundredths(v):
    return int(v.replace(".", ""))


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--device", default="k61", choices=("k61", "xl"))
    ap.add_argument("--passes", type=int, default=2)
    ap.add_argument("--pages", default="1,2", help="footer pages to walk: 1 = keys 1-5, 2 = keys 6-10")
    ap.add_argument("--raw", help="write the raw STEP lines here")
    ap.add_argument("--between", help="TAB_A,TAB_B (tab names or view ids): switch between these two tabs only, starting on A; they must be on one footer page and on different footer keys")
    ap.add_argument("--count", type=int, default=10, help="with --between: the number of switches (default 10)")
    ap.add_argument("--no-lock", action="store_true")
    args = ap.parse_args(argv)

    lock_path = os.path.join(LOCK_DIR_BASE, lock_name(args.device))
    have_lock = False
    if not args.no_lock:
        try:
            os.makedirs(LOCK_DIR_BASE, exist_ok=True)
            os.mkdir(lock_path)
            have_lock = True
        except FileExistsError:
            print("lock busy: %s" % lock_path, file=sys.stderr)
            return 2
    try:
        ms = load_mpc_screen()
        profile = ms.PROFILES[args.device]
        dev = ms.Device(profile)
        touch = profile["touch"][0]
        y = profile["key_y"]

        by_key = {}
        for v, tab, k, sub in ms.TABS:
            by_key.setdefault(k, []).append(v)

        steps_meta, out_all, raw = [], [], ""
        pair = [ms.resolve(v) for v in args.between.split(",")] if args.between else None
        if pair is not None and (len(pair) != 2 or pair[0] == pair[1] or ms.KEY_OF[pair[0]] == ms.KEY_OF[pair[1]]):
            print("--between needs two tabs on different footer keys (the same key steps through sub-tabs)", file=sys.stderr)
            return 2
        for p in ([0] if pair else [int(s) for s in args.pages.split(",")]):
            first = pair[0] if pair else "play1" if p == 1 else "fx"
            keys, view = page_keys(ms, dev, first)
            order = sorted(keys)
            if pair and not all(ms.KEY_OF[v] in keys for v in pair):
                print("%s and %s are not on one footer page" % tuple(pair), file=sys.stderr)
                return 2
            print("footer page %s: keys %s, start view %s" % (p or "of the pair", order, view))
            script = SCRIPT_HEAD.replace("@STATUS@", STATUS).replace("@TOUCH@", touch)
            cur_key, prev = ms.KEY_OF[view], view
            meta = []
            for i in range(args.count if pair else 0):   # --between: one step per switch, the allowed view is the target alone
                target = pair[(i + 1) % 2]
                script += "step %d %d %s %s\n" % (keys[ms.KEY_OF[target]], y, prev, target)
                meta.append(("tab", ms.KEY_OF[target]))
                prev = target
            for _ in range(0 if pair else args.passes):
                for k in order:
                    views = by_key[k]
                    for _i in range(len(views)):
                        kind = "sub" if k == cur_key else "tab"
                        script += "step %d %d %s %s\n" % (keys[k], y, prev, " ".join(views))
                        meta.append((kind, k))
                        prev = views[(views.index(prev) + 1) % len(views)] if (k == cur_key and prev in views) else views[0]
                        cur_key = k
            # a key may remember its last sub-tab: the shell compares with the view it last SAW, not with the planned one
            script = script.replace('prev=$3; shift 3', 'prev=$3; shift 3; [ -n "$LAST" ] && prev=$LAST')
            script += "echo DONE\n"
            r = subprocess.run(dev._argv("sh -s"), input=script, capture_output=True, text=True, timeout=900)
            got = []
            for l in r.stdout.splitlines():
                if l.startswith("STEP"):
                    got.append([l, ""])
                elif l.startswith("SW") and got:
                    got[-1][1] = l
            raw += r.stdout
            if len(got) != len(meta):
                print("warning: page %d: %d steps planned, %d reported\n%s" % (p, len(meta), len(got), r.stderr[-400:]), file=sys.stderr)
            steps_meta += meta[:len(got)]
            out_all += got
        out = out_all
        if args.raw:
            with open(args.raw, "w") as f:
                f.write(raw)

        rows = []
        for (kind, k), (line, sw) in zip(steps_meta, out):
            _, prev, v, t0, t1, t2 = line.split()
            f = {}
            toks = sw.split()[1:]
            for i in range(0, len(toks) - 1, 2):
                f[toks[i].rstrip(":")] = toks[i + 1]
            t0ms = hundredths(t0) * 10
            def rel(key):
                try:
                    val = int(f[key])
                    return val - t0ms if val else -1
                except (KeyError, ValueError):
                    return -1
            rows.append((kind, prev, v, (hundredths(t2) - hundredths(t0)) * 10, (hundredths(t1) - hundredths(t0)) * 10,
                         rel("switch_seen_up_ms"), rel("switch_adopt_up_ms"), rel("switch_visible_up_ms"),
                         f.get("switch_update_ms", "-"), f.get("switch_describe_ms", "-"), f.get("switch_submit_ms", "-")))
        print("%-4s %-10s -> %-10s %7s %6s | %6s %6s %6s | %7s %7s %7s" % ("kind", "from", "to", "ms", "tap", "seen", "adopt", "visibl", "update", "descr", "submit"))
        for r_ in rows:
            kind, prev, v, ms_, tap, seen, adopt, vis, up, de, su = r_
            print("%-4s %-10s -> %-10s %7d %6d | %6d %6d %6d | %7.7s %7.7s %7.7s" % (kind, prev, v, ms_, tap, seen, adopt, vis, up, de, su))
        for kind in ("tab", "sub"):
            vals = [r[3] for r in rows if r[0] == kind and not r[2].startswith("TIMEOUT")]
            if vals:
                vals.sort()
                print("%s: n=%d median %d ms  p90 %d ms  min %d  max %d" % (kind, len(vals), statistics.median(vals), vals[int(len(vals) * 0.9) - 1 if len(vals) > 1 else 0], vals[0], vals[-1]))
        taps = sorted(r[4] for r in rows)
        if taps:
            print("injector alone: median %d ms" % statistics.median(taps))
        return 0
    finally:
        if have_lock and os.path.isdir(lock_path):
            os.rmdir(lock_path)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

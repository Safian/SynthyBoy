#!/usr/bin/env python3
"""Measure SynthyBoy tab-switch latency (tap -> overlay view visible) on MPC Key 61 / XL.

Reuses mpc-open-screen/mpc-screen.py for safe screen verification, project opening,
and footer reading, then times taps over a multiplexed SSH connection without DRM
screenshot overhead.
"""

import argparse
import importlib.util
import os
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MPC_SCREEN_PATH = os.path.normpath(os.path.join(HERE, "..", "mpc-open-screen", "mpc-screen.py"))
LOCK_DIR_BASE = "/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-tools"


def load_mpc_screen():
    spec = importlib.util.spec_from_file_location("mpc_screen", MPC_SCREEN_PATH)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class MuxSession:
    """Persistent SSH ControlMaster session for low-overhead device commands."""

    def __init__(self, host, extra_opts=()):
        self.host = host
        self.sock = f"/tmp/mpc-tab-lat-{os.getpid()}"
        self.base = [
            "ssh",
            "-o", "BatchMode=yes",
            "-o", "StrictHostKeyChecking=no",
            "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR",
            "-o", "ConnectTimeout=8",
            "-o", f"ControlPath={self.sock}",
            *extra_opts,
        ]
        subprocess.run(
            [*self.base, "-o", "ControlMaster=yes", "-o", "ControlPersist=60", "-MNf", self.host],
            check=True,
            capture_output=True,
        )

    def run(self, cmd):
        r = subprocess.run([*self.base, self.host, cmd], capture_output=True, text=True)
        return r.stdout

    def measure_rtt_ms(self, n=5):
        rtts = []
        for _ in range(n):
            t0 = time.monotonic()
            self.run("true")
            rtts.append((time.monotonic() - t0) * 1000.0)
        return statistics.median(rtts)

    def close(self):
        subprocess.run([*self.base, "-O", "exit", self.host], capture_output=True)
        if os.path.exists(self.sock):
            try:
                os.unlink(self.sock)
            except OSError:
                pass


def read_status_mux(mux):
    out = mux.run("grep -E '^(state|view):' /tmp/synthyboy-overlay-status.txt 2>/dev/null || true")
    state = view = ""
    for line in out.splitlines():
        if line.startswith("state:"):
            state = line.split(":", 1)[1].strip()
        elif line.startswith("view:"):
            view = line.split(":", 1)[1].strip()
    return state, view


def ensure_plugin_open(mpc_screen, dev):
    state, view = dev.status()
    if view:
        return state, view
    if dev.on_project_selector():
        x, y = dev.profile["recent_project"]
        dev.tap(x, y)
        view = mpc_screen._wait_view(dev, time.sleep)
        if view:
            return dev.status()
    raise RuntimeError("Device is neither on a plugin page nor on the Select Project screen")


def time_footer_tap(mux, touch_tool, x, y, target_view, timeout_s=10.0):
    t0 = time.monotonic()
    mux.run(f"{touch_tool} tap {x} {y}")
    deadline = t0 + timeout_s
    while time.monotonic() < deadline:
        state, view = read_status_mux(mux)
        if view == target_view and state == "visible":
            return (time.monotonic() - t0) * 1000.0
        time.sleep(0.005)
    return None


def main(argv):
    ap = argparse.ArgumentParser(description="Measure SynthyBoy tab-switch latency on MPC Key 61 / XL")
    ap.add_argument("--device", choices=("k61", "xl"), default=os.environ.get("MPC_DEVICE", "k61"))
    ap.add_argument("--reps", type=int, default=3, help="Repetitions per transition (default: 3)")
    ap.add_argument("--tabs", default="", help="Comma-separated tab names/view ids on the same footer page")
    ap.add_argument("--no-lock", action="store_true", help="Do not acquire/release DEVICE-LOCK")
    args = ap.parse_args(argv)

    lock_name = "DEVICE-LOCK-XL" if args.device == "xl" else "DEVICE-LOCK"
    lock_path = os.path.join(LOCK_DIR_BASE, lock_name)
    have_lock = False
    if not args.no_lock:
        try:
            os.mkdir(lock_path)
            have_lock = True
        except FileExistsError:
            print(f"mpc-tab-latency: lock busy: {lock_path}", file=sys.stderr)
            return 2

    mux = None
    try:
        mpc_screen = load_mpc_screen()
        profile = mpc_screen.PROFILES[args.device]
        dev = mpc_screen.Device(profile)
        extra_opts = ("-o", "PreferredAuthentications=publickey,none") if args.device == "xl" else ()

        state, view = ensure_plugin_open(mpc_screen, dev)
        print(f"device: {args.device} ({profile['host']}), starting on view={view} state={state}")

        # Build fnKeyIndex -> primary (sub==0) (tab_name, view_id) map from mpc_screen.TABS
        primary_by_fn = {}
        for v_id, tab_name, fn, sub in mpc_screen.TABS:
            if sub == 0 and fn not in primary_by_fn:
                primary_by_fn[fn] = (tab_name, v_id)

        # Navigate to Play 1 so we are on footer page 0
        if not args.tabs:
            if view != "play1":
                mpc_screen.navigate(dev, mpc_screen.resolve("play1"))
            cells = dev.footer()
            visible = []
            # On k61 footer page 0: cells 0..4 are keys 0..4 (cell 5 is '>').
            # On xl footer page 0: cells 1..4 are keys 0..3 (cell 0 is '<', cell 5 is '>').
            start_cell = 1 if args.device == "xl" else 0
            for idx in range(start_cell, len(cells)):
                if cells[idx] not in ("active", "key"):
                    continue
                fn = idx - start_cell
                if fn in primary_by_fn:
                    tab_name, v_id = primary_by_fn[fn]
                    visible.append((tab_name, v_id, profile["footer_x"][idx]))
        else:
            wanted = [mpc_screen.resolve(t.strip()) for t in args.tabs.split(",") if t.strip()]
            mpc_screen.navigate(dev, wanted[0])
            cells = dev.footer()
            start_cell = 1 if args.device == "xl" else 0
            max_keys = 4 if args.device == "xl" else 5
            visible = []
            for tab_name, fn, sub, v_id in wanted:
                if sub != 0 or fn >= max_keys or cells[start_cell + fn] not in ("active", "key"):
                    raise RuntimeError(f"Tab '{tab_name}' ({v_id}, fn={fn}, sub={sub}) is not directly on footer page 0: {cells}")
                visible.append((tab_name, v_id, profile["footer_x"][start_cell + fn]))

        if len(visible) < 2:
            raise RuntimeError(f"Need at least 2 visible tabs on footer to measure switches, got: {visible}")

        mux = MuxSession(profile["host"], extra_opts)
        rtt_ms = mux.measure_rtt_ms()
        touch_tool = profile["touch"][0]
        key_y = profile["key_y"]
        print(f"ssh mux median RTT: {rtt_ms:.1f} ms; footer tabs: {[t[0] for t in visible]}")

        # Ensure we are on visible[0] before starting the cycle
        _, cur_view = read_status_mux(mux)
        if cur_view != visible[0][1]:
            time_footer_tap(mux, touch_tool, visible[0][2], key_y, visible[0][1])

        results = {}  # (from_name, to_name) -> [raw_ms, ...]
        for rep in range(args.reps):
            for i in range(len(visible)):
                src_name, _, _ = visible[i]
                dst_name, dst_view, dst_x = visible[(i + 1) % len(visible)]
                dt = time_footer_tap(mux, touch_tool, dst_x, key_y, dst_view)
                key = (src_name, dst_name)
                results.setdefault(key, [])
                if dt is not None:
                    results[key].append(dt)
                else:
                    print(f"  TIMEOUT on {src_name} -> {dst_name} (rep {rep + 1})", file=sys.stderr)
                time.sleep(0.15)  # settle briefly before next tap

        print("\nTab switch latency (tap -> status view=visible, raw ms / minus ~1.5x mux RTT):")
        all_samples = []
        for (src, dst), vals in results.items():
            if not vals:
                print(f"  {src:10s} -> {dst:10s}: TIMEOUT")
                continue
            med = statistics.median(vals)
            mn = min(vals)
            mx = max(vals)
            net_med = max(0.0, med - 1.5 * rtt_ms)
            all_samples.extend(vals)
            print(f"  {src:10s} -> {dst:10s}: median {med:6.1f} ms (net ~{net_med:5.1f} ms)  min {mn:6.1f}  max {mx:6.1f}  n={len(vals)}")

        if all_samples:
            overall_med = statistics.median(all_samples)
            overall_net = max(0.0, overall_med - 1.5 * rtt_ms)
            print(f"\nOverall ({len(all_samples)} switches): median {overall_med:.1f} ms (net ~{overall_net:.1f} ms), min {min(all_samples):.1f} ms, max {max(all_samples):.1f} ms")
        return 0
    finally:
        if mux is not None:
            mux.close()
        if have_lock and os.path.isdir(lock_path):
            os.rmdir(lock_path)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

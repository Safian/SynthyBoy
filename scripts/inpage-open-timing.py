#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/inpage-open-timing.py [--device xl|k61] [--restart] [--runs N] [--out FILE]
Start-up timing of the plugin page with the tools of .agents/skills/mpc-open-screen (device profile, screen recognition). One run:
  (--restart or a repeat: check filmstrip capacity before `systemctl restart acvs`, then wait for the host's project selector; the script saves and closes nothing)
  1. project: the device shows the project selector; in ONE device shell the status file is removed, the first recent project is tapped and the file is polled until the plugin has
     written `open_ms_total` (the plugin is loaded into the project): `project_ms` (10 ms grid, device clock);
  2. page: the host's main screen is recognised, the left menu icon opens INSTRUMENTS (recognised), then in ONE device shell EDIT INSTRUMENT is tapped and the status file is polled until
     it names a view: `page_ms` = tap -> first plugin page (10 ms grid);
  3. 3 s later the plugin's own lines `open_ms_*` of the status file.
Prints one line per run (key=value) and, with --runs N, the median and the spread of project_ms and page_ms. --out FILE appends the lines. The caller holds the device lock. MPC_TOOLS must name the
folder with devices.env when this runs from a worktree. Exit 1 when a step is refused (a screen that is not recognised: nothing is tapped)."""
import argparse
import importlib.util
import os
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location("mpc_screen", os.path.join(HERE, "..", ".agents", "skills", "mpc-open-screen", "mpc-screen.py"))
screen = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(screen)

STATUS = screen.STATUS
NOW = 'now() { read t _ < /proc/uptime; echo $(( ${t%.*}${t#*.} * 10 )); }'
PROJECT_SH = f"""{NOW}
rm -f {STATUS}
a=$(now); $1 tap $2 $3
while : ; do
  grep -q '^open_ms_total:' {STATUS} 2>/dev/null && {{ echo "project_ms=$(( $(now) - a ))"; break; }}
  [ $(( $(now) - a )) -gt 120000 ] && {{ echo project_ms=TIMEOUT; break; }}
done
"""
PAGE_SH = f"""{NOW}
a=$(now); $1 tap $2 $3
while : ; do
  v=$(sed -n 's/^view: //p' {STATUS} 2>/dev/null)
  case $v in ""|none) ;; *) echo "page_ms=$(( $(now) - a )) view=$v"; break ;; esac
  [ $(( $(now) - a )) -gt 60000 ] && {{ echo page_ms=TIMEOUT; break; }}
done
sleep 3
sed -n 's/^\\(open_ms_total_ui\\|open_ms_at_page_seen\\|open_ms_at_views_built\\|open_ms_at_helper_ready\\|open_ms_at_first_frame\\|open_ms_total\\): /\\1=/p' {STATUS} | tr '\\n' ' '
echo
"""


def run_shell(dev, script, *args):
    argv = dev._argv("sh -s -- " + " ".join(str(a) for a in args))
    return subprocess.run(argv, input=script, capture_output=True, text=True).stdout


def wait_for(check, seconds):
    end = time.time() + seconds
    while time.time() < end:
        ok, _ = check()
        if ok:
            return True
        time.sleep(1.5)
    return False


def one_run(dev, restart, device):
    profile = dev.profile
    tool = profile["touch"][0]
    if restart:
        installer = os.path.join(HERE, f"{device}-install.sh")
        if subprocess.run(["bash", installer, "--check-restart"], stdout=sys.stderr).returncode:
            sys.exit("inpage-open-timing: insufficient or unknown filmstrip headroom, host left running")
        dev._ssh("systemctl restart acvs")
        time.sleep(5)
        if not wait_for(dev.on_project_selector, 120):
            sys.exit("inpage-open-timing: no project selector after the restart")
    selector, path = dev.on_project_selector()
    if not selector:
        sys.exit("inpage-open-timing: the device does not show the project selector; nothing tapped. Screenshot: " + path)
    px, py = profile["recent_project"]
    out1 = run_shell(dev, PROJECT_SH, tool, px, py).strip()
    if not wait_for(dev.on_host_main, 90):
        sys.exit("inpage-open-timing: the host's main screen did not appear after the project load; nothing more tapped")
    dev.tap(*profile["host_menu"])
    if not wait_for(dev.on_host_instruments, 20):
        sys.exit("inpage-open-timing: the INSTRUMENTS screen did not open; nothing more tapped")
    ex, ey = profile["edit_button"]
    out2 = run_shell(dev, PAGE_SH, tool, ex, ey).strip()
    return out1, out2


def number(text, key):
    for part in text.split():
        if part.startswith(key + "="):
            try:
                return float(part.split("=", 1)[1])
            except ValueError:
                return None
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--device", choices=("xl", "k61"), default="xl")
    parser.add_argument("--restart", action="store_true")
    parser.add_argument("--runs", type=int, default=1)
    parser.add_argument("--out")
    args = parser.parse_args()
    dev = screen.Device(screen.PROFILES[args.device])
    projects, pages = [], []
    for n in range(args.runs):
        out1, out2 = one_run(dev, args.restart or n > 0, args.device)
        line = f"run {n + 1}: {out1} {out2}"
        print(line, flush=True)
        if args.out:
            with open(args.out, "a", encoding="utf-8") as f:
                f.write(line + "\n")
        for text, key, bucket in ((out1, "project_ms", projects), (out2, "page_ms", pages)):
            value = number(text, key)
            if value is not None:
                bucket.append(value)
    if args.runs > 1:
        for label, values in (("project_ms", projects), ("page_ms", pages)):
            if values:
                ordered = sorted(values)
                print(f"{label}: n={len(values)} median {statistics.median(values):.0f} min {ordered[0]:.0f} max {ordered[-1]:.0f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

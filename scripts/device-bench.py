#!/usr/bin/env python3
# SynthyBoy - device-bench.py: cross build benchmark / test binaries for the MPCs and run them on a device (A/B/A sequences, test reports), under the device lock.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage:
#   device-bench.py build ARCH OUTDIR TARGET... [--jobs N]
#       ARCH arm32 (MPC Key 61) | arm64 (MPC XL). Builds the targets of the current checkout (Release, GNU cross compiler of Debian 12 in Docker, libstdc++ linked
#       statically, glibc dynamic like the plugin) into OUTDIR/ARCH/<target>. Needs `docker`.
#   device-bench.py run DEVICE OUTDIR --bin NAME=FILE... [--content DIR] [--seq LABEL:BIN:ARGS]... [--abba LABEL BIN ROUNDS ARGS_A ARGS_B]... [--env K=V]...
#       DEVICE key61 | xl. Takes the device lock (mkdir DEVICE-LOCK; waits 60 s, up to 15 times), stages the binaries and the preset folder under /tmp/measure-round
#       of the device, runs the sequence in the order given (ARGS is one shell word list; $D is the stage folder, $D/presets the factory presets), writes
#       --abba expands to ROUNDS times A, B, A (the label gets -rN-A1, -rN-B, -rN-A2), run after the --seq items.
#       OUTDIR/LABEL.txt per run, removes the stage and releases the lock, also on failure. Prints one line per run: label, exit code, seconds.
#       Nothing else on the device is touched (no install, no tap, no project).
#   device-bench.py shell DEVICE COMMAND|@FILE
#       One read-only command (or the script FILE, run by sh -s) on the device under the lock (identity probes); its output is printed.
#   device-bench.py summary DIR LABEL...
#       For every --abba LABEL of a run: the median and p99 of the A runs and of the B runs over all rounds (min..max), the difference of the middle values, and whether every A lies on one side of every B.
#   device-bench.py table FILE...
#       The rows of tier_bench outputs: label, profile, load, notes, median %, p99 %, max %, over, validity.
# The device addresses come from scripts/device-env.sh (never printed).
import argparse
import os
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
LOCK = pathlib.Path(os.environ.get("MPC_TOOLS") or ROOT.parent / ".hw-local" / "mpc-tools") / "DEVICE-LOCK"   # a directory in the device tools folder (MPC_TOOLS)
IMAGE = "debian:12-slim@sha256:734a72b3d6142a71993b4bc580ca01d8ca687f77a2c422d96a961d3376b179bc"
STAGE = "/tmp/measure-round"
os.environ.setdefault("MPC_TOOLS", str(LOCK.parent))
SSH = ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null", "-o", "LogLevel=ERROR", "-o", "ConnectTimeout=8"]
BUILD = r'''
set -euo pipefail
case "$ARCH" in
  arm32) TRIPLE=arm-linux-gnueabihf; TOOLCHAIN=/src/cmake/toolchains/armv7-linux-gnueabihf.cmake ;;
  arm64) TRIPLE=aarch64-linux-gnu; TOOLCHAIN=/src/cmake/toolchains/aarch64-linux-gnu.cmake ;;
esac
trap "chown -R $HOST_UID:$HOST_GID /build /out 2>/dev/null || true" EXIT
apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends g++-$TRIPLE gcc-$TRIPLE binutils-$TRIPLE cmake ninja-build make git ca-certificates file >/dev/null
cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG" \
  "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc" -DSYNTHYBOY_BUILD_TESTS=ON -DSYNTHYBOY_BUILD_MPC_SHELL=OFF >/dev/null
for t in $TARGETS; do cmake --build /build --target "$t" --parallel "$JOBS"; done
mkdir -p "/out/$ARCH"
for t in $TARGETS; do f="$(find /build -name "$t" -type f -perm -u+x | head -1)"; cp "$f" "/out/$ARCH/$t"; done
'''


def device_host(device):
    name = {"key61": "MPC_K61_HOST", "xl": "MPC_XL_HOST"}[device]
    return subprocess.check_output(["bash", str(ROOT / "scripts/device-env.sh"), name], text=True).strip()


def ssh_args(device):
    extra = ["-o", "PreferredAuthentications=publickey,none"] if device == "xl" else []
    return SSH + extra + [device_host(device)]


def take_lock():
    for _ in range(15):
        try:
            LOCK.mkdir()
            return
        except FileExistsError:
            time.sleep(60)
    sys.exit("DEVICE-LOCK is held after 15 tries: stop")


def release_lock():
    try:
        LOCK.rmdir()
    except OSError:
        pass


def remote(device, command, stdin=None):
    return subprocess.run(ssh_args(device) + [command], stdin=stdin, capture_output=True, text=False)


def cmd_build(a):
    out = pathlib.Path(a.outdir).resolve()
    out.mkdir(parents=True, exist_ok=True)
    tree = out / ("tree-" + a.arch)
    tree.mkdir(exist_ok=True)
    env = ["-e", "ARCH=" + a.arch, "-e", "TARGETS=" + " ".join(a.targets), "-e", "JOBS=" + str(a.jobs), "-e", "HOST_UID=%d" % os.getuid(), "-e", "HOST_GID=%d" % os.getgid()]
    run = ["docker", "run", "--rm", "-v", f"{ROOT}:/src:ro", "-v", f"{tree}:/build", "-v", f"{out}:/out"] + env + [IMAGE, "bash", "-c", BUILD]
    r = subprocess.run((["bash", os.environ["BUILDSLOT"]] if os.environ.get("BUILDSLOT") else []) + run, capture_output=True, text=True)
    if r.returncode != 0:
        print("\n".join(r.stdout.splitlines()[-40:] + r.stderr.splitlines()[-20:]))
        sys.exit(1)
    print("built %s: %s" % (a.arch, ", ".join(a.targets)))


def cmd_run(a):
    out = pathlib.Path(a.outdir)
    out.mkdir(parents=True, exist_ok=True)
    bins = dict(b.split("=", 1) for b in a.bin)
    content = pathlib.Path(a.content or ROOT / "content")
    take_lock()
    failed = False
    try:
        remote(a.device, f"rm -rf {STAGE}; mkdir -p {STAGE}")
        for name, path in bins.items():
            with open(path, "rb") as f:
                r = remote(a.device, f"cat > {STAGE}/{name} && chmod +x {STAGE}/{name}", stdin=f)
            if r.returncode != 0:
                sys.exit("could not stage " + name)
        tar = subprocess.Popen(["tar", "-C", str(content), "--exclude", "._*", "-cf", "-", "presets", "factory-samples"], stdout=subprocess.PIPE, env={**os.environ, "COPYFILE_DISABLE": "1"})
        r = remote(a.device, f"tar -C {STAGE} -xf - && mkdir -p {STAGE}/content && mv {STAGE}/factory-samples {STAGE}/content/com.safian.synthyboy.factory-samples", stdin=tar.stdout)
        if r.returncode != 0:
            sys.exit("could not stage the presets")
        envs = " ".join(a.env)
        runs = [tuple(item.split(":", 2)) for item in a.seq]
        for label, binary, rounds, args_a, args_b in a.abba:
            for n in range(1, int(rounds) + 1):
                runs += [("%s-r%d-A1" % (label, n), binary, args_a), ("%s-r%d-B" % (label, n), binary, args_b), ("%s-r%d-A2" % (label, n), binary, args_a)]
        for label, binary, args in runs:
            t0 = time.time()
            cmd = f"cd {STAGE} && D={STAGE} SYNTHYBOY_CONTENT_DIR={STAGE}/content {envs} ./{binary} {args.replace('$D', STAGE)}"
            r = remote(a.device, cmd)
            (out / (label + ".txt")).write_bytes(r.stdout + r.stderr)
            print("%s exit %d %.0f s" % (label, r.returncode, time.time() - t0))
            failed = failed or r.returncode != 0
    finally:
        remote(a.device, f"rm -rf {STAGE}")
        release_lock()
    sys.exit(1 if failed else 0)


def cmd_shell(a):
    take_lock()
    try:
        if a.command.startswith("@"):
            with open(a.command[1:], "rb") as f:
                r = remote(a.device, "sh -s", stdin=f)
        else:
            r = remote(a.device, a.command)
        sys.stdout.write(r.stdout.decode(errors="replace") + r.stderr.decode(errors="replace"))
    finally:
        release_lock()
    sys.exit(r.returncode)


ROW = re.compile(r"^(\S.*?)\s{2,}(\S.*?)\s+(\d+)\s+[\d.]+ \|\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+) \|\s+(\d+)")


def cmd_table(a):
    for name in a.files:
        lines = pathlib.Path(name).read_text(errors="replace").splitlines()
        for i, line in enumerate(lines):
            m = ROW.match(line)
            if m:
                health = lines[i + 1].split(",")[-1].strip() if i + 1 < len(lines) and "health:" in lines[i + 1] else "?"
                print("%s | %s | %s | notes %s | median %s | p99 %s | max %s | over %s | %s" % (pathlib.Path(name).stem, m[1], m[2], m[3], m[5], m[6], m[7], m[9], health))


def _values(path):
    for line in pathlib.Path(path).read_text(errors="replace").splitlines():
        m = ROW.match(line)
        if m:
            return float(m[5]), float(m[6])
    return None


def cmd_summary(a):
    import statistics
    for label in a.labels:
        groups = {"A": [], "B": []}
        for f in sorted(pathlib.Path(a.dir).glob(label + "-r*-*.txt")):
            v = _values(f)
            if v:
                groups["B" if f.stem.endswith("-B") else "A"].append(v)
        if not groups["A"] or not groups["B"]:
            print(label + ": no runs")
            continue
        out = []
        for i, name in enumerate(("median", "p99")):
            a_v = [x[i] for x in groups["A"]]
            b_v = [x[i] for x in groups["B"]]
            ma, mb = statistics.median(a_v), statistics.median(b_v)
            sep = "separated" if max(a_v) < min(b_v) or min(a_v) > max(b_v) else "overlap"
            out.append("%s A %.2f..%.2f B %.2f..%.2f (B-A %+.2f pp, %+.1f %%, %s)" % (name, min(a_v), max(a_v), min(b_v), max(b_v), mb - ma, 100.0 * (mb / ma - 1.0), sep))
        print("%s [%d A, %d B]: %s" % (label, len(groups["A"]), len(groups["B"]), "; ".join(out)))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    b = s.add_parser("build")
    b.add_argument("arch", choices=["arm32", "arm64"])
    b.add_argument("outdir")
    b.add_argument("targets", nargs="+")
    b.add_argument("--jobs", type=int, default=4)
    r = s.add_parser("run")
    r.add_argument("device", choices=["key61", "xl"])
    r.add_argument("outdir")
    r.add_argument("--bin", action="append", required=True)
    r.add_argument("--content")
    r.add_argument("--seq", action="append", default=[])
    r.add_argument("--abba", nargs=5, action="append", default=[], metavar=("LABEL", "BIN", "ROUNDS", "ARGS_A", "ARGS_B"))
    r.add_argument("--env", action="append", default=[])
    sh = s.add_parser("shell")
    sh.add_argument("device", choices=["key61", "xl"])
    sh.add_argument("command")
    u = s.add_parser("summary")
    u.add_argument("dir")
    u.add_argument("labels", nargs="+")
    t = s.add_parser("table")
    t.add_argument("files", nargs="+")
    a = p.parse_args()
    {"build": cmd_build, "run": cmd_run, "shell": cmd_shell, "table": cmd_table, "summary": cmd_summary}[a.cmd](a)


if __name__ == "__main__":
    main()

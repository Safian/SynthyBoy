#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: package-open-mpc.py --zips DIR --out DIR --tools OPEN_MPC_TOOLS_DIR [--repo OWNER/NAME]
Repacks the native release archives (SynthyBoy-MPC-<version>-<arch>.zip) with the Open MPC release tool, checks each result
with catalog_check.py and writes OUT/SHA256SUMS over the native and the Open MPC archives. OUT must not exist."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

FOLDER = "Safian - VST - SynthyBoy"
USER_DATA = "Content/SynthyBoy"   # the player's own wavetables and LFO shapes on a device without an SD card: kept on upgrade and removal
ARCHES = {"armv7": "file32", "aarch64": "file64"}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--zips", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--tools", type=Path, required=True)
    ap.add_argument("--repo", default="Safian/SynthyBoy")
    a = ap.parse_args()
    a.out.mkdir(parents=True)
    for arch, key in ARCHES.items():
        found = sorted(a.zips.glob(f"SynthyBoy-MPC-*-{arch}.zip"))
        if len(found) != 1:
            sys.exit(f"{a.zips}: {len(found)} archives for {arch}, expected 1")
        native = found[0]
        version = re.fullmatch(rf"SynthyBoy-MPC-(.+)-{arch}\.zip", native.name)[1]
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(["unzip", "-q", str(native), "-d", tmp], check=True)
            stage = Path(tmp) / FOLDER
            manifest = json.loads((stage / "plugin.json").read_text())
            if manifest["version"] != version:
                sys.exit(f"{native.name}: plugin.json has version {manifest['version']}")
            so = manifest[key]
            uid = manifest["uid"].encode().hex()
            entry = Path(tmp) / "entry.xml"
            entry.write_text(f'<PLUGIN name="SynthyBoy" file="{Path(so).name}" format="VST" category="Synth" manufacturer="Safian" '
                             f'version="{version}" uid="{uid}" isInstrument="1" numInputs="0" numOutputs="2" />\n')
            subprocess.run([sys.executable, str(a.tools / "release.py"), "--so", str(stage / so), "--skin", str(stage), "--entry", str(entry),
                            "--version", version, "--repo", a.repo, "--license", manifest["license"], "--so-path", so,
                            "--user-data", USER_DATA, "-o", str(a.out)], check=True)
        packed = a.out / f"SynthyBoy-{version}-mpc-{arch}.zip"
        subprocess.run([sys.executable, str(a.tools / "catalog_check.py"), str(packed), "--catalog", "--expect-id", "synthyboy",
                        "--expect-repo", a.repo], check=True)
        if zipfile.ZipFile(packed).testzip():
            sys.exit(f"{packed.name}: damaged")
        shutil.copy2(native, a.out / native.name)
    sums = [f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in sorted(a.out.glob("*.zip"))]
    (a.out / "SHA256SUMS").write_text("".join(sums))
    print("".join(sums), end="")


if __name__ == "__main__":
    main()

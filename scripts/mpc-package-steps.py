#!/usr/bin/env python3
# SynthyBoy - the steps of scripts/build-mpc.sh that read or write package files.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: mpc-package-steps.py pack-id CONTENTPACK.json
       mpc-package-steps.py manifest SOURCE_PLUGIN.json PLUGIN_FOLDER [--skin-only]
       mpc-package-steps.py tab-finding TUI.json
       mpc-package-steps.py publish STAGED PUBLISHED PREVIOUS

pack-id      prints the "id" of a content pack manifest.
manifest     writes PLUGIN_FOLDER/plugin.json and version.xml from the committed files next to SOURCE_PLUGIN.json: plugin.json gets "version" and
             "build" from <version>major.minor.patch.build</version> of version.xml and keeps file32 / file64 only for the binaries that exist in
             PLUGIN_FOLDER (a --skin-only folder without any binary keeps both).
tab-finding  prints the validator's tab-count finding when the skin has more tabs than the SDK states and no more than the proven count
             (scripts/validate_synthyboy_skin.py: SDK_MAX_TABS, PROVEN_MAX_TABS); prints nothing otherwise.
publish      replaces the folder PUBLISHED by STAGED under a lock on their parent folder (the old one is moved to PREVIOUS; a failed move puts it back).
Quiet on success; exit 1 with the reason on an error.
"""
import argparse
import fcntl
import json
import os
import re
import sys
from pathlib import Path


def pack_id(args):
    print(json.loads(Path(args.manifest).read_text(encoding="utf-8"))["id"])


def manifest(args):
    source, folder = Path(args.source), Path(args.folder)
    version_xml = source.parent / "version.xml"
    data = json.loads(source.read_text(encoding="utf-8"))
    m = re.search(r"<version>\s*(\d+\.\d+\.\d+)\.(\d+)\s*</version>", version_xml.read_text(encoding="utf-8"))
    if not m:
        sys.exit("mpc-package-steps.py: no <version>major.minor.patch.build</version> in %s" % version_xml)
    data = {k: v for key, value in data.items() for k, v in (
        [("version", m.group(1)), ("build", int(m.group(2))), (key, value)] if key == "description" else [(key, value)])}
    missing = [k for k in ("file32", "file64") if k in data and not (folder / data[k]).is_file()]
    present = [k for k in ("file32", "file64") if k in data and k not in missing]
    if not present and not args.skin_only:
        sys.exit("mpc-package-steps.py: none of the binaries named in %s is in %s" % (source, folder))
    if present:
        for k in missing:
            del data[k]
    (folder / "plugin.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    (folder / "version.xml").write_bytes(version_xml.read_bytes())


def tab_finding(args):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from validate_synthyboy_skin import PROVEN_MAX_TABS, SDK_MAX_TABS

    tabs = json.loads(Path(args.tui).read_text(encoding="utf-8"))["pageData"]["tabs"]
    if SDK_MAX_TABS < len(tabs) <= PROVEN_MAX_TABS:
        print(f"ERROR  TUI.json: {len(tabs)} tabs; at most {SDK_MAX_TABS} are supported")


def publish(args):
    staged, published, previous = Path(args.staged), Path(args.published), Path(args.previous)
    directory = os.open(published.parent, os.O_RDONLY)
    try:
        fcntl.flock(directory, fcntl.LOCK_EX)
        if published.exists():
            published.rename(previous)
        try:
            staged.rename(published)
        except BaseException:
            if previous.exists():
                previous.rename(published)
            raise
    finally:
        os.close(directory)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="step", required=True)
    p = sub.add_parser("pack-id"); p.add_argument("manifest"); p.set_defaults(run=pack_id)
    p = sub.add_parser("manifest"); p.add_argument("source"); p.add_argument("folder"); p.add_argument("--skin-only", action="store_true"); p.set_defaults(run=manifest)
    p = sub.add_parser("tab-finding"); p.add_argument("tui"); p.set_defaults(run=tab_finding)
    p = sub.add_parser("publish"); p.add_argument("staged"); p.add_argument("published"); p.add_argument("previous"); p.set_defaults(run=publish)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()

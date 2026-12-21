# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Shared standalone MPC model defaults and view assignment for all hardware test phases."""
from dataclasses import dataclass
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from device_config import host_key
from device import Key61, XL
from inventory import VIEW_IDS


@dataclass(frozen=True)
class Model:
    adapter: type
    host_setting: str
    mount: str
    elf_machine: int

    @property
    def tui(self):
        return self.mount + "/VST2 Plugins/Safian - VST - SynthyBoy/Plugin Skins/TUI.json"


MODELS = {
    "xl": Model(XL, host_key("xl"), "/nvme", 183),
    "key61": Model(Key61, host_key("key61"), "/sdcard", 40),
}


def add_shard(parser):
    parser.add_argument("--device", choices=MODELS, default="xl")
    parser.add_argument("--drm-card", type=int, help="override the device adapter's DRM card number")
    views = parser.add_mutually_exclusive_group()
    views.add_argument("--view", action="append", choices=VIEW_IDS.values(), help="select an owning view")
    views.add_argument("--all-views", action="store_true", help="include all views on the selected device")
    parser.add_argument("--exclude-view", action="append", choices=VIEW_IDS.values(), help="skip an owning view")


def selected(args, parser):
    default = [v for v in VIEW_IDS.values() if args.all_views or (v == "oscnoise") == (args.device == "key61")]
    chosen = [v for v in VIEW_IDS.values() if v in (args.view or default) and v not in (args.exclude_view or [])]
    if not chosen:
        parser.error("no views remain in the selected shard")
    return chosen


def hardware_device(args, parser):
    model = MODELS[args.device]
    host = args.host
    if not host:
        settings = Path(__file__).resolve().parents[1] / "device-env.sh"
        result = subprocess.run(["bash", str(settings), model.host_setting], capture_output=True, text=True, check=False)
        if result.returncode:
            parser.error(result.stderr.strip() or f"set {model.host_setting} or supply --host")
        host = result.stdout.strip()
    if args.drm_card is not None and args.drm_card < 0:
        parser.error("--drm-card must be non-negative")
    try:
        device = model.adapter(host, args.tool_dir or "/tmp")
    except ValueError as error:
        parser.error(str(error))
    if args.drm_card is not None:
        device.card = args.drm_card
        device.auto_card = False
    return device

#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Write a copy of a .SerumPreset with plain parameters of top-level modules changed.

Usage: scripts/serum-preset-set.py IN.SerumPreset OUT.SerumPreset (MODULE.PARAM=JSON | MODULE:FIELD=JSON) ...
  MODULE is a top-level key (Oscillator0, VoiceFilter0, ...), PARAM a plain parameter name (kParamVolume), JSON its value (0.05, 1, '"Phase48N"'; null removes the parameter); MODULE:FIELD sets a field of the
  module itself (ModSlot35:destModuleTypeString='"FXEQ"', ModSlot35:source=[32,0], ModSlot35:destModuleParamID=1).
  Prints one summary line. Exit 0 / 1.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import ensure_plain, load_preset, save_preset  # noqa: E402


def main() -> int:
    if len(sys.argv) < 4 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) >= 2 and sys.argv[1] in ("-h", "--help") else 1
    prefix, fmt, data = load_preset(Path(sys.argv[1]))
    for item in sys.argv[3:]:
        key, _, value = item.partition("=")
        if ":" in key.split(".")[0]:
            module, _, field = key.partition(":")
            if not isinstance(data.get(module), dict) or not field:
                print(f"no module {module}", file=sys.stderr)
                return 1
            data[module][field] = json.loads(value)
            continue
        module, _, param = key.partition(".")
        if not isinstance(data.get(module), dict) or not param:
            print(f"no module {module}", file=sys.stderr)
            return 1
        val = json.loads(value)
        if val is None:
            ensure_plain(data[module]).pop(param, None)   # null removes the parameter (the source default applies)
        else:
            ensure_plain(data[module])[param] = val
    save_preset(Path(sys.argv[2]), prefix, fmt, data)
    print(f"{sys.argv[2]}: {len(sys.argv) - 3} parameter(s) set")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-param.py EXPRESSION... [--offset] [--list-open]
Pass engine keys such as osc1.level or noise.filter to look up their skin handles.
Also prints, one line per C++ constant expression of the native UI namespace (`kLfoBase + 5`, `kOscSettingsView`), the skin handle `Parameter N` it has on the host list
(components/native/host_params). --offset: the plain value of the expression instead (an offset, an enum value such as `osc::SettingsSubType`, a count);
--list-open: the `ListOpen` handle of the list opener whose Data handle the expression is. Read only; exit 1 with the reason when an expression has no answer."""
import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from components.native.host_params import host_params  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("expressions", nargs="+")
    parser.add_argument("--offset", action="store_true")
    parser.add_argument("--list-open", action="store_true")
    args = parser.parse_args()
    try:
        if args.offset:
            values = host_params.offsets(*args.expressions)
        elif args.list_open:
            values = host_params.list_open(*args.expressions)
        else:
            keys = [name for name in args.expressions if re.fullmatch(r"[a-zA-Z0-9_]+(?:\.[a-zA-Z0-9_]+)+", name)]
            symbols = [name for name in args.expressions if name not in keys]
            values = host_params.engine_parameters(*keys) if keys else {}
            if symbols:
                values.update(host_params.parameters(*symbols))
    except (ValueError, RuntimeError) as error:
        print(f"host-param: {error}", file=sys.stderr)
        return 1
    for expression in args.expressions:
        print(f"{expression}: {values[expression]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

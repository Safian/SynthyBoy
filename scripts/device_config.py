#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Resolve a developer's MPC target without connecting to it."""
import os
from pathlib import Path
import sys
from typing import NamedTuple

from workspace_path import find


class Target(NamedTuple):
    host_key: str
    lock_name: str


TARGETS = {
    "k61": Target("MPC_K61_HOST", "DEVICE-LOCK"),
    "xl": Target("MPC_XL_HOST", "DEVICE-LOCK-XL"),
}


def profile(device):
    return TARGETS["k61" if device == "key61" else device]


def host_key(device):
    return profile(device).host_key


def lock_name(device):
    return profile(device).lock_name


def lock_path(device):
    tools = Path(os.environ.get("MPC_TOOLS") or find("mpc-tools"))
    return tools / lock_name(device)


def address(target):
    key = target if target in {item.host_key for item in TARGETS.values()} else host_key(target)
    value = os.environ.get(key)
    if value is None:
        explicit = os.environ.get("MPC_DEVICES_FILE")
        path = Path(explicit).expanduser() if explicit else Path(os.environ.get("MPC_TOOLS") or find("mpc-tools")) / "devices.env"
        if path.is_file():
            for line in path.read_text(encoding="utf-8").splitlines():
                name, separator, entry = line.partition("=")
                if separator and name.strip() == key:
                    if value is not None:
                        raise ValueError(f"Duplicate {key} in {path}")
                    value = entry.strip()
    if not value:
        raise ValueError(f"Set {key} in the environment or the selected devices.env file")
    if value.startswith("-") or any(c.isspace() for c in value) or value.endswith("@"):
        raise ValueError(f"Invalid SSH destination in {key}")
    return value


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--lock-path":
        try:
            print(lock_path(sys.argv[2]))
        except KeyError:
            sys.exit("Unknown MPC target. Use k61 or xl.")
        except (ValueError, OSError) as exc:
            sys.exit(str(exc))
    elif len(sys.argv) == 2:
        try:
            print(address(sys.argv[1]))
        except KeyError:
            sys.exit("Unknown MPC target. Use k61 or xl.")
        except (ValueError, OSError) as exc:
            sys.exit(str(exc))
    else:
        sys.exit("Expected one MPC target or --lock-path TARGET")

#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# The Key 61 probes must use the same device as their installer and SSH commands.
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd) || exit 1
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" --device k61 "$@"; }

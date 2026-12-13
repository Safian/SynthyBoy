#!/usr/bin/env python3
# SynthyBoy - runs a command while holding exclusive locks on build trees, so two runs never write the same tree.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: tree-lock.py LOCKFILE... -- COMMAND [ARG...]

Takes an exclusive, non-blocking flock on every LOCKFILE (created with its parent folder when missing), then replaces itself with COMMAND: the locks live as long as
COMMAND (and any process that inherits its descriptors) runs and vanish with it, also after a kill. When one lock is already held, nothing runs: the message names
the file and the exit code is 75. Used by scripts/build-mpc.sh (one lock per architecture tree) and shell-mpc/accept.sh (one lock per checkout's accept trees).
"""
import fcntl
import os
import sys


def main(argv):
    if "--help" in argv[:1] or "-h" in argv[:1]:
        print(__doc__.strip())
        return 0
    if "--" not in argv:
        sys.stderr.write("tree-lock: usage: tree-lock.py LOCKFILE... -- COMMAND [ARG...]\n")
        return 2
    split = argv.index("--")
    locks, command = argv[:split], argv[split + 1:]
    if not locks or not command:
        sys.stderr.write("tree-lock: usage: tree-lock.py LOCKFILE... -- COMMAND [ARG...]\n")
        return 2
    for path in locks:
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        fd = os.open(path, os.O_RDWR | os.O_CREAT, 0o644)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            sys.stderr.write(f"tree-lock: another run holds {path}: it builds in the same trees. Wait for it, or give this run trees of its own (build-mpc.sh: --build-dir and --out).\n")
            return 75
        os.set_inheritable(fd, True)
    os.execvp(command[0], command)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

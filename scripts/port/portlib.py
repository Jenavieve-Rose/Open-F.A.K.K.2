# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - helpers for the scripted rewrites in scripts/port.
#
# Each numbered script takes the tree to rewrite (default: game) and must be
# idempotent and deterministic, so scripts/port/run.sh can replay the whole
# series on a pristine copy of vendor/ritual (audit A3.2).
import os
import re
import sys


def tree():
    return sys.argv[1] if len(sys.argv) > 1 else "game"


def sources(root, exts=(".c", ".cpp", ".h")):
    for base, _, files in sorted(os.walk(root)):
        for name in sorted(files):
            if name.endswith(exts):
                yield os.path.join(base, name)


def rewrite(path, func):
    """Apply func(text) -> text; write only on change. Returns True if changed."""
    with open(path, "r", encoding="latin-1", newline="") as f:
        old = f.read()
    new = func(old)
    if new != old:
        with open(path, "w", encoding="latin-1", newline="") as f:
            f.write(new)
        return True
    return False


def report(script, changed):
    print(f"{script}: {len(changed)} files changed")
    for p in changed:
        print(f"  {p}")

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open-F.A.K.K.2 - chunk 9.5: symbolicate a macOS crash report.

macOS writes a crash of the game to ~/Library/Logs/DiagnosticReports as an
.ips file (two JSON documents: a header line, then the report). This reads
it, finds the dSYM for each of the game's images by UUID (the builds that
scripts/build-app.sh kept in ~/Library/Application Support/Open-F.A.K.K.2/
dSYMs, then build/macos-app/dSYMs) and prints each thread's frames with
function, file and line through atos.

    scripts/symbolicate.py ~/Library/Logs/DiagnosticReports/openfakk2-*.ips
    scripts/symbolicate.py --all-threads REPORT.ips
"""
import argparse
import glob
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DSYM_DIRS = [
    os.path.expanduser("~/Library/Application Support/Open-F.A.K.K.2/dSYMs"),
    os.path.join(ROOT, "build", "macos-app", "dSYMs"),
]


def read_report(path):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    header, _, body = text.partition("\n")
    try:
        return json.loads(header), json.loads(body)
    except json.JSONDecodeError:
        sys.exit(f"{path}: not a JSON .ips crash report")


def dsym_index():
    """UUID (upper case) -> DWARF file, from every dSYM found."""
    index = {}
    for top in DSYM_DIRS:
        for dwarf in glob.glob(os.path.join(top, "**", "*.dSYM", "Contents", "Resources", "DWARF", "*"), recursive=True):
            out = subprocess.run(["dwarfdump", "--uuid", dwarf], capture_output=True, text=True).stdout
            for line in out.splitlines():
                parts = line.split()
                if len(parts) >= 2 and parts[0] == "UUID:":
                    index.setdefault(parts[1].upper(), dwarf)
    return index


def symbolicate(dwarf, base, addresses):
    cmd = ["atos", "-o", dwarf, "-arch", "arm64", "-l", hex(base)] + [hex(a) for a in addresses]
    out = subprocess.run(cmd, capture_output=True, text=True).stdout.splitlines()
    return dict(zip(addresses, out)) if len(out) == len(addresses) else {}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("report")
    ap.add_argument("--all-threads", action="store_true", help="print every thread, not only the crashed one")
    args = ap.parse_args()

    header, body = read_report(args.report)
    images = body.get("usedImages", [])
    index = dsym_index()

    threads = body.get("threads", [])
    if not args.all_threads:
        threads = [t for t in threads if t.get("triggered")] or threads[:1]

    # Every frame but the top one (and the one a signal trampoline
    # interrupted) holds a return address, one instruction past the call;
    # it is looked up one byte earlier so the line is the call's.
    def lookup(t, n):
        frames = t.get("frames", [])
        fr = frames[n]
        img = images[fr["imageIndex"]]
        addr = img["base"] + fr["imageOffset"]
        after_trampoline = n > 0 and frames[n - 1].get("symbol") == "_sigtramp"
        return addr if n == 0 or after_trampoline else addr - 1

    # one atos call per image, over every address it holds
    wanted = {}
    for t in threads:
        for n, fr in enumerate(t.get("frames", [])):
            i = fr.get("imageIndex")
            if i is None or i >= len(images):
                continue
            uuid = images[i].get("uuid", "").upper()
            if uuid in index:
                wanted.setdefault(i, set()).add(lookup(t, n))
    names = {}
    for i, addrs in wanted.items():
        img = images[i]
        names.update(symbolicate(index[img["uuid"].upper()], img["base"], sorted(addrs)))

    exc = body.get("exception", {})
    print(f"{header.get('app_name', '?')} {header.get('app_version', '')} ({header.get('bug_type', '')})")
    print(f"Crashed: {exc.get('type', '?')} {exc.get('signal', '')} {exc.get('subtype', '')}".rstrip())
    missing = sorted({images[fr["imageIndex"]].get("name", "?")
                      for t in threads for fr in t.get("frames", [])
                      if fr.get("imageIndex") is not None and fr["imageIndex"] < len(images)
                      and images[fr["imageIndex"]].get("name") in ("openfakk2", "fgame.dylib", "cgame.dylib")
                      and images[fr["imageIndex"]].get("uuid", "").upper() not in index})
    if missing:
        print(f"No dSYM found for: {', '.join(missing)} (built elsewhere, or older than the ten kept builds)")

    for t in threads:
        label = "crashed" if t.get("triggered") else ""
        print(f"\nThread {t.get('id', '?')} {t.get('name', t.get('queue', ''))} {label}".rstrip())
        for n, fr in enumerate(t.get("frames", [])):
            i = fr.get("imageIndex")
            img = images[i] if i is not None and i < len(images) else {}
            addr = img.get("base", 0) + fr.get("imageOffset", 0)
            key = lookup(t, n) if i is not None and i < len(images) else addr
            sym = names.get(key) or fr.get("symbol") or hex(addr)
            if fr.get("symbol") and fr.get("symbolLocation") is not None and key not in names:
                sym += f" + {fr['symbolLocation']}"
            print(f"{n:3d}  {img.get('name', '???'):<24} {sym}")


if __name__ == "__main__":
    main()

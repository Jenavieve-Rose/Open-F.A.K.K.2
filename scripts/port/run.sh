#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - replay the scripted port of Ritual's game code (audit A3.2).
#
#   scripts/port/run.sh DEST [LAST]
#
# Copies vendor/ritual into DEST with 00-import.sh, then applies every
# numbered rewrite in order (up to LAST, e.g. 02, when given). Hand fixes
# (chunk 3.3 onward) are commits, not scripts; `scripts/port/run.sh --check`
# replays the series into a temporary folder and compares it with the tree
# at the tag port-scripted, the last commit made only by these scripts.
set -eu
cd "$(dirname "$0")/../.."

if [ "${1:-}" = "--check" ]; then
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    "$0" "$tmp/game" >/dev/null
    mkdir -p "$tmp/expected"
    git archive port-scripted game/fgame game/cgame game/shared | tar -x -C "$tmp/expected" -f -
    if diff -r "$tmp/game" "$tmp/expected/game" >/dev/null; then
        echo "port scripts reproduce port-scripted"
    else
        diff -rq "$tmp/game" "$tmp/expected/game" | head -20
        echo "port scripts do NOT reproduce port-scripted" >&2
        exit 1
    fi
    exit 0
fi

DEST=${1:?usage: run.sh DEST [LAST]}
LAST=${2:-99}
rm -rf "$DEST"
scripts/port/00-import.sh "$DEST"
for s in scripts/port/[0-9][0-9]-*.py; do
    n=$(basename "$s" | cut -c1-2)
    [ "$n" -gt "$LAST" ] && break
    python3 "$s" "$DEST"
done

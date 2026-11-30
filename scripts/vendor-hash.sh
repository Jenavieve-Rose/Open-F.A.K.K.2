#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Print the tree hash of each pristine copy under vendor/, or with --check,
# compare them against the hashes recorded in docs/UPSTREAM.md.
# Tree hash = SHA-256 of the sorted "sha256  path" list of every file.
set -eu
cd "$(dirname "$0")/.."

treehash() {
    (cd "vendor/$1" && find . -type f ! -name .DS_Store -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256) \
        | shasum -a 256 | cut -c1-64
}

STATUS=0
for d in ritual openmohaa quake3e minimp3 sdl3 zlib vulkan-headers openal-soft; do
    h=$(treehash "$d")
    if [ "${1:-}" = "--check" ]; then
        if grep -q "$h" docs/UPSTREAM.md; then
            printf 'ok:   vendor/%s unchanged\n' "$d"
        else
            printf 'FAIL: vendor/%s differs from docs/UPSTREAM.md (now %s)\n' "$d" "$h"
            STATUS=1
        fi
    else
        printf '%-10s %s\n' "$d" "$h"
    fi
done
exit "$STATUS"

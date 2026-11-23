#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.1: copy Ritual's game code from the pristine
# vendor/ritual into game/ (design doc, phase 3; audit A3.2).
#
#   scripts/port/00-import.sh [DEST]      DEST defaults to game
#
# Layout:
#   game/fgame   the server game module: every source fgame.dsp compiled,
#                plus its headers
#   game/cgame   the client game module: every source cgame.dsp compiled,
#                plus its headers
#   game/shared  one copy of what both modules build: the files that are
#                byte-identical in fgame/ and cgame/ (class, container,
#                listener, str, vector, linklist), the files cgame.dsp took
#                from ../fgame (bg_*, q_*), Ritual's qcommon headers and
#                win32/win_bounds.cpp
#
# Files neither project compiled (fgame: b_files, b_nav, b_navgen, bullet,
# deadbody, fists, testweapon; cgame: cg_class, cg_event, cg_listener,
# cg_syscalls) are copied too, so the tree is complete, but the build lists
# in CMakeLists.txt leave them out as Ritual's projects did. The copy is
# byte for byte; scripts 01 onward make the rewrites, one error class each.
set -eu
cd "$(dirname "$0")/../.."

SRC=vendor/ritual
DEST=${1:-game}

mkdir -p "$DEST/fgame" "$DEST/cgame" "$DEST/shared"

# Byte-identical in both modules (checked below): one copy in shared/.
SHARED_PAIRS="class.cpp class.h container.cpp container.h listener.cpp listener.h str.cpp str.h vector.h"
# cgame.dsp compiled these straight out of ../fgame.
FROM_FGAME="bg_local.h bg_misc.c bg_pmove.c bg_public.h q_math.c q_mathsys.c q_shared.c q_shared.h surfaceflags.h"

for f in $SHARED_PAIRS; do
    cmp -s "$SRC/fgame/$f" "$SRC/cgame/$f" || { echo "00-import: $f differs between fgame and cgame" >&2; exit 1; }
    cp -p "$SRC/fgame/$f" "$DEST/shared/$f"
done
cmp -s "$SRC/fgame/linklist.h" "$SRC/cgame/Linklist.h" || { echo "00-import: linklist.h differs" >&2; exit 1; }
cp -p "$SRC/fgame/linklist.h" "$DEST/shared/linklist.h"

for f in $FROM_FGAME; do
    cp -p "$SRC/fgame/$f" "$DEST/shared/$f"
done
for f in "$SRC"/qcommon/*.h; do
    cp -p "$f" "$DEST/shared/"
done
cp -p "$SRC/win32/win_bounds.cpp" "$DEST/shared/win_bounds.cpp"

is_listed() { # name, list
    for x in $2; do [ "$x" = "$1" ] && return 0; done
    return 1
}

for f in "$SRC"/fgame/*.c "$SRC"/fgame/*.cpp "$SRC"/fgame/*.h; do
    b=$(basename "$f")
    is_listed "$b" "$SHARED_PAIRS linklist.h $FROM_FGAME" && continue
    cp -p "$f" "$DEST/fgame/$b"
done
for f in "$SRC"/cgame/*.c "$SRC"/cgame/*.cpp "$SRC"/cgame/*.h; do
    b=$(basename "$f")
    is_listed "$b" "$SHARED_PAIRS Linklist.h" && continue
    cp -p "$f" "$DEST/cgame/$b"
done

echo "00-import: $(find "$DEST/fgame" "$DEST/cgame" "$DEST/shared" -type f | wc -l | tr -d ' ') files in $DEST"

#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds the pristine openmohaa snapshot in vendor/openmohaa for arm64 (chunk 0.8,
# test T0.7). openmohaa's CMake writes bison output into its source tree, so the
# build works on a copy in build/openmohaa-src; vendor/ is never written to.
#
#   scripts/build-openmohaa.sh            configure and build
#   scripts/build-openmohaa.sh --smoke    also start the dedicated server and check it reaches its console
#
# Needs: brew install cmake ninja bison sdl2 openal-soft
set -eu
cd "$(dirname "$0")/.."

BISON_DIR="$(brew --prefix bison 2>/dev/null || echo /opt/homebrew/opt/bison)/bin"
if ! "$BISON_DIR/bison" --version 2>/dev/null | head -n1 | grep -qE ' 3\.'; then
    echo "Bison 3 not found at $BISON_DIR. Run: brew install bison" >&2
    exit 1
fi

OUT="build/openmohaa"
SRC="build/openmohaa-src"
OPENAL="$(brew --prefix openal-soft 2>/dev/null || echo /opt/homebrew/opt/openal-soft)"
mkdir -p "$SRC"
rsync -a --delete --exclude code/parser/generated vendor/openmohaa/ "$SRC/"

# Apple's OpenAL.framework lacks alext.h; use Homebrew's openal-soft.
cmake -S "$SRC" -B "$OUT" -G Ninja \
    -DOPENAL_INCLUDE_DIR="$OPENAL/include/AL" \
    -DOPENAL_LIBRARY="$OPENAL/lib/libopenal.dylib" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DBISON_EXECUTABLE="$BISON_DIR/bison" \
    -DCMAKE_INSTALL_PREFIX="$PWD/$OUT/install"
cmake --build "$OUT"
cmake --install "$OUT" >/dev/null

if [ "${1:-}" = "--smoke" ]; then
    ./scripts/openmohaa-smoke.sh "$OUT/install"
fi

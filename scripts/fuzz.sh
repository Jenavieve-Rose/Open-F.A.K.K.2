#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Standard audit item S5: fuzz every engine/formats loader for a fixed time
# under AddressSanitizer and UndefinedBehaviorSanitizer. Default 600 s per target.
#
#   scripts/fuzz.sh [seconds]
set -eu
cd "$(dirname "$0")/.."

SECONDS_PER_TARGET="${1:-600}"
OUT="build/fuzz"
mkdir -p "$OUT"

clang++ -std=c++17 -O1 -g -fno-omit-frame-pointer -arch arm64 \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Wall -Wextra -Werror -ffp-contract=off \
    -Iengine/formats/include \
    tests/fuzz/fuzz_formats.cpp engine/formats/src/*.cpp -lz \
    -o "$OUT/fuzz_formats"

STATUS=0
for target in pk3 bsp ftx sav spv ssv; do
    mkdir -p "$OUT/$target"
    if ! "$OUT/fuzz_formats" "$target" "$SECONDS_PER_TARGET" "$OUT/$target"; then
        echo "FAIL: $target crashed; input kept in $OUT/$target" >&2
        STATUS=1
    fi
done
exit "$STATUS"

#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Standard audit item S5: fuzz every engine/formats loader and every engine
# parser of untrusted input (network messages, Huffman packets, text, pk3 zip
# reading) for a fixed time under AddressSanitizer and UndefinedBehaviorSanitizer.
# Default 600 s per target.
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

# The engine core: the same sources as the fakkengine target, without main().
ENGINE_SOURCES=$(find engine/qcommon engine/server engine/null engine/sys \
    \( -name '*.c' -o -name '*.cpp' -o -name '*.m' \) \
    ! -name fakkded_main.c ! -name con_passive.c ! -name null_cm.c ! -name null_server.c ! -name null_sys.c | sort)
ENGINE_OBJ="$OUT/engine-obj"
mkdir -p "$ENGINE_OBJ"
ENGINE_FLAGS="-O1 -g -fno-omit-frame-pointer -arch arm64 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -ffp-contract=off -fno-common -DDEDICATED -DAPP_MODULE -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION \
    -Iengine/qcommon -Iengine/server -Iengine/sys"
OBJS=""
for src in $ENGINE_SOURCES; do
    obj="$ENGINE_OBJ/$(echo "$src" | tr / _).o"
    case "$src" in
        # the engine's own warnings are checked by the Xcode build
        *.c)   clang   -x c -std=gnu17 $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
        *.cpp) clang++ -std=c++17 $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
        *.m)   clang   -x objective-c $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
    esac
    OBJS="$OBJS $obj"
done
clang++ -std=c++17 $ENGINE_FLAGS -Wall -Wextra -Werror -Wno-macro-redefined \
    tests/fuzz/fuzz_engine.cpp $OBJS -lz -framework Cocoa -o "$OUT/fuzz_engine"

STATUS=0
for target in pk3 bsp ftx sav spv ssv; do
    mkdir -p "$OUT/$target"
    if ! "$OUT/fuzz_formats" "$target" "$SECONDS_PER_TARGET" "$OUT/$target"; then
        echo "FAIL: $target crashed; input kept in $OUT/$target" >&2
        STATUS=1
    fi
done
for target in msg huff text zip; do
    mkdir -p "$OUT/engine-$target"
    if ! "$OUT/fuzz_engine" "$target" "$SECONDS_PER_TARGET" "$OUT/engine-$target"; then
        echo "FAIL: engine $target crashed; input kept in $OUT/engine-$target" >&2
        STATUS=1
    fi
done
exit "$STATUS"

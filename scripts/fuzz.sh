#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Standard audit item S5 and test T2.11: fuzz every engine/formats loader and
# every engine parser of untrusted input (network messages, Huffman packets,
# text, pk3 zip reading) for a fixed time under AddressSanitizer and
# UndefinedBehaviorSanitizer. Default 600 s per target. Targets run in
# parallel.
#
#   scripts/fuzz.sh [seconds] [target ...]
set -eu
cd "$(dirname "$0")/.."

OUT="build/fuzz"
mkdir -p "$OUT"

# minimp3 (third-party) with its own warnings off, then the loaders with ours on.
clang -c -O1 -g -fno-omit-frame-pointer -arch arm64 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -w -ffp-contract=off -Ivendor/minimp3 engine/formats/src/minimp3_impl.c -o "$OUT/minimp3_impl.o"
clang++ -std=c++17 -O1 -g -fno-omit-frame-pointer -arch arm64 \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Wall -Wextra -Werror -ffp-contract=off \
    -Iengine/formats/include -Ivendor/minimp3 \
    -x c++ tests/fuzz/fuzz_formats.cpp engine/formats/src/*.cpp -x none -lz \
    "$OUT/minimp3_impl.o" -o "$OUT/fuzz_formats"

# The engine core: the same sources as the fakkengine target, without main().
ENGINE_SOURCES=$(find engine/qcommon engine/server engine/null engine/sys engine/fakkcompat \
    \( -name '*.c' -o -name '*.cpp' -o -name '*.m' \) \
    ! -name fakkded_main.c ! -name con_passive.c ! -name '*win32*' ! -name null_cm.c ! -name null_server.c ! -name null_sys.c \
    ! -name 'fc_cgame*' ! -name openfakk2_main.c ! -name sys_openal.c | sort)
# (fc_cgame*.cpp, openfakk2_main.c and sys_openal.c are the client's: cmake/Client.cmake)
ENGINE_OBJ="$OUT/engine-obj"
mkdir -p "$ENGINE_OBJ"
ENGINE_FLAGS="-O1 -g -fno-omit-frame-pointer -arch arm64 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -ffp-contract=off -fno-common -DDEDICATED -DAPP_MODULE -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION \
    -Iengine/qcommon -Iengine/server -Iengine/sys -Iengine/fakkcompat -Iengine/formats/include -Ivendor/minimp3"
OBJS=""
for src in $ENGINE_SOURCES; do
    obj="$ENGINE_OBJ/$(echo "$src" | tr / _).o"
    case "$src" in
        # the engine's own warnings are checked by the Xcode build
        *.c)   clang   -x c -std=gnu17 $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
        *.cpp) clang++ -std=c++17 $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
        *_gamedata.m) clang -x objective-c -fobjc-arc $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
        *.m)   clang   -x objective-c $ENGINE_FLAGS -w -c "$src" -o "$obj" ;;
    esac
    OBJS="$OBJS $obj"
done
clang++ -std=c++17 $ENGINE_FLAGS -Wall -Wextra -Werror -Wno-macro-redefined \
    tests/fuzz/fuzz_engine.cpp $OBJS engine/formats/src/*.cpp "$OUT/minimp3_impl.o" -lz -framework Cocoa \
    -o "$OUT/fuzz_engine"   # engine/fakkcompat (phase 4) uses engine/formats

SECONDS_PER_TARGET="${1:-600}"
[ $# -gt 0 ] && shift
if [ $# -gt 0 ]; then
    TARGETS="$*"
else
    TARGETS="$("$OUT/fuzz_formats" list) engine-msg engine-huff engine-text engine-zip"
fi

# Every target runs at once, each time-boxed, its output in $OUT/<target>.log.
PIDS=""
for target in $TARGETS; do
    mkdir -p "$OUT/$target"
    case "$target" in
        engine-*) "$OUT/fuzz_engine" "${target#engine-}" "$SECONDS_PER_TARGET" "$OUT/$target" >"$OUT/$target.log" 2>&1 & ;;
        *)        "$OUT/fuzz_formats" "$target" "$SECONDS_PER_TARGET" "$OUT/$target" >"$OUT/$target.log" 2>&1 & ;;
    esac
    PIDS="$PIDS $!:$target"
done

STATUS=0
for item in $PIDS; do
    pid=${item%%:*}
    target=${item#*:}
    if wait "$pid"; then
        printf 'ok:   %s\n' "$(tail -1 "$OUT/$target.log")"
    else
        printf 'FAIL: %s crashed or failed; see %s.log, input kept in %s\n' "$target" "$OUT/$target" "$OUT/$target"
        STATUS=1
    fi
done
exit "$STATUS"

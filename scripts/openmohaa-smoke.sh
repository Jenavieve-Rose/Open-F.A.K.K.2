#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Smoke test for the stock openmohaa arm64 build (test T0.7).
# No Medal of Honor data is needed: a stub default.cfg stands in for it.
#
#   1. omohaaded reaches its console and answers a command typed into it.
#   2. The client starts SDL video (cocoa), the renderer, input and an OpenAL
#      context. It then stops at "Error during initialization" because there
#      are no MOHAA fonts; that is expected and not checked.
#
# Usage: scripts/openmohaa-smoke.sh   (after scripts/build-openmohaa.sh)
set -u
cd "$(dirname "$0")/.."

BIN="build/openmohaa/RelWithDebInfo"
OPENAL="$(brew --prefix openal-soft 2>/dev/null || echo /opt/homebrew/opt/openal-soft)/lib/libopenal.1.dylib"
WORK=$(mktemp -d)
trap '[ "${KEEP:-}" ] || rm -rf "$WORK"' EXIT; echo "work: $WORK"
mkdir -p "$WORK/main"
echo 'echo smoke-default-cfg' > "$WORK/main/default.cfg"
ln -s "$OPENAL" "$WORK/libopenal.1.dylib"     # the client dlopens OpenAL from fs_basepath

FAILED=0
check() {  # check <file> <pattern> <description>
    if grep -q -E -- "$2" "$1"; then printf 'ok:   %s\n' "$3"; else printf 'FAIL: %s\n' "$3"; FAILED=$((FAILED + 1)); fi
}
run_for() {  # run_for <seconds> <command...>: run with a hard time limit
    secs=$1; shift
    perl -e 'alarm shift; exec @ARGV' "$secs" "$@"
}

printf '== dedicated server\n'
lipo "$BIN/omohaaded" -verify_arch arm64 && echo 'ok:   omohaaded has an arm64 slice' || FAILED=$((FAILED + 1))
(sleep 4; echo 'echo smoke-console-alive'; sleep 1; echo quit) \
    | run_for 20 arch -arm64 "$BIN/omohaaded" +set fs_basepath "$WORK" +set fs_homepath "$WORK" \
          +set net_ip 127.0.0.1 +set dedicated 1 > "$WORK/server.txt" 2>&1
check "$WORK/server.txt" 'macosx-arm64'                      "server reports macosx-arm64"
check "$WORK/server.txt" 'Common Initialization Complete'    "server finishes common initialisation"
check "$WORK/server.txt" 'smoke-default-cfg'                 "server executes default.cfg"
check "$WORK/server.txt" '^smoke-console-alive'              "server console answers a typed command"

printf '\n== client\n'
run_for 12 arch -arm64 "$BIN/openmohaa.app/Contents/MacOS/openmohaa" +set fs_basepath "$WORK" \
    +set fs_homepath "$WORK" +set net_ip 127.0.0.1 +set developer 1 > "$WORK/client.txt" 2>&1
check "$WORK/client.txt" 'SDL using driver "cocoa"'          "client starts SDL video (cocoa)"
check "$WORK/client.txt" 'GL_RENDERER: Apple'                "client renderer gets an Apple GPU"
check "$WORK/client.txt" 'SDL_Init\(SDL_INIT_JOYSTICK\) passed' "client starts SDL input"
check "$WORK/client.txt" 'OpenAL: Context created successfully' "client creates an OpenAL context"

printf '\n%d check(s) failed\n' "$FAILED"
exit "$FAILED"

#!/bin/sh
# Mechanical checks for the per-phase code audit (design doc, section 6).
# Covers the scriptable parts of standard audit items S4, S6, S7 and S8, and
# the phase 0 audit items A0.1, A0.2 and A0.4.
# Exit status is the number of failed checks.
set -u
cd "$(dirname "$0")/.."

FAILED=0
SOURCE_DIRS="app engine game tools tests"

section() { printf '\n== %s\n' "$1"; }
fail()    { printf 'FAIL: %s\n' "$1"; FAILED=$((FAILED + 1)); }
pass()    { printf 'ok:   %s\n' "$1"; }

find_sources() {
    find $SOURCE_DIRS -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.m' -o -name '*.mm' \) 2>/dev/null
}

section "S4  64-bit: pointer/integer casts"
HITS=$(find_sources | xargs grep -nE '\((int|unsigned|long|unsigned int|unsigned long|uint32_t|int32_t)\) *\(? *(this|&[A-Za-z_])' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "pointer cast to a 32-bit integer"; else pass "no pointer-to-integer casts"; fi

section "S4  64-bit: 'long' in on-disk structures"
HITS=$(find engine/formats -type f \( -name '*.h' -o -name '*.cpp' \) 2>/dev/null | xargs grep -nwE 'long' 2>/dev/null | grep -v 'long long' || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "'long' used in the file-format layer"; else pass "no 'long' in engine/formats"; fi

section "S6  licence: SPDX header on every source file"
MISSING=""
for f in $(find_sources); do
    case "$f" in game/fgame/*|game/cgame/*|vendor/*) continue ;; esac   # Ritual files keep their original headers
    head -n 3 "$f" | grep -q 'SPDX-License-Identifier' || MISSING="$MISSING $f"
done
if [ -n "$MISSING" ]; then printf '%s\n' $MISSING; fail "source files without an SPDX header"; else pass "all new source files carry an SPDX header"; fi

section "S6  licence: no game data or retail binaries in the tree"
HITS=$(find . -path ./build -prune -o -type f \( -iname '*.pk3' -o -iname '*.exe' -o -iname '*.dll' -o -iname '*.bsp' -o -iname '*.ftx' -o -iname '*.mp3' \) -print 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "retail data or Windows binaries found"; else pass "no retail data in the project tree"; fi

section "S8  hygiene: TODO/FIXME without an issue number"
HITS=$(find_sources | xargs grep -nE '(TODO|FIXME|XXX)' 2>/dev/null | grep -vE '(TODO|FIXME)\(#[0-9]+\)' || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "untracked TODO/FIXME"; else pass "every TODO carries an issue number"; fi

section "S8  hygiene: x86 assembly and Windows-only constructs"
HITS=$(find_sources | xargs grep -nE '__asm|_asm *\{|__declspec|__stdcall|<windows\.h>' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "x86 or Windows-only construct"; else pass "no inline assembly or Win32 constructs"; fi

section "S6  licence: GPL and Ritual licence texts present"
if [ -f COPYING ] && head -n 2 COPYING | grep -q 'Version 2'; then pass "COPYING is GPLv2"; else fail "COPYING (GPLv2) missing at the root"; fi
if [ -f game/LICENSE-ritual.md ]; then pass "Ritual licence under game/"; else fail "Ritual licence text missing under game/"; fi

section "S7  traceability: vendor/ copies are pristine"
if ./scripts/vendor-hash.sh --check; then pass "vendor/ matches docs/UPSTREAM.md"; else fail "vendor/ was edited"; fi

section "A0.2 build flags in project.yml"
for flag in -Wall -Wextra -Wconversion -Wshorten-64-to-32 -Wpointer-to-int-cast -Wint-to-pointer-cast -ffp-contract=off; do
    grep -q -- "$flag" project.yml || fail "project.yml lacks $flag"
done
grep -q 'GCC_TREAT_WARNINGS_AS_ERRORS: YES' project.yml || fail "warnings are not errors"
grep -q 'ARCHS: arm64' project.yml || fail "ARCHS is not arm64"
grep -q 'MACOSX_DEPLOYMENT_TARGET: "14.0"' project.yml || fail "deployment target is not 14.0"
pass "flag check done"

if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    section "A0.4 no retail file tracked by git"
    HITS=$(git ls-files | grep -iE '\.(pk3|exe|dll|bsp|ftx|tik|skb|skd|mp3|sav|ssv)$' || true)
    if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "retail data or Windows binaries tracked"; else pass "git ls-files holds no retail data"; fi

    section "A0.1 project.yml is the only source of truth"
    if command -v xcodegen >/dev/null 2>&1; then
        xcodegen generate --spec project.yml --quiet >/dev/null 2>&1
        if git diff --quiet -- Open-F.A.K.K.2.xcodeproj && [ -z "$(git ls-files --others --exclude-standard -- Open-F.A.K.K.2.xcodeproj)" ]; then
            pass "regenerating the project produces no diff"
        else
            git status --short -- Open-F.A.K.K.2.xcodeproj; fail "generated project differs from the committed one"
        fi
    else
        fail "xcodegen not installed"
    fi
else
    section "A0.1, A0.4"
    fail "not a git checkout"
fi

printf '\n%d check(s) failed\n' "$FAILED"
exit "$FAILED"

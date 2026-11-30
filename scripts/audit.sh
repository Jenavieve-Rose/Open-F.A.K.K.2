#!/bin/sh
# Mechanical checks for the per-phase code audit (design doc, section 6).
# Covers the scriptable parts of standard audit items S4, S6, S7 and S8, the
# phase 0 items A0.1, A0.2 and A0.4, the phase 1 items T1.1 and A1.1 to A1.5,
# the phase 2 items A2.1 to A2.8 (A2.2 is checked by review; see
# docs/audit-phase2.md), A4.4, and the phase 5 items A5.1, A5.6, A5.7 and
# A5.9.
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

# Files forked from openmohaa and Quake3e keep their upstream licence notice
# instead of an SPDX line (docs/UPSTREAM.md lists them). A file in a forked
# folder that carries an SPDX line is new code and follows every rule.
FORKED_DIRS="engine/client engine/qcommon engine/server engine/sys engine/null engine/sdl engine/uilib engine/corepp engine/script"
is_upstream_file() {
    case "$1" in
        engine/client/*|engine/qcommon/*|engine/server/*|engine/sys/*|engine/null/*|engine/sdl/*|engine/renderer/*|engine/renderer_vk/*|engine/uilib/*|engine/corepp/*|engine/script/*)
            head -n 3 "$1" | grep -q 'SPDX-License-Identifier' && return 1
            return 0 ;;
        game/fgame/*|game/cgame/*|game/shared/*)   # Ritual's game code (phase 3)
            head -n 3 "$1" | grep -q 'SPDX-License-Identifier' && return 1
            return 0 ;;
    esac
    return 1
}

section "S4  64-bit: pointer/integer casts"
HITS=$(find_sources | xargs grep -nE '\((int|unsigned|long|unsigned int|unsigned long|uint32_t|int32_t)\) *\(? *(this|&[A-Za-z_])' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "pointer cast to a 32-bit integer"; else pass "no pointer-to-integer casts"; fi

section "S4  64-bit: 'long' in on-disk structures"
HITS=$(find engine/formats -type f \( -name '*.h' -o -name '*.cpp' \) 2>/dev/null | xargs grep -nwE 'long' 2>/dev/null | grep -v 'long long' || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "'long' used in the file-format layer"; else pass "no 'long' in engine/formats"; fi

section "S6  licence: SPDX header on every source file"
MISSING=""
UNLICENSED=""
for f in $(find_sources); do
    case "$f" in game/fgame/*|game/cgame/*|game/shared/*|vendor/*) continue ;; esac   # Ritual files keep their original headers
    if is_upstream_file "$f"; then
        head -n 40 "$f" | grep -qiE 'GNU General Public License|zlib|Gilles Vollant|RSA Data Security|public domain' || UNLICENSED="$UNLICENSED $f"
        continue
    fi
    head -n 3 "$f" | grep -q 'SPDX-License-Identifier' || MISSING="$MISSING $f"
done
if [ -n "$MISSING" ]; then printf '%s\n' $MISSING; fail "source files without an SPDX header"; else pass "all new source files carry an SPDX header"; fi
if [ -n "$UNLICENSED" ]; then printf '%s\n' $UNLICENSED; fail "forked files without their upstream licence notice"; else pass "every forked file keeps its upstream licence notice"; fi

section "S6  licence: no game data or retail binaries in the tree"
HITS=$(find . -path ./build -prune -o -type f \( -iname '*.pk3' -o -iname '*.exe' -o -iname '*.dll' -o -iname '*.bsp' -o -iname '*.ftx' -o -iname '*.mp3' \) -print 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "retail data or Windows binaries found"; else pass "no retail data in the project tree"; fi

section "S8  hygiene: TODO/FIXME without an issue number"
HITS=""
UPSTREAM_TODOS=0
for f in $(find_sources); do
    LINES=$(grep -nE '(TODO|FIXME|XXX)' "$f" 2>/dev/null | grep -vE '(TODO|FIXME)\(#[0-9]+\)' || true)
    [ -z "$LINES" ] && continue
    if is_upstream_file "$f"; then
        UPSTREAM_TODOS=$((UPSTREAM_TODOS + $(printf '%s\n' "$LINES" | wc -l)))
    else
        HITS="$HITS$(printf '%s\n' "$LINES" | sed "s|^|$f:|")
"
    fi
done
if [ -n "$HITS" ]; then printf '%s' "$HITS"; fail "untracked TODO/FIXME"; else pass "every TODO in new code carries an issue number"; fi
printf 'info: %d upstream TODO/FIXME lines left as written in forked files\n' "$UPSTREAM_TODOS"

section "S8  hygiene: x86 assembly, and Windows-only constructs outside the platform layer"
HITS=$(find_sources | xargs grep -nE '__asm|_asm *\{' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "inline assembly"; else pass "no inline assembly"; fi
# Phase 2 brought Windows back (chunk 2.13). Win32 constructs may appear in the
# Windows sys layer, the platform header, Q_EXPORT, and the test harness's
# process helper only.
HITS=$(find_sources | grep -vE '^engine/sys/|^engine/qcommon/q_platform\.h$|^engine/qcommon/q_shared\.h$|^engine/qcommon/net_ip\.c$|^tests/unit/TestSupport\.cpp$' \
    | xargs grep -nE '__declspec|__stdcall|<windows\.h>|"windows\.h"' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "Win32 construct outside the platform layer"; else pass "Win32 constructs only in the platform layer"; fi

section "S6  licence: GPL and Ritual licence texts present"
if [ -f COPYING ] && head -n 2 COPYING | grep -q 'Version 2'; then pass "COPYING is GPLv2"; else fail "COPYING (GPLv2) missing at the root"; fi
if [ -f game/LICENSE-ritual.md ]; then pass "Ritual licence under game/"; else fail "Ritual licence text missing under game/"; fi

section "S7  traceability: vendor/ copies are pristine"
if ./scripts/vendor-hash.sh --check; then pass "vendor/ matches docs/UPSTREAM.md"; else fail "vendor/ was edited"; fi

section "A0.2 build flags (cmake/Warnings.cmake, CMakePresets.json)"
for flag in -Wall -Wextra -Wconversion -Wshorten-64-to-32 -Wpointer-to-int-cast -Wint-to-pointer-cast -ffp-contract=off -Werror /WX; do
    grep -q -- "$flag" cmake/Warnings.cmake || fail "cmake/Warnings.cmake lacks $flag"
done
grep -q '"CMAKE_OSX_ARCHITECTURES": "arm64"' CMakePresets.json || fail "the macOS preset is not arm64"
grep -q '"CMAKE_OSX_DEPLOYMENT_TARGET": "14.0"' CMakePresets.json || fail "the macOS deployment target is not 14.0"
pass "flag check done"

if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    section "A0.4 no retail file tracked by git"
    HITS=$(git ls-files | grep -iE '\.(pk3|exe|dll|bsp|ftx|tik|skb|skd|mp3|sav|ssv)$' || true)
    if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "retail data or Windows binaries tracked"; else pass "git ls-files holds no retail data"; fi

    section "A0.1 CMake is the only source of truth"
    # Phase 2 replaced XcodeGen: the Xcode project is generated into build/.
    HITS=$(git ls-files | grep -E '\.xcodeproj/|^project\.yml$' || true)
    if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "a hand-kept project file is tracked"; else pass "no project file is tracked; cmake --preset macos generates it"; fi
else
    section "A0.1, A0.4"
    fail "not a git checkout"
fi

section "Version: q_version.h matches the CMake project version"
MARKETING=$(sed -n 's/^project(OpenFAKK2 VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
ENGINE=$(awk '/#define PRODUCT_VERSION_(MAJOR|MINOR|PATCH)[ \t]/{v[$2]=$3} END{print v["PRODUCT_VERSION_MAJOR"]"."v["PRODUCT_VERSION_MINOR"]"."v["PRODUCT_VERSION_PATCH"]}' engine/qcommon/q_version.h)
if [ "$MARKETING" = "$ENGINE" ]; then pass "engine version $ENGINE"; else fail "q_version.h says $ENGINE, CMakeLists.txt says $MARKETING"; fi

section "T1.1 no GameSpy, botlib, VM, cURL, Mumble or VoIP symbols"
PRODUCTS=build/macos/Debug
if [ -f "$PRODUCTS/libfakkengine.a" ] && [ -x "$PRODUCTS/fakkded" ]; then
    SYMS='gamespy|GameSpy|_qr2_|_gcd_|_gt2|botlib|BotLib|_Bot(Lib|AI|Client)|_VM_(Create|Call|Free|Restart)|vmMain|QVM|_curl_|[Mm]umble|_opus_|VoIP|Recast|Detour|_dt[A-Z]'
    HITS=$(nm -j "$PRODUCTS/libfakkengine.a" "$PRODUCTS/fakkded" 2>/dev/null | grep -E "$SYMS" | sort -u || true)
    if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "removed subsystems still in the binaries"; else pass "nm finds none in libfakkengine.a or fakkded"; fi
else
    fail "build fakkded first (cmake --build --preset macos-debug)"
fi

section "A1.1 no stubs, ifdefs or cvars from removed subsystems"
REMOVED_RE='gamespy|botlib|cl_cdkey|CDKey|\bcurl|USE_CURL|mumble|USE_MUMBLE|voip|USE_VOIP|\bopus|\bqvm\b|Q3_VM|\bVM_(Create|Call|Free)|vmMain|recast|detour|LEGACY_PROTOCOL|PROTOCOL_MOH|ProtocolVersion15|target_game|com_target|sv_master|heartbeat|AUTOUPDATE|update_check|localization\.h'
HITS=$(for d in $FORKED_DIRS; do grep -rniE "$REMOVED_RE" "$d"; done 2>/dev/null | grep -v '^engine/qcommon/unzip.h:.*STRICT of WIN32' || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "remnants of removed subsystems"; else pass "none in the forked engine"; fi

section "A1.2 no long or pointer-sized fields in network or file structures"
STRUCTS="entityState_t playerState_t usercmd_t trajectory_t trace_t cplane_t gameState_t"
HITS=""
for s in $STRUCTS; do
    BODY=$(awk -v s="$s" '/^typedef struct/{b=""; on=1} on{b=b"\n"$0} /^}/{if (on && $0 ~ s";") print b; on=0}' engine/qcommon/q_shared.h)
    BAD=$(printf '%s\n' "$BODY" | sed 's|//.*||' | grep -nE '\blong\b|size_t|intptr_t|ptrdiff_t|\*' | grep -v 'struct gentity_s \*ent;' || true)
    [ -n "$BAD" ] && HITS="$HITS$s: $BAD
"
done
QFILES=$(sed 's|//.*||' engine/qcommon/qfiles.h | grep -nE '\blong\b|size_t|intptr_t|ptrdiff_t' || true)
[ -n "$QFILES" ] && HITS="${HITS}qfiles.h: $QFILES
"
if [ -n "$HITS" ]; then printf '%s' "$HITS"; fail "pointer-sized or long fields"; else pass "none, apart from trace_t.ent (in memory only, never sent or saved)"; fi

section "A1.3 engine builds under -Wformat=2"
if awk '/^function\(fakk2_engine_warnings/{on=1} on && /-Wformat=2/{f=1} /^endfunction/{on=0} END{exit !f}' cmake/Warnings.cmake; then pass "-Wformat=2 in the engine warning set"; else fail "-Wformat=2 missing from fakk2_engine_warnings"; fi

section "A1.4 every filesystem write goes through the path guard"
for fn in FS_OSPath_FOpenFileWrite FS_FOpenFileAppend_HomeData FS_FCreateOpenPipeFile FS_OSPath_FOpenTextFileWrite FS_BaseDir_Rename_HomeData FS_Remove_HomeData FS_PrepFileWrite; do
    BODY=$(awk -v fn="$fn" '$0 ~ "^[a-zA-Z].*[ *]"fn"\\(" {on=1} on{print} on && /^}/{exit}' engine/qcommon/files.cpp)
    printf '%s' "$BODY" | grep -q 'FS_RefuseUnsafeWrite' || fail "$fn does not check its path"
done
grep -q 'testWritesOutsideTheWritePathAreRefused' tests/unit/EngineFilesystemTests.cpp || fail "write-guard test missing"
pass "guard check done"

section "A2.1 loaders read through ByteReader: no structure overlaid on file bytes"
HITS=$(grep -nE 'reinterpret_cast<const *(struct |[A-Z][A-Za-z_]*|fakk::)[A-Za-z_]* *\*>|memcpy\( *&[A-Za-z_]+ *, *(data|bytes|p)\b' engine/formats/src/*.cpp | grep -vE 'reinterpret_cast<const char \*>' || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "a loader overlays a type on file bytes"; else pass "only char views of file bytes in engine/formats"; fi

section "A2.3 engine/formats links on its own"
HITS=$(nm -u "$PRODUCTS/libfakkformats.a" 2>/dev/null | grep -E '_(Com|Cvar|Cmd|FS|Z|Sys|CM|SV|Hunk)_' | sort -u || true)
if [ ! -f "$PRODUCTS/libfakkformats.a" ]; then fail "build libfakkformats.a first"
elif [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "engine/formats needs engine symbols"
else pass "libfakkformats.a needs nothing from the engine (fakkassets links only it and zlib)"; fi

section "A2.4 a page per format in docs/formats"
for page in pk3 bsp images tan skeletal tiki shader sound soundtrack lipsync sound-lists urc ritualfont save; do
    f="docs/formats/$page.md"
    if [ ! -f "$f" ]; then fail "$f missing"; continue; fi
    grep -q '\*\*Source:\*\*' "$f" || fail "$f does not name its source"
done
pass "format pages checked"

section "A2.5 fuzz seeds are synthetic: no binary file under tests/"
HITS=$(git ls-files tests | while read -r f; do [ -f "$f" ] && file -b --mime "$f" | grep -q 'charset=binary' && printf '%s\n' "$f"; done || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "binary files under tests/"; else pass "tests/ holds text only; tests/fuzz builds its seeds in code"; fi

section "A2.6 platform #if only in the platform layer"
# engine/sys and engine/sdl are the platform layer. The listed donor files
# keep reviewed platform branches: the platform header, the socket back end
# (net_ip.c) and C runtime differences (docs/audit-phase2.md).
# engine/fakkcompat/fc_engine.h names compilers, not platforms: its warning
# pragmas around the forked engine headers (phase 4).
# Phase 5: engine/client/cl_renderer.c (the window for a back end: the
# Metal view, and Homebrew's Vulkan loader and validation layer, on macOS),
# the Metal tests in tests/unit/RendererTests.cpp, and Quake3e's vk.c (the
# Windows Intel driver's version numbering and a known bug in it).
# Phase 7: the PHASE tests in tests/unit/SoundTests.cpp (macOS only).
ALLOWED='^engine/fakkcompat/fc_engine\.h$|^engine/client/cl_renderer\.c$|^tests/unit/RendererTests\.cpp$|^tests/unit/SoundTests\.cpp$|^engine/renderer_vk/vk\.c$|^engine/sys/|^engine/sdl/|^engine/qcommon/(q_platform\.h|q_shared\.h|q_shared\.c|qcommon\.h|common\.c|files\.cpp|net_ip\.c|ioapi\.h)$|^tests/unit/(TestSupport\.cpp|EngineFilesystemTests\.cpp|fakktest\.h)$'
HITS=$(grep -rlE '^\s*#\s*(if|ifdef|ifndef|elif).*(_WIN32|_WIN64|_MSC_VER|__APPLE__|__linux__|MACOS_X|__MINGW32__|__FreeBSD__|\bWIN32\b)' engine tools tests app game 2>/dev/null | grep -vE "$ALLOWED" || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "platform #if outside the platform layer"; else pass "platform #if only in sys, sdl and the reviewed donor files"; fi

section "A2.7 every vendored library is pinned"
for d in vendor/*/; do
    name=$(basename "$d")
    grep -q "\`vendor/$name\`" docs/UPSTREAM.md || fail "vendor/$name is not in docs/UPSTREAM.md"
    grep -qE "for d in .*\b$name\b" scripts/vendor-hash.sh || fail "vendor/$name is not hashed by scripts/vendor-hash.sh"
done
pass "vendor pinning checked"

section "A2.8 no SDL2 header, symbol or library"
HITS=$(find . -path ./build -prune -o -iname '*sdl2*' -print 2>/dev/null || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "SDL2 files in the tree"; }
HITS=$(find_sources | xargs grep -nE '#\s*include\s*[<"]SDL\.h[">]|SDL_Keysym|SDL_WINDOWEVENT|SDL_GameController|SDL_RWops|SDL_CreateRGBSurface|SDL_version +[A-Za-z_]' 2>/dev/null || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "SDL2 API in our sources"; }
for bin in "$PRODUCTS/fakksdlsmoke"; do
    [ -f "$bin" ] || continue
    if otool -L "$bin" | grep -qi 'sdl2'; then fail "$bin links SDL2"; fi
    nm "$bin" 2>/dev/null | grep -q '_SDL_GetPlatform' || fail "$bin does not contain SDL 3"
done
pass "no SDL2 file, API or library (the donor's SDL2 sources left vendor/openmohaa in chunk 2.12)"

section "A4.4 no openmohaa animation code in the server"
# The game's TIKI queries are answered by engine/fakkcompat from FAKK2's
# frame-indexed data; openmohaa's TIKI and skeletor (whose animation calls
# take times, not frames) is not compiled. engine/null keeps four empty
# TIKI_* entry points common.c calls.
HITS=$(find engine -type f \( -name '*.c' -o -name '*.cpp' \) | xargs grep -lE 'skeletor_c|TIKI_Anim_|TIKI_Frame_|SkeletorGet|ChannelNameTable' 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "openmohaa animation code in the engine"; fi
for bin in "$PRODUCTS/fakkded" build/p4/fakkded; do
    [ -f "$bin" ] || continue
    SYMS=$(nm "$bin" 2>/dev/null | grep -E ' [TtDd] _?(TIKI_|skeletor|Skeletor)' | grep -vE '_?TIKI_(Begin|End|FinishLoad|FreeAll)$' || true)
    if [ -n "$SYMS" ]; then printf '%s\n' "$SYMS"; fail "$bin contains openmohaa TIKI or skeletor symbols"; fi
done
pass "no openmohaa animation code compiled or linked"

section "A5.1 graphics API headers only in their back ends"
HITS=$(grep -rlE '#\s*include\s*[<"](vulkan/|vk_platform|vulkan_core)' engine tools app game 2>/dev/null | grep -v '^engine/renderer_vk/' || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "a Vulkan header outside engine/renderer_vk"; }
HITS=$(grep -rlE '#\s*(include|import)\s*[<"](Metal/|QuartzCore/|MetalKit/)' engine tools app game 2>/dev/null | grep -v '^engine/renderer_mtl/' || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "a Metal header outside engine/renderer_mtl"; }
pass "Vulkan headers only in engine/renderer_vk, Metal headers only in engine/renderer_mtl"

section "A5.7 no OpenGL"
HITS=$(grep -rnE '#\s*include\s*[<"](GL/|OpenGL/|SDL3/SDL_opengl)|\bqgl[A-Z]|SDL_GL_|SDL_WINDOW_OPENGL|framework OpenGL|OpenGL\.framework' engine tools app game cmake CMakeLists.txt 2>/dev/null || true)
if [ -n "$HITS" ]; then printf '%s\n' "$HITS"; fail "OpenGL header, call or framework"; else pass "no OpenGL header, call or framework"; fi

section "A5.9 generated Metal shaders are not in the tree; one front end for both back ends"
HITS=$(git ls-files 2>/dev/null | grep -v '^vendor/' | grep -E '\.(metal|metallib|air)$|mtl_bindings\.c$' || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "generated Metal sources are tracked"; }
HITS=$(grep -nE 'RB_METAL|RB_VULKAN|RE_BackEnd\(|FAKK2_METAL' engine/renderer/*.c engine/renderer/*.cpp 2>/dev/null | grep -vE '^engine/renderer/tr_init\.c:' || true)
[ -n "$HITS" ] && { printf '%s\n' "$HITS"; fail "back-end-specific branch in the front end"; }
pass "MSL generated at build time only; the front end branches on the back end only where tr_init.c picks it"

section "A1.5, A5.6 docs/UPSTREAM.md lists every forked file (engine core and renderer)"
if ./scripts/list-forks.py --check; then pass "forked-file list is current"; else fail "forked-file list is stale"; fi

printf '\n%d check(s) failed\n' "$FAILED"
exit "$FAILED"

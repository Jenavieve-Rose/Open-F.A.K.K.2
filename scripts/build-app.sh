#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 9.4: build the game on this Mac.
#
# Open-F.A.K.K.2 ships as source only: each player builds their own copy.
# This script checks the tools, builds Release with the macos-app preset,
# and leaves the self-contained, ad-hoc-signed Open-F.A.K.K.2.app in
# build/macos-app, then shows it in Finder: drag it to Applications (or
# anywhere) yourself. The script never puts anything in Applications.
#
#   scripts/build-app.sh                  check, build, show the app in Finder
#   scripts/build-app.sh --install-deps   first run `brew install` for what is missing
#   scripts/build-app.sh --no-open        build only, without opening Finder
#
# Saves, settings and the copied game files live in
# ~/Library/Application Support/Open-F.A.K.K.2, so rebuilding and replacing
# the app keeps them. Each build's debug symbols are kept there too (dSYMs/),
# and the game's session log is in ~/Library/Logs/Open-F.A.K.K.2.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OPEN=1
INSTALL_DEPS=0
APP_NAME="Open-F.A.K.K.2.app"
BREW_PACKAGES=(cmake ninja glslang spirv-tools spirv-cross vulkan-headers vulkan-loader molten-vk openal-soft)

while [ $# -gt 0 ]; do
    case "$1" in
        --install-deps) INSTALL_DEPS=1 ;;
        --no-open) OPEN=0 ;;
        -h|--help) sed -n '3,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "build-app: unknown option $1 (try --help)" >&2; exit 2 ;;
    esac
    shift
done

say()  { printf '\033[1m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[31mbuild-app: %s\033[0m\n' "$*" >&2; exit 1; }

# --- checks -------------------------------------------------------------------

say "Checking this Mac"
[ "$(uname -s)" = Darwin ] || fail "this script builds the macOS app; see README.md for other systems"
[ "$(uname -m)" = arm64 ] || fail "Open-F.A.K.K.2 builds for Apple Silicon (arm64) only"
major="$(sw_vers -productVersion | cut -d. -f1)"
[ "$major" -ge 14 ] || fail "macOS 14 or later is needed (this is $(sw_vers -productVersion))"

xcode-select -p >/dev/null 2>&1 || fail "no developer tools: install Xcode from the App Store, then run: xcode-select --install"
xcrun -sdk macosx metal --version >/dev/null 2>&1 ||
    fail "the Metal shader compiler is missing: install Xcode (not only the command-line tools), then run: xcodebuild -downloadComponent MetalToolchain"

command -v brew >/dev/null 2>&1 || fail "Homebrew is needed for the build tools and libraries: see https://brew.sh"
missing=()
for pkg in "${BREW_PACKAGES[@]}"; do
    brew list --versions "$pkg" >/dev/null 2>&1 || missing+=("$pkg")
done
if [ ${#missing[@]} -gt 0 ]; then
    if [ "$INSTALL_DEPS" = 1 ]; then
        say "Installing ${missing[*]}"
        brew install "${missing[@]}"
    else
        fail "missing Homebrew packages: ${missing[*]}
  install them with:  brew install ${missing[*]}
  or run this script with --install-deps"
    fi
fi
export PATH="$(brew --prefix)/bin:$PATH"

# --- build --------------------------------------------------------------------

cd "$ROOT"
say "Configuring (build/macos-app)"
cmake --preset macos-app >/dev/null
say "Building; the first build takes a few minutes"
cmake --build --preset macos-app

APP="$ROOT/build/macos-app/openfakk2.app"
[ -d "$APP/Contents/Frameworks" ] || fail "the app was built without its libraries; see the warnings above"
codesign --verify --deep --strict "$APP" || fail "the app's signature does not verify"
say "Built $APP"

# Keep this build's dSYMs, so a crash report from it can be symbolicated
# later with scripts/symbolicate.py; the ten newest builds are kept.
if [ -d "$ROOT/build/macos-app/dSYMs" ]; then
    archive="$HOME/Library/Application Support/Open-F.A.K.K.2/dSYMs"
    version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")"
    commit="$(git -C "$ROOT" describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown)"
    stamp="$(date +%Y%m%d-%H%M%S)"
    mkdir -p "$archive"
    ditto "$ROOT/build/macos-app/dSYMs" "$archive/$stamp-$version-$commit"
    ls -1d "$archive"/*/ 2>/dev/null | sort -r | tail -n +11 | while read -r old; do rm -rf "$old"; done
    say "Kept the debug symbols in $archive/$stamp-$version-$commit"
fi

# --- the app ------------------------------------------------------------------

# The player's copy, under the name it should have in Applications; it stays
# in the build folder until the player moves it.
FINAL="$ROOT/build/macos-app/$APP_NAME"
rm -rf "$FINAL"
ditto "$APP" "$FINAL"
say "Ready: $FINAL"
echo "Drag Open-F.A.K.K.2 to your Applications folder (or anywhere you like), then open it."
echo "To update later, build again and replace the old copy; saves and settings are kept."
[ "$OPEN" = 1 ] && open -R "$FINAL"
exit 0

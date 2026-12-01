#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 9.4: build the game on this Mac and install it.
#
# Open-F.A.K.K.2 ships as source only: each player builds their own copy.
# This script checks the tools, builds Release with the macos-app preset,
# and copies the self-contained, ad-hoc-signed app to ~/Applications.
#
#   scripts/build-app.sh                  check, build, install
#   scripts/build-app.sh --install-deps   first run `brew install` for what is missing
#   scripts/build-app.sh --no-install     build only (build/macos-app/openfakk2.app)
#   scripts/build-app.sh --dest DIR       install into DIR instead of ~/Applications
#
# Saves, settings and the copied game files live in
# ~/Library/Application Support/Open-F.A.K.K.2, so rebuilding and replacing
# the app keeps them. Each build's debug symbols are kept there too (dSYMs/),
# and the game's session log is in ~/Library/Logs/Open-F.A.K.K.2.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$HOME/Applications"
INSTALL=1
INSTALL_DEPS=0
APP_NAME="Open-F.A.K.K.2.app"
BUNDLE_ID="org.openfakk2.openfakk2"
BREW_PACKAGES=(cmake ninja glslang spirv-tools spirv-cross vulkan-headers vulkan-loader molten-vk openal-soft)

while [ $# -gt 0 ]; do
    case "$1" in
        --install-deps) INSTALL_DEPS=1 ;;
        --no-install) INSTALL=0 ;;
        --dest) DEST="${2:?--dest needs a folder}"; shift ;;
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

[ "$INSTALL" = 1 ] || exit 0

# --- install ------------------------------------------------------------------

mkdir -p "$DEST"
target="$DEST/$APP_NAME"
if [ -e "$target" ]; then
    # replace only an earlier Open-F.A.K.K.2, never some other app
    old_id="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$target/Contents/Info.plist" 2>/dev/null || true)"
    [ "$old_id" = "$BUNDLE_ID" ] || fail "$target exists and is not Open-F.A.K.K.2; move it aside first"
    if pgrep -f "$target/Contents/MacOS/" >/dev/null 2>&1; then
        fail "Open-F.A.K.K.2 is running; quit it first"
    fi
    say "Replacing the earlier build in $DEST"
    rm -rf "$target"
fi
ditto "$APP" "$target"
say "Installed $target"
echo "Open it from $DEST, or run:  open \"$target\""

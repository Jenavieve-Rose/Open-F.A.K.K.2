#!/bin/sh
# Generates the Xcode project from CMake into build/macos/OpenFAKK2.xcodeproj.
# (Phases 0 and 1 used XcodeGen and project.yml; CMake replaced both in
# chunk 2.11.)
set -eu
cd "$(dirname "$0")/.."
exec cmake --preset macos

#!/bin/sh
# Regenerates Open-F.A.K.K.2.xcodeproj from project.yml.
# Requires XcodeGen:  brew install xcodegen
set -eu
cd "$(dirname "$0")/.."
exec xcodegen generate --spec project.yml

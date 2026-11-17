#!/bin/sh
# Runs the Open-F.A.K.K.2 test suite. Used at every phase gate.
#
#   scripts/run-tests.sh              plain Debug run
#   scripts/run-tests.sh --sanitize   AddressSanitizer + UndefinedBehaviorSanitizer (audit item S3)
#   scripts/run-tests.sh --analyze    Clang static analyzer (audit item S2)
#
# Retail-data tests look for "Heavy Metal - FAKK 2/fakk" beside this project.
# Point them elsewhere with:  FAKK2_DATA_DIR=/path/to/fakk scripts/run-tests.sh
set -eu
cd "$(dirname "$0")/.."

SCHEME="Open-F.A.K.K.2"
PROJECT="Open-F.A.K.K.2.xcodeproj"
DERIVED="build/DerivedData"
MODE="${1:-}"

if [ ! -d "$PROJECT" ]; then
    ./scripts/gen-xcodeproj.sh
fi

# xcodebuild forwards TEST_RUNNER_<NAME> to the test process as <NAME>.
if [ -n "${FAKK2_DATA_DIR:-}" ]; then
    export TEST_RUNNER_FAKK2_DATA_DIR="$FAKK2_DATA_DIR"
fi

case "$MODE" in
    "")
        exec xcodebuild test -project "$PROJECT" -scheme "$SCHEME" \
            -destination "platform=macOS,arch=arm64" -derivedDataPath "$DERIVED"
        ;;
    --sanitize)
        exec xcodebuild test -project "$PROJECT" -scheme "$SCHEME" \
            -destination "platform=macOS,arch=arm64" -derivedDataPath "$DERIVED-sanitized" \
            -enableAddressSanitizer YES -enableUndefinedBehaviorSanitizer YES
        ;;
    --analyze)
        exec xcodebuild analyze -project "$PROJECT" -scheme "$SCHEME" \
            -destination "platform=macOS,arch=arm64" -derivedDataPath "$DERIVED-analyze"
        ;;
    *)
        echo "usage: $0 [--sanitize | --analyze]" >&2
        exit 2
        ;;
esac

#!/usr/bin/env bash
# Build De-EsserCIX29 (VST3) on Linux and install it into ~/.vst3
#
#   ./build_linux.sh                  Release build + install to ~/.vst3
#   ./build_linux.sh --deps           also apt-install the build dependencies (sudo)
#   ./build_linux.sh --debug          Debug build
#   ./build_linux.sh --no-install     build only
#   ./build_linux.sh --tests          also build + run the headless tests (needs xvfb-run for the UI test)
#   JUCE_SOURCE_DIR=/path/to/JUCE ./build_linux.sh    use a local JUCE checkout instead of fetching it
#   VST3_DIR=/some/dir ./build_linux.sh               install somewhere else
set -euo pipefail

cd "$(dirname "$0")"

BUILD_TYPE=Release
INSTALL=1
DEPS=0
TESTS=OFF
for arg in "$@"; do
    case "$arg" in
        --deps)       DEPS=1 ;;
        --debug)      BUILD_TYPE=Debug ;;
        --no-install) INSTALL=0 ;;
        --tests)      TESTS=ON ;;
        -h|--help)    sed -n '2,12p' "$0"; exit 0 ;;
        *) echo "unknown option: $arg"; exit 1 ;;
    esac
done

if [[ $DEPS == 1 ]]; then
    sudo apt-get update
    sudo apt-get install -y build-essential cmake ninja-build git pkg-config \
        libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev \
        libxinerama-dev libxcursor-dev libxi-dev libxext-dev libgl1-mesa-dev
fi

GENERATOR=()
if command -v ninja >/dev/null 2>&1; then GENERATOR=(-G Ninja); fi

BUILD_DIR="build-linux"
cmake -S . -B "$BUILD_DIR" "${GENERATOR[@]}" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DDEESSER_BUILD_TESTS="$TESTS" \
    ${JUCE_SOURCE_DIR:+-DJUCE_SOURCE_DIR="$JUCE_SOURCE_DIR"}

cmake --build "$BUILD_DIR" --config "$BUILD_TYPE" --parallel "$(nproc)"

BUNDLE="$BUILD_DIR/DeEsserCIX29_artefacts/$BUILD_TYPE/VST3/De-EsserCIX29.vst3"
echo "Built: $BUNDLE"

if [[ $TESTS == ON ]]; then
    RUN=()
    if [[ -z "${DISPLAY:-}" ]] && command -v xvfb-run >/dev/null 2>&1; then RUN=(xvfb-run -a); fi
    "${RUN[@]}" "$BUILD_DIR/DeEsserTestHost_artefacts/$BUILD_TYPE/DeEsserTestHost" "$BUNDLE"
    "${RUN[@]}" "$BUILD_DIR/DeEsserInProcessTest_artefacts/$BUILD_TYPE/DeEsserInProcessTest" "$BUILD_DIR/ui.png"
fi

if [[ $INSTALL == 1 ]]; then
    DEST="${VST3_DIR:-$HOME/.vst3}"
    mkdir -p "$DEST"
    rm -rf "$DEST/De-EsserCIX29.vst3"
    cp -r "$BUNDLE" "$DEST/"
    echo "Installed to $DEST/De-EsserCIX29.vst3"
fi

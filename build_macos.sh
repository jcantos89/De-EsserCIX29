#!/usr/bin/env bash
# Build De-EsserCIX29 (VST3) on macOS as a universal binary (arm64 + x86_64).
#
#   ./build_macos.sh                 Release build, ad-hoc signed, installed to ~/Library/Audio/Plug-Ins/VST3
#   ./build_macos.sh --xcode         use the Xcode generator instead of Ninja / Makefiles
#   ./build_macos.sh --no-install    build only
#   ./build_macos.sh --arch arm64    single architecture
#   CODESIGN_IDENTITY="Developer ID Application: Name (TEAMID)" ./build_macos.sh
#                                    sign with a real identity (hardened runtime, ready for notarisation)
#   JUCE_SOURCE_DIR=/path/to/JUCE ./build_macos.sh
set -euo pipefail

cd "$(dirname "$0")"

INSTALL=1
ARCHS="arm64;x86_64"
GENERATOR=()
if command -v ninja >/dev/null 2>&1; then GENERATOR=(-G Ninja); fi

while [[ $# -gt 0 ]]; do
    case "$1" in
        --xcode)      GENERATOR=(-G Xcode) ;;
        --no-install) INSTALL=0 ;;
        --arch)       shift; ARCHS="$1" ;;
        -h|--help)    sed -n '2,11p' "$0"; exit 0 ;;
        *) echo "unknown option: $1"; exit 1 ;;
    esac
    shift
done

BUILD_DIR="build-macos"
cmake -S . -B "$BUILD_DIR" "${GENERATOR[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$ARCHS" \
    ${JUCE_SOURCE_DIR:+-DJUCE_SOURCE_DIR="$JUCE_SOURCE_DIR"}

cmake --build "$BUILD_DIR" --config Release --parallel "$(sysctl -n hw.ncpu)"

BUNDLE="$BUILD_DIR/DeEsserCIX29_artefacts/Release/VST3/De-EsserCIX29.vst3"
echo "Built: $BUNDLE"
lipo -info "$BUNDLE/Contents/MacOS/De-EsserCIX29" || true

# Code signing: ad-hoc by default, or a real identity for distribution.
IDENTITY="${CODESIGN_IDENTITY:--}"
if [[ "$IDENTITY" == "-" ]]; then
    codesign --force --deep --sign - "$BUNDLE"
else
    codesign --force --deep --options runtime --timestamp --sign "$IDENTITY" "$BUNDLE"
fi
codesign --verify --verbose "$BUNDLE"

if [[ $INSTALL == 1 ]]; then
    DEST="$HOME/Library/Audio/Plug-Ins/VST3"
    mkdir -p "$DEST"
    rm -rf "$DEST/De-EsserCIX29.vst3"
    cp -R "$BUNDLE" "$DEST/"
    echo "Installed to $DEST/De-EsserCIX29.vst3"
fi

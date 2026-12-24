#!/bin/bash
# Builds Qbot and installs it for this user. Needs Xcode or its command line tools.
# Usage: ./build_mac.sh            build and install
#        ./build_mac.sh --no-install
set -euo pipefail
cd "$(dirname "$0")"
WORK="${QBOT_BUILD_DIR:-$HOME/Library/Caches/QbotBuild}"       # outside the project, so the folder stays clean
mkdir -p "$WORK"
CMAKE="$(command -v cmake || true)"
[ -z "$CMAKE" ] && [ -x /Applications/CMake.app/Contents/bin/cmake ] && CMAKE=/Applications/CMake.app/Contents/bin/cmake
if [ -z "$CMAKE" ]; then
    V=3.31.6; D="$WORK/cmake-$V-macos-universal"
    if [ ! -d "$D" ]; then
        echo "Fetching CMake $V from Kitware"
        curl -fL "https://github.com/Kitware/CMake/releases/download/v$V/cmake-$V-macos-universal.tar.gz" | tar xz -C "$WORK"
    fi
    CMAKE="$D/CMake.app/Contents/bin/cmake"
fi
"$CMAKE" -S . -B "$WORK/build" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
"$CMAKE" --build "$WORK/build" --target Qbot_VST3 -j "$(sysctl -n hw.ncpu)"
OUT="$WORK/build/Qbot_artefacts/Release/VST3/Qbot.vst3"
codesign --force --deep --sign - "$OUT"
codesign --verify --deep --strict "$OUT"
lipo -info "$OUT/Contents/MacOS/Qbot"
if [ "${1:-}" != "--no-install" ]; then
    DEST="$HOME/Library/Audio/Plug-Ins/VST3"; mkdir -p "$DEST"
    rm -rf "$DEST/Qbot.vst3"; cp -R "$OUT" "$DEST/"
    echo "Installed: $DEST/Qbot.vst3"
fi

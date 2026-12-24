#!/bin/sh
# Builds the engine natively on macOS with clang and SDL2 (docs/macos.md).
#   sh tools/build-mac.sh [-t [filter]]   builds into .local/build-mac and .local/bin-mac; -t then runs startopia_test
# The game folder holds the installation in app/: STARTOPIA_GAME_DIR, else .local/game, else ~/Games/startopia. Without
# game data the cases that need it are skipped. Nothing shows a window, takes the focus or makes a sound.
# ANVIL_DIR=<path> builds against a local checkout of anvil. Needs: brew install cmake sdl2.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-mac"
bin="$root/.local/bin-mac"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "$(sysctl -n hw.ncpu)"
mkdir -p "$bin"
# A new file each time: macOS kills a signed program that was overwritten in place.
rm -f "$bin/startopia" "$bin/startopia_test"
cp "$build/bin/startopia" "$build/bin/startopia_test" "$bin/"
if [ "${1:-}" = "-t" ]; then
  game=${STARTOPIA_GAME_DIR:-}
  [ -n "$game" ] || game="$root/.local/game"
  [ -d "$game" ] || game="$HOME/Games/startopia"
  STARTOPIA_BACKGROUND=1 "$bin/startopia_test" "$game" ${2:+"$2"}
fi

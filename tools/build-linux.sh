#!/bin/sh
# Builds engine, launcher and tests natively on Linux with SDL2 (docs/linux.md), the counterpart of tools/build-mac.sh.
#   sh tools/build-linux.sh [-t [filter]]   builds into .local/build-linux and .local/bin-linux; -t then runs
#                                           startopia_test
# The game folder holds the installation in app/: STARTOPIA_GAME_DIR, else .local/game, else ~/Games/startopia. Without
# game data the cases that need it are skipped. Nothing shows a window, takes the focus or makes a sound.
# ANVIL_DIR=<path> builds against a local checkout of anvil. JOBS=<n>: compilers at once, else all processors.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-linux"
bin="$root/.local/bin-linux"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "${JOBS:-$(nproc)}"
mkdir -p "$bin"
# A program that runs keeps its old file.
cp --remove-destination "$build/bin/startopia" "$build/bin/re-startopia-launcher" "$build/bin/startopia_test" "$bin/"
if [ "${1:-}" = "-t" ]; then
  game=${STARTOPIA_GAME_DIR:-}
  [ -n "$game" ] || game="$root/.local/game"
  [ -d "$game" ] || game="$HOME/Games/startopia"
  STARTOPIA_BACKGROUND=1 SDL_AUDIODRIVER=dummy "$bin/startopia_test" "$game" ${2:+"$2"}
fi

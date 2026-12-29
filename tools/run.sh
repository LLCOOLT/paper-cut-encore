#!/bin/sh
# Runs the game under the debugger for a while and prints where it stopped.
# usage: run.sh [SECONDS] [LINES]   PCE_ROM is the folder of your own copy's files.
# The screenshots go to a new folder in local/shots for each run.
cd "$(dirname "$0")/.." && . tools/env.sh
: "${PCE_ROM:?set PCE_ROM to the folder with the game files}"
export PCE_ROM PCE_SAVE="${PCE_SAVE:-$PWD/local/save}" PCE_SHADERS="${PCE_SHADERS:-$PWD/local/shaders}"
export PCE_WATCH=1 PCE_SCREENSHOTS="$PWD/local/shots/$(date +%d-%H%M%S)"
[ -n "$PCE_VALIDATION" ] && export VK_LAYER_PATH="$PCE_VULKAN/Bin"
mkdir -p local/save "$PCE_SCREENSHOTS"
timeout "${1:-40}" "$PCE_MINGW/bin/lldb.exe" -b -o run -k 'bt 25' -k 'register read' -k quit -- build-win/paper-cut-encore.exe > local/run.log 2>&1
code=$?
grep -avE '^\(lldb\)|^ +[a-z0-9]+ = |ShadowPlay' local/run.log | cut -c1-260 | tail -"${2:-45}"
echo "exit $code; $(ls "$PCE_SCREENSHOTS" | wc -l) screenshots in $PCE_SCREENSHOTS"

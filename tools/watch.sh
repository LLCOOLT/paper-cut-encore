#!/bin/sh
# Runs the game freely for a while, then attaches the debugger, prints every thread's stack and ends the game.
# usage: watch.sh [SECONDS] [LOG_LINES]   PCE_ROM is the folder of your own copy's files.
cd "$(dirname "$0")/.." && . tools/env.sh
: "${PCE_ROM:?set PCE_ROM to the folder with the game files}"
export PCE_ROM PCE_SAVE="${PCE_SAVE:-$PWD/local/save}" PCE_SHADERS="${PCE_SHADERS:-$PWD/local/shaders}"
export PCE_WATCH=1 PCE_SCREENSHOTS="$PWD/local/shots/$(date +%d-%H%M%S)" PCE_LOG="$PWD/local/game.log" PCE_DUMP="$PWD/local/crash-$(date +%d-%H%M%S).dmp"
[ -n "$PCE_VALIDATION" ] && export VK_LAYER_PATH="$PCE_VULKAN/Bin"
mkdir -p local/save "$PCE_SCREENSHOTS"
build-win/paper-cut-encore.exe &
pid=$!
i=0
while [ $i -lt "${1:-30}" ] && kill -0 $pid 2>/dev/null; do sleep 1; i=$((i + 1)); done
if kill -0 $pid 2>/dev/null; then
    timeout 60 "$PCE_MINGW/bin/lldb.exe" -b -p "$(cat /proc/$pid/winpid)" -o 'bt all' -o 'process kill' > local/stacks.txt 2>&1
    echo "still running after $i s; stacks in local/stacks.txt"
else
    wait $pid; echo "ended after $i s with code $?"
    if [ -f "$PCE_DUMP" ]; then
        timeout 100 "$PCE_MINGW/bin/lldb.exe" -b -o "target create build-win/paper-cut-encore.exe -c $(cygpath -m "$PCE_DUMP")" -o 'bt 30' \
            -o 'disassemble -c 6' -o 'register read' > local/stacks.txt 2>&1
        grep -a 'frame #\|->\|stop reason' local/stacks.txt | cut -c1-200
    fi
fi
tail -"${2:-40}" local/game.log | cut -c1-260
echo "$(ls "$PCE_SCREENSHOTS" | wc -l) screenshots in $PCE_SCREENSHOTS"

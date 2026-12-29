#!/bin/sh
# Builds and runs the test of the window's dialogs.
cd "$(dirname "$0")/../.." && . tools/env.sh && mkdir -p build-host-window &&
"$PCE_MINGW/bin/x86_64-w64-mingw32-clang++" -std=c++17 -static -Isdk/include tests/host_window/test.cpp host/src/window.cpp \
    -luser32 -lgdi32 -o build-host-window/test.exe && build-host-window/test.exe

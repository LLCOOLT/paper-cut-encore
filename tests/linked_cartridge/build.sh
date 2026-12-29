#!/bin/sh
# Builds and runs the test of the cartridge reader. It needs no game files.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-C:/tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
mkdir -p build-cartridge
$CXX -std=gnu++17 -O1 -g -Wall -Wextra -static -Ifeatures features/linked_cartridge/cartridge.cpp features/linked_cartridge/sprites.cpp \
    tests/linked_cartridge/test.cpp -o build-cartridge/test.exe
[ "$1" = build ] || ./build-cartridge/test.exe

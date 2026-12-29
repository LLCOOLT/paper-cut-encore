#!/bin/sh
# Builds and runs the test of nn::os, mem, diag, time, settings, oe and account on Windows.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-C:/tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
FLAGS="-std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter -DMATCHING=0 -DENCORE=1 -fsigned-char -fno-strict-aliasing
    -msse4.2 -mfma -mf16c -isystem sdk/simd -isystem extern -Isdk/include -Igame/include -Igame/lib/angelscript/include"
mkdir -p build-sdk-system
objects=""
for source in sdk/src/os/*.cpp sdk/src/mem/*.cpp sdk/src/system/*.cpp tests/sdk_system/test.cpp; do
    object=build-sdk-system/$(basename "$source" .cpp).o
    # Delete build-sdk-system/ after changing a header.
    if [ ! -f "$object" ] || [ "$source" -nt "$object" ]; then
        $CXX $FLAGS -c "$source" -o "$object"
    fi
    objects="$objects $object"
done
$CXX -static $objects -o build-sdk-system/test.exe
./build-sdk-system/test.exe

#!/bin/sh
# Builds build-g3d/test.exe, the test of nn::g3d. run.py runs it.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-C:/tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
FLAGS="-std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter -DMATCHING=0 -DENCORE=1 -fsigned-char -fno-strict-aliasing
    -fno-finite-loops -fno-delete-null-pointer-checks -fwrapv -msse4.2 -mfma -mf16c
    -isystem sdk/simd -isystem extern -Isdk/include -isystem game/include"
mkdir -p build-g3d
objects=""
for source in sdk/src/g3d/*.cpp sdk/src/util/constants.cpp sdk/src/util/math_tables.cpp game/src/nn/g3d/*.cpp \
    tests/g3d/fakes.cpp tests/g3d/test.cpp; do
    object=build-g3d/$(basename "$source" .cpp).o
    # Delete build-g3d/ after changing a header.
    if [ ! -f "$object" ] || [ "$source" -nt "$object" ]; then
        nice -n 10 $CXX $FLAGS -c "$source" -o "$object"
    fi
    objects="$objects $object"
done
$CXX -static $objects -o build-g3d/test.exe

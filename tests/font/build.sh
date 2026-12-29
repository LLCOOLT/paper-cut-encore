#!/bin/sh
# Builds and runs the test of nn::font on Windows. The fonts come from the owner's extracted files, unpacked to
# local/font/files by tests/font/unpack.py. Nothing of them is kept in the repository.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-C:/tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
FONTS=${FONTS:-${PCE_ROM:?the folder of your extracted game}/font}
FLAGS="-std=gnu++17 -O1 -g -DMATCHING=0 -DENCORE=1 -fsigned-char -fno-strict-aliasing -fno-delete-null-pointer-checks
    -msse4.2 -mfma -mf16c -isystem sdk/simd -isystem extern -Isdk/include -isystem game/include -isystem game/lib/angelscript/include"
mkdir -p build-font local/font/files
[ -f local/font/files/nintendo_ext_003.bffnt ] || python tests/font/unpack.py "$FONTS" local/font/files
PREFIX=build-font/prefix.pch
[ "$PREFIX" -nt sdk/include/pce/prefix.h ] || $CXX $FLAGS -w -x c++-header sdk/include/pce/prefix.h -o $PREFIX
objects=
for source in sdk/src/font/*.cpp game/src/nn/font/font_TextWriterBase.cpp tests/font/*.cpp; do
    object=build-font/$(basename "$source" .cpp).o
    objects="$objects $object"
    if [ -n "$ALL" ] || [ ! "$object" -nt "$source" ] || [ sdk/src/font/internal.h -nt "$object" ]; then
        case $source in game/*) warnings=-w ;; *) warnings="-Wall -Wextra -Wno-invalid-offsetof" ;; esac
        $CXX $FLAGS -include-pch $PREFIX $warnings -c "$source" -o "$object"
    fi
done
$CXX -static $objects -o build-font/test.exe
./build-font/test.exe local/font/files local/font

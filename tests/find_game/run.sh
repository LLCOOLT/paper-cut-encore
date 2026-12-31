#!/bin/sh
# Builds what finds the player's copy of the game (host/src/launch.cpp, known_games.cpp, whole_copy.cpp) and what is said without
# a fitting graphics card (graphics_problem.cpp) with its test into build-find-game/ and runs it. CXX may name another compiler.
cd "$(dirname "$0")/../.." || exit 1
CXX=${CXX:-../tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
FLAGS="-std=gnu++17 -O1 -DMATCHING=0 -DENCORE=1 -fsigned-char -isystem sdk/simd -isystem extern -Isdk/include -Igame/include -Ihost/src -w"
case $(uname -m) in
    x86_64) FLAGS="$FLAGS -msse4.2 -mfma -mf16c" ;;
esac
out=build-find-game
rm -rf $out/files
mkdir -p $out/files
"${PYTHON:-python}" tests/find_game/make_games.py $out/files || exit 1
zstd=
for source in extern/zstd/lib/common/*.c extern/zstd/lib/decompress/*.c; do
    object=$out/$(basename "$source" .c).o
    [ -f $object ] || nice -n 10 "$CXX" -x c -O2 -w -DZSTD_DISABLE_ASM -c "$source" -o $object || exit 1
    zstd="$zstd $object"
done
nice -n 10 "$CXX" $FLAGS -static tests/find_game/test.cpp host/src/launch.cpp host/src/known_games.cpp host/src/whole_copy.cpp host/src/graphics_problem.cpp \
    sdk/src/fs/*.cpp $zstd -lshell32 -luser32 -o $out/test.exe || exit 1
$out/test.exe $out/files "$@"

#!/bin/sh
# Builds nn::fs, crypto, util, hid, swkbd and vi with their tests into build-sdk-files/ and runs the tests.
# CXX may name another compiler.
cd "$(dirname "$0")/../.." || exit 1
CXX=${CXX:-../tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
FLAGS="-std=gnu++17 -O1 -DMATCHING=0 -DENCORE=1 -fsigned-char -isystem sdk/simd -isystem extern -Isdk/include -Igame/include -Igame/lib/angelscript/include -w"
case $(uname -m) in
    x86_64) FLAGS="$FLAGS -msse4.2 -mfma -mf16c" ;;
esac
out=build-sdk-files
mkdir -p $out/obj
objects=
for source in sdk/src/fs/*.cpp sdk/src/crypto/*.cpp sdk/src/util/*.cpp sdk/src/hid/*.cpp sdk/src/swkbd/*.cpp sdk/src/vi/*.cpp; do
    object=$out/obj/$(echo "$source" | tr / _).o
    nice -n 10 "$CXX" $FLAGS -c "$source" -o "$object" || exit 1
    objects="$objects $object"
done
failed=0
for test in tests/sdk_files/test_*.cpp; do
    name=$(basename "$test" .cpp)
    nice -n 10 "$CXX" $FLAGS -static "$test" $objects -o $out/$name.exe || exit 1
done
for test in tests/sdk_files/test_*.cpp; do
    $out/$(basename "$test" .cpp).exe || failed=1
done
exit $failed

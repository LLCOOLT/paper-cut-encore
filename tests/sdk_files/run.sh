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
for source in sdk/src/fs/*.cpp sdk/src/crypto/*.cpp sdk/src/util/*.cpp sdk/src/hid/*.cpp sdk/src/swkbd/*.cpp sdk/src/vi/*.cpp extern/zstd/lib/common/*.c extern/zstd/lib/decompress/*.c; do
    object=$out/obj/$(echo "$source" | tr / _).o
    case $source in
        *.c) [ -f "$object" ] || nice -n 10 "$CXX" -x c -O2 -w -DZSTD_DISABLE_ASM -c "$source" -o "$object" || exit 1 ;;
        *) nice -n 10 "$CXX" $FLAGS -c "$source" -o "$object" || exit 1 ;;
    esac
    objects="$objects $object"
done
failed=0
# The images for test_rom and test_nup, made from a few files (the far one has a hole of 5 GB, which takes no disk).
images=$out/images
rm -rf $images
mkdir -p $images/small/a/deep $images/small/Font $images/update/a $images/update/only
printf one > $images/small/a/one.txt; printf 'two two' > $images/small/a/deep/two.txt; printf last > $images/small/z.txt
printf 'hello rom' > $images/small/Font/Main.bin; : > $images/small/empty.txt
printf 'newer one' > $images/update/a/one.txt; printf new > $images/update/a/new.txt; printf here > $images/update/only/here.txt
PYTHON=${PYTHON:-python}
"$PYTHON" tests/sdk_files/make_romfs.py $images/small $images/small.bin || exit 1
"$PYTHON" tests/sdk_files/make_romfs.py $images/small $images/far.bin --gap 5368709120 || exit 1
"$PYTHON" tests/sdk_files/make_romfs.py $images/update $images/update.bin || exit 1
mkdir -p $images/older/a $images/addon/a $images/programs $images/big/sound
printf 'too old' > $images/older/a/one.txt; printf addon > $images/addon/a/one.txt; printf program > $images/programs/main
"$PYTHON" -c "import random, sys
random.seed(1)
def part(size): return b''.join(random.choice((random.randbytes(3000), b'%d and so on. ' % random.randrange(99) * 200)) for _ in range(size // 2900))
for name, size in (('sound/large.bin', 40 << 20), ('sound/middle.bin', 9 << 20), ('small.bin', 3 << 20)): open(sys.argv[1] + '/' + name, 'wb').write(part(size))" $images/big || exit 1
nup="$PYTHON tests/sdk_files/make_nup.py"
$nup $images/small.nup base=$images/small --programs=$images/programs || exit 1
$nup $images/raw.nup base=$images/small --raw || exit 1
$nup $images/both.nup addon=$images/addon@9999999 update=$images/update@65536 base=$images/small update=$images/older@1 --programs=$images/programs || exit 1
$nup $images/update.nup update=$images/update@65536 || exit 1
$nup $images/addon.nup addon=$images/addon || exit 1
$nup $images/big.nup base=$images/big || exit 1
for test in tests/sdk_files/test_*.cpp; do
    name=$(basename "$test" .cpp)
    nice -n 10 "$CXX" $FLAGS -static "$test" $objects -o $out/$name.exe || exit 1
done
for test in tests/sdk_files/test_*.cpp; do
    name=$(basename "$test" .cpp)
    case $name in test_rom|test_nup) $out/$name.exe $images || failed=1 ;; *) $out/$name.exe || failed=1 ;; esac
done
rm -rf $images
exit $failed

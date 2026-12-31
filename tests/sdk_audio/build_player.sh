#!/bin/sh
# Builds the tools that work on the game's own files: sound_check (tests/sdk_audio/sound_check.cpp). Objects go to
# build-sdk-audio/player. usage: build_player.sh [JOBS]
cd "$(dirname "$0")/../.." || exit 1
. tools/env.sh
CXX="$PCE_MINGW/bin/x86_64-w64-mingw32-clang++.exe"
CC="$PCE_MINGW/bin/x86_64-w64-mingw32-clang.exe"
OUT=${OUT:-build-sdk-audio/player}
mkdir -p $OUT
FLAGS="$EXTRA -std=gnu++17 -O1 -gline-tables-only -DMATCHING=0 -DENCORE=1 -fsigned-char -fno-strict-aliasing -fno-finite-loops \
-fno-delete-null-pointer-checks -fwrapv -w -ferror-limit=20 -msse4.2 -mfma -mf16c -fmax-type-align=8 \
-isystem sdk/simd -isystem extern -Isdk/include -Igame/include -Igame/lib/angelscript/include -Isdk/src -Iextern/opus/include"
OPUS="-O2 -w -DOPUS_BUILD -DVAR_ARRAYS -DHAVE_LRINT -DHAVE_LRINTF -Iextern/opus/include -Iextern/opus/celt \
-Iextern/opus/silk -Iextern/opus/silk/float -Iextern/opus/src"
[ -f $OUT/prefix.pch ] || nice -n 10 "$CXX" $FLAGS -x c++-header sdk/include/pce/prefix.h -o $OUT/prefix.pch || exit 1
export CXX CC FLAGS OPUS OUT
cat > $OUT/one.sh <<'X'
f=$1
o=$OUT/$(echo "$f" | tr / _).o
[ "$o" -nt "$f" ] && [ -z "$(find sdk/src/audio sdk/include/pce tests/sdk_audio -name '*.h' -newer "$o")" ] && exit 0
case $f in
    extern/opus/*) [ -f "$o" ] || nice -n 10 "$CC" $OPUS -c "$f" -o "$o" ;;
    extern/zstd/*) [ -f "$o" ] || nice -n 10 "$CC" -O2 -w -DZSTD_DISABLE_ASM -c "$f" -o "$o" ;;
    sdk/src/os/*|local/*|sdk/src/fs/*|host/*) nice -n 10 "$CXX" $FLAGS -c "$f" -o "$o" ;;
    *) nice -n 10 "$CXX" $FLAGS -include-pch $OUT/prefix.pch -c "$f" -o "$o" ;;
esac
X
SOURCES="$(find extern/opus -name '*.c') $(ls extern/zstd/lib/common/*.c extern/zstd/lib/decompress/*.c sdk/src/audio/*.cpp sdk/src/os/*.cpp sdk/src/fs/*.cpp) \
game/src/snd/target/audio_system.cpp game/src/snd/sound_3d_engine_gogo_s.cpp host/src/audio_output.cpp tests/sdk_audio/sound_check.cpp"
SOURCES=$(echo $SOURCES | sed "s#sdk/src/os/internal.cpp#${INTERNAL:-sdk/src/os/internal.cpp}#")
echo $SOURCES | tr ' ' '\n' | grep -v 'fiber\|_posix' | xargs -P "${1:-6}" -n 1 sh $OUT/one.sh || exit 1
OBJECTS=$(echo $SOURCES | tr ' ' '\n' | grep -v 'fiber\|_posix' | tr / _ | sed "s#^#$OUT/#;s#\$#.o#")
nice -n 10 "$CXX" ${LINK:--static} $OBJECTS -o $OUT/${NAME:-sound_check}.exe -lsynchronization -lole32 || exit 1
echo built

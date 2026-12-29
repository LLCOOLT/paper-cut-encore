#!/bin/sh
# Builds and runs the tests of sdk/src/audio, movie and nlib. Objects go to build-sdk-audio/.
# Run it again if it was cut short: files that are built and unchanged are skipped.
cd "$(dirname "$0")/../.." || exit 1
CXX=${CXX:-C:/tools/llvm-mingw/bin/x86_64-w64-mingw32-clang++.exe}
OUT=${OUT:-build-sdk-audio}
FLAGS="-std=gnu++17 -DMATCHING=0 -DENCORE=1 -fsigned-char -msse4.2 -mfma -mf16c -O0 -w -fmax-type-align=8 -isystem sdk/simd -isystem extern -Isdk/include -Igame/include -Igame/lib/angelscript/include -Isdk/src -Iextern/opus/include"
OPUS="-O2 -w -DOPUS_BUILD -DVAR_ARRAYS -DHAVE_LRINT -DHAVE_LRINTF -Iextern/opus/include -Iextern/opus/celt \
-Iextern/opus/silk -Iextern/opus/silk/float -Iextern/opus/src"
mkdir -p $OUT/test
# The precompiled prefix header makes each file take seconds instead of half a minute.
[ -f $OUT/test/prefix.pch ] || nice -n 10 $CXX $FLAGS -x c++-header sdk/include/pce/prefix.h -o $OUT/test/prefix.pch || exit 1
PCH="-include-pch $OUT/test/prefix.pch"
OBJECTS=""
RUNNING=0
MOVIE="-O2 -w -Iextern/libvpx -Iextern/paper_cut/include -Iextern/libs/audio_decoders"
for f in $(find extern/opus extern/libvpx -name "*.c" | grep -v "/arm/\|aarch64") extern/paper_cut/src/common/webm_pc.c extern/libs/audio_decoders/stb_vorbis.c \
    sdk/src/audio/*.cpp sdk/src/movie/*.cpp sdk/src/nlib/*.cpp sdk/src/os/event.cpp sdk/src/os/internal.cpp \
    sdk/src/os/sync.cpp sdk/src/os/thread.cpp sdk/src/os/thread_win32.cpp sdk/src/os/tick.cpp sdk/src/os/tls.cpp \
    game/src/snd/target/audio_system.cpp tests/sdk_audio/test_main.cpp; do
    o=$OUT/test/$(echo "$f" | tr / _ | sed 's/\.cp*$/.o/')
    OBJECTS="$OBJECTS $o"
    if [ ! "$o" -nt "$f" ]; then
        # The OS files include windows.h, which does not go with the game's prefix header.
        case $f in sdk/src/os/*) prefix="" ;; *) prefix=$PCH ;; esac
        case $f in
            extern/libvpx/* | */webm_pc.c | */stb_vorbis.c) nice -n 10 ${CXX%++.exe}.exe $MOVIE -c "$f" -o "$o" & ;;
            sdk/src/movie/*) nice -n 10 $CXX $FLAGS $prefix ${MOVIE#-O2 -w } -c "$f" -o "$o" & ;;
            *.c) nice -n 10 ${CXX%++.exe}.exe $OPUS -c "$f" -o "$o" & ;;
            *) nice -n 10 $CXX $FLAGS $prefix -c "$f" -o "$o" & ;;
        esac
        RUNNING=$((RUNNING + 1))
        if [ $RUNNING -ge 6 ]; then
            wait
            RUNNING=0
        fi
    fi
done
wait
nice -n 10 $CXX -static $OBJECTS -o $OUT/test/sdk_audio_tests.exe -lsynchronization || exit 1
$OUT/test/sdk_audio_tests.exe

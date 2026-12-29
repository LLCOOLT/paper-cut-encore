#!/bin/bash
# Builds film_check (film_check.cpp says what it does) into local/film_check. usage: build.sh [THREADS_OF_THE_DECODER]
set -e
cd "$(dirname "$0")/../.."; . tools/env.sh
C=${PCE_MINGW:-C:/tools/llvm-mingw}/bin/x86_64-w64-mingw32-clang; O=local/film_check; mkdir -p $O
I="-Iextern/libvpx -Iextern/paper_cut/include -Iextern/libs/audio_decoders"
if [ ! -f $O/vpx.a ]; then
  for f in $(find extern/libvpx -name '*.c' | grep -v '/arm/\|aarch64'); do echo "$f"; done | xargs -P 6 -I{} bash -c 'o='$O'/$(echo {} | tr / _).o; '$C' -O3 -w -Iextern/libvpx -c {} -o $o'
  ${C%clang}ar rcs $O/vpx.a $O/*_libvpx_*.o
fi
$C -O3 -w $I -c extern/paper_cut/src/common/webm_pc.c -o $O/webm.o
$C -O3 -w -c extern/libs/audio_decoders/stb_vorbis.c -o $O/vorbis.o
${C}++ -std=c++20 -O3 -static ${1:+-DVPX_THREADS=$1} $I tests/sdk_movie/film_check.cpp sdk/src/movie/pictures.cpp sdk/src/movie/sound.cpp $O/webm.o $O/vorbis.o $O/vpx.a -o $O/film_check.exe
echo $O/film_check.exe

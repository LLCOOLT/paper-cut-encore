# libvpx (VP9 decoder only)

The plain C decoder of libvpx 1.15.2, for the game's films: `vp9/common`, `vp9/decoder` and what they use of the other
folders, unchanged. For arm64 also the vector code that these use
(`vpx_dsp/arm`, `vp9/common/arm`, `vpx_ports/aarch64_cpudetect.c`; C with intrinsics, no assembly). The encoders, VP8, the
code for other processors, the tools and the tests are left out. The licence is in
LICENSE (BSD, 3 clauses), with the WebM Project's grant for patents in PATENTS.

- Source: https://chromium.googlesource.com/webm/libvpx, tag v1.15.2
- Commit (which is also the checksum of its files): d168454ecd099805c675d4a98c66f4891373302a

The same copy as in Paper Cut, but for the arm64 part, which is only here. `vpx_config.h` and `vpx_version.h` are written by hand, for every system alike, so nothing is
configured. `vp9_rtcd.h`, `vpx_dsp_rtcd.h` and `vpx_scale_rtcd.h` are what the library's `build/make/rtcd.pl` writes for its
generic (plain C) target; those in `arm64` are for its target arm64 with NEON and without the newer extensions, and
`arm64/vpx_config.h` is by hand. That vector code was compared on a PC, through `sdk/simd`: its pictures are the same.

Compile every `.c` file with this folder on the include path; on arm64 with `arm64` before it, elsewhere without the arm64
files. It starts threads of its own and opens no files and no
connections.

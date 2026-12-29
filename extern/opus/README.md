# libopus (decoder only)

The plain C decoder of libopus 1.5.2, unchanged; the files that only the encoder, the neural network parts or the
processor-specific code need are left out. The licence is in COPYING (BSD, 3 clauses).

- Source: https://downloads.xiph.org/releases/opus/opus-1.5.2.tar.gz
- SHA-256: 65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1 (as in Xiph's SHA256SUMS.txt)

Compile every `.c` file with `-O2 -DOPUS_BUILD -DVAR_ARRAYS -DHAVE_LRINT -DHAVE_LRINTF` and `include`, `celt`, `silk`,
`silk/float` and `src` on the include path. Users need `include` only.

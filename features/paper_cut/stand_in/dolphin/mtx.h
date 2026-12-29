#pragma once
#include "types.h"

typedef struct {
    f32 x, y, z;
} Vec;
typedef Vec* VecPtr;
typedef struct {
    s16 x, y, z;
} S16Vec;
typedef struct {
    f32 x, y, z, w;
} Quaternion;
typedef f32 Mtx[3][4];
typedef f32 (*MtxPtr)[4];
typedef f32 Mtx44[4][4];
typedef f32 (*Mtx44Ptr)[4];

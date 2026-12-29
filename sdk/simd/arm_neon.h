#pragma once
// The game's vector code is written with ARM NEON intrinsics. On ARM this is the compiler's own header; elsewhere
// SIMDe provides the same types and functions.
#if defined(__aarch64__) || defined(_M_ARM64)
#include_next <arm_neon.h>
#else
#define SIMDE_ENABLE_NATIVE_ALIASES
#include "simde/arm/neon.h"
#include "neon_names.h"
#endif

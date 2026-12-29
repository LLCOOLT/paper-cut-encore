/* The configuration for arm64: that of the folder above, with the library's code for this processor (C with its vector
 * instructions, which every arm64 processor has). This folder comes first on the include path there. */
#ifndef VPX_CONFIG_ARM64_H
#define VPX_CONFIG_ARM64_H
#include "../vpx_config.h"
#undef VPX_ARCH_ARM
#undef VPX_ARCH_AARCH64
#undef HAVE_NEON
#define VPX_ARCH_ARM 1
#define VPX_ARCH_AARCH64 1
#define HAVE_NEON 1
#endif

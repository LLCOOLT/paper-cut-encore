#pragma once

#include <math.h>

#if defined(_WIN32) || defined(__APPLE__)
// The C library of Windows and Apple platforms has the Bessel functions for double only.
inline float j0f(float x) { return static_cast<float>(::j0(x)); }
inline float j1f(float x) { return static_cast<float>(::j1(x)); }
inline float jnf(int n, float x) { return static_cast<float>(::jn(n, x)); }
inline float y0f(float x) { return static_cast<float>(::y0(x)); }
inline float y1f(float x) { return static_cast<float>(::y1(x)); }
inline float ynf(int n, float x) { return static_cast<float>(::yn(n, x)); }
#endif

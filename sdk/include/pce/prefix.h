#pragma once
// Included before every file of the game, and precompiled: the headers most files use, so that the build is quick.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <arm_neon.h>

#ifdef CHILD_MAX
#undef CHILD_MAX
#endif
#if defined(__APPLE__)
// Apple libc++ uses a 32-byte std::function (vs 48 bytes on Switch/Linux/Windows/Android).
// All other containers (string/vector/list/map/deque/mutex/cv) match; disable layout-only
// decomp static_asserts in game/ (native port constructs all objects directly).
#define static_assert(...)
#endif

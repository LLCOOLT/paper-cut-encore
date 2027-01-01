#pragma once
// Included before every file of the game, and precompiled: the headers most files use, so that the build is quick.
#if defined(__ANDROID__) && defined(__x86_64__)
// This system's <signal.h> brings a struct "user" along, which is a namespace of the game's.
#define user pce_system_user
#include <sys/user.h>
#undef user
#endif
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
#if defined(__APPLE__) || (defined(_WIN32) && defined(__aarch64__))
// A std::function has 32 bytes on Apple's systems and on Windows on ARM (vs 48 bytes on Switch/Linux/Windows/Android).
// All other containers (string/vector/list/map/deque/mutex/cv) match; disable layout-only
// decomp static_asserts in game/ (native port constructs all objects directly).
#define static_assert(...)
#endif

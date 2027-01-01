#pragma once
// The port's version, in the form 1.2.3. tools/release.py makes a package only for the version that stands here.

#define PCE_VERSION "0.1.2"

// The same with what a build for trying out adds to it, for reports: "0.1.2-test1" (PCE_VERSION_SUFFIX in CMakeLists.txt).
#ifndef PCE_VERSION_SUFFIX
#define PCE_VERSION_SUFFIX ""
#endif
#define PCE_BUILD PCE_VERSION PCE_VERSION_SUFFIX

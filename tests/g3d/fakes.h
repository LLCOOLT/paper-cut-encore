#pragma once
// What the test sees of the graphics layer that stands in for nn::gfx here.

#include <stddef.h>
#include <stdint.h>

namespace fakes {

/** Buffers, pools and samplers alive, and how often one was made outside its pool or twice. */
struct Counts {
    int buffers = 0;
    int pools = 0;
    int samplers = 0;
    int errors = 0;
};
extern Counts g_Counts;

/** The last indexed draw and the last shader set. */
struct Draw {
    uint64_t address = 0;
    int indexCount = 0, baseVertex = 0, instanceCount = 0, baseInstance = 0;
    const void* shader = nullptr;
    int stageBits = 0;
};
extern Draw g_Draw;
extern int g_ShadersMade;

}  // namespace fakes

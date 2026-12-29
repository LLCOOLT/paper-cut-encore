#pragma once
// Memory for a pool that both the game and the graphics card use. Where the graphics card can read the program's own
// memory (VK_EXT_external_memory_host), a pool is made of any memory. Some phones cannot: there a pool the game writes
// to all the time has to be in memory that the graphics driver gave.

#include <stddef.h>

namespace pce {
namespace gfx {

/** Memory of the driver's for one pool, filled with 0. Null: take the program's own memory. It goes with its pool. */
void* TakePoolMemory(size_t size, size_t alignment);
/** Whether TakePoolMemory gave this memory. Ask before the pool is finalized. */
bool IsPoolMemory(const void* memory);

}  // namespace gfx
}  // namespace pce

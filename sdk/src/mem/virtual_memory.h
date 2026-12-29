// Address space for the allocator that is given no block of its own.
#pragma once

#include <stddef.h>

namespace pce {
namespace platform {

// Reserves addresses without memory behind them; null if the system will not.
void* Reserve(size_t size);
// Makes part of a reserved range usable; false when out of memory. Both ends are page-aligned.
bool Commit(void* address, size_t size);
// Gives the memory of a committed part back; it must be committed again before use.
void Decommit(void* address, size_t size);
void Release(void* address, size_t size);

}  // namespace platform
}  // namespace pce

// The game's memory manager has to exist before any other static constructor runs: the game replaces operator new, and
// constructors all over the program allocate.
#include <new>

#include "mem/manager.h"

namespace {

alignas(mem::Manager) unsigned char s_Storage[sizeof(mem::Manager)];

// The lowest priority a program may use, so it comes before every constructor without one.
__attribute__((constructor(101))) void CreateMemoryManager() {
    mem::Manager* manager = new (s_Storage) mem::Manager;
    manager->Initialize();
    mem::g_Manager = manager;
}

}  // namespace

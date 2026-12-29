#pragma once
// Which cartridge file the player has linked. For the main thread.

#include "cartridge.h"

namespace pce {
namespace linked_cartridge {

/** Whether a file was linked and is still in its place. */
bool IsLinked();
/** Path and release name of the currently linked PM64 ROM (empty if none). */
std::string GetLinkedPath();
std::string GetLinkedRelease();
/** Synchronous helpers for the launcher UI. */
bool LinkRomPath(const std::string& path, std::string* outError);
void UnlinkRom();
/** Reads and checks the linked file again; it may have changed since. It takes a moment: not for every frame. */
cartridge::LinkError OpenLinked(cartridge::Cartridge* cartridge);

}  // namespace linked_cartridge
}  // namespace pce

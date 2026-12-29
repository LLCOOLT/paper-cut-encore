#pragma once
// The ten states of this run for a page that isn't this feature's own (features/paper_cut/page_host.cpp).

#include <string>

namespace pce {
namespace states {

/** When and where the slot's state was taken; null when it is empty. It stays until the next call for this slot. */
const char* GetSlotInfo(int slot);
/** Done once the lists are closed and Mario can walk; it says itself how it went. */
void RequestSave(int slot);
void RequestLoad(int slot);
/** The player's name for the slot, "" for none. */
const char* GetSlotLabel(int slot);
void SetSlotLabel(int slot, const char* label);

}  // namespace states
}  // namespace pce

#pragma once
// Shared save_library snapshot export API so co-op and other features can archive saves with metadata rows.

#include <string>

namespace pce {
namespace save_library {

struct SnapshotMeta {
    std::string tag;            // e.g. "coop"
    std::string name;           // display name in library
    std::string playerSummary;  // e.g. "P1 Mario, P2 Goombella"
    int playerCount = 0;        // number of active players
};

/**
 * Exports the active save slot into library/<timestamp>/ with snapshot metadata and screenshot.
 * Creates a fresh folder so it never overwrites the slot's normal auto-kept entry.
 * Returns the new library folder name, or empty on failure.
 */
std::string SaveSnapshot(const SnapshotMeta& meta);

}  // namespace save_library
}  // namespace pce

#pragma once
// Shared guest-character registry interface for Paper Cut and Paper Cut Encore.
// Holds only metadata and hooks (no game assets or copyrighted character recreations).
// Once linked-game assets are enabled by the owner, each game registers its guest adapters here.

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

namespace pcc {
namespace guests {

enum SourceGame {
    SOURCE_NONE = 0,
    SOURCE_PM64,
    SOURCE_SPM,
    SOURCE_STICKER_STAR,
};

struct GuestInfo {
    std::string id;
    std::string name;
    SourceGame source = SOURCE_NONE;
    bool isAvailable = false;  // true only when the player's own linked game assets are present
    bool isEnabled = false;
};

struct Registry {
    std::vector<GuestInfo> entries;
    std::function<bool(SourceGame source)> isLinkedGamePresent;
    std::function<void(const std::string& guestId, bool enabled)> onToggle;

    size_t AvailableCount() const {
        size_t n = 0;
        for (const GuestInfo& g : entries) {
            if (g.isAvailable) n++;
        }
        return n;
    }

    bool SetEnabled(const std::string& guestId, bool enabled) {
        for (GuestInfo& g : entries) {
            if (g.id == guestId) {
                g.isEnabled = enabled;
                if (onToggle) onToggle(guestId, enabled);
                return true;
            }
        }
        return false;
    }
};

}  // namespace guests
}  // namespace pcc

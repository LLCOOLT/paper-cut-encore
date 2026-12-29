#pragma once
// Link Your Games status hub, Super Paper Mario link, and Sticker Star link.
// Read-only local inspection only: never decrypts images, never asks for keys, never copies assets.

#include <stdint.h>

#include <string>
#include <vector>

#include "pcc/guests.h"

namespace pce {
namespace spm_guests {

enum LinkStatus {
    LINK_OK = 0,
    LINK_UNREADABLE,
    LINK_ENCRYPTED,
    LINK_WRONG_FORMAT,
    LINK_WRONG_GAME,
    LINK_UNSUPPORTED_COMPRESSION,
    LINK_DAMAGED,
};

struct LinkedGameInfo {
    bool isLinked = false;      // true if path was validated and currently exists
    bool isPathPresent = false; // true if a path is configured even if missing on disk
    std::string path;
    std::string gameId;         // e.g. R8PE01, CTR-P-AG5E
    std::string region;         // US, Europe, Japan, Korea, or empty
    std::string kind;           // "Dolphin folder", "RVZ", "WIA", "RomFS folder", "3DS/CCI", "CIA", "NCCH"
    uint64_t titleId = 0;
    int fileCount = 0;
};

/** Inspects a user-chosen path for Super Paper Mario without modifying or decrypting anything. */
LinkStatus ProbeSpmPath(const std::string& path, LinkedGameInfo* outInfo);

/** Inspects a user-chosen path for Paper Mario: Sticker Star without modifying or decrypting anything. */
LinkStatus ProbeSsPath(const std::string& path, LinkedGameInfo* outInfo);

bool IsPm64Linked();
bool IsSpmLinked();
bool IsSsLinked();

std::string GetPm64ReleaseName();
LinkedGameInfo GetSpmLinkInfo();
LinkedGameInfo GetSsLinkInfo();

/** Synchronous helpers for the launcher UI. */
bool LinkSpmPath(const std::string& path, std::string* outError);
void UnlinkSpm();
bool LinkSsPath(const std::string& path, std::string* outError);
void UnlinkSs();

/** Opens the Link Your Games status hub or individual link menus via shared::OpenPage. */
void OpenLinkHubPage();
void OpenSpmLinkPage();
void OpenSsLinkPage();

/** Starts a cross-platform file or folder picker for SPM or Sticker Star. */
void StartSpmPick(bool folder);
void StartSsPick(bool folder);

/** Populates a pcc::guests::Registry with current linked-game availability metadata. */
void RegisterGuests(pcc::guests::Registry* registry);

}  // namespace spm_guests
}  // namespace pce

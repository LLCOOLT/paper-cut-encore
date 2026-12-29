#pragma once
// Where the folder is that a sync service carries. On Windows and Linux Paper Cut's own code keeps the player's choice
// (extern/paper_cut/src/aurora/folder_sync_aurora.c); a Mac has iCloud Drive's place, and phones have pickers of their own.
#include <string>

#include "port/cloud.h"

#if defined(__APPLE__) || defined(__ANDROID__)
namespace pce {
namespace save_sync {

/** The folder's path; portCloudFolderName is only its name there. Empty: none. */
std::string GetPlace();
/** Asks the service for what it holds and hasn't brought to this device yet, and waits for it a moment. */
void FetchPlace();

}  // namespace save_sync
}  // namespace pce
#endif

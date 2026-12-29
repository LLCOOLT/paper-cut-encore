#pragma once
// What is kept beside a save, when the save itself changes its place: into the library and back, from elsewhere, or away
// for the time that another play has its place. It is known by the mark of the save it belongs to (shared/save_files.h).

#include <filesystem>
#include <string>

namespace pce {
namespace file_records {

/** Keeps the records of the file `slot` for the save that it has now, so that they come back with that save. */
void Keep(int slot);

/**
 * The save `file` is about to take the place of the file `slot`: the records there now are kept for the save that goes, and the
 * new one gets those that were kept for it, or none. `isSameGame`: it is that file at another time, and they stay.
 */
void ComeIn(int slot, const std::filesystem::path& file, bool isSameGame = false);
/** The same for each save of a folder that has the name of one of the four files. */
void ComeInFrom(const std::filesystem::path& folder);

/** Keeps the records of the place for its save with this mark (empty: they are dropped), and begins without any. */
void SetAside(int slot, const std::string& mark);
/** Puts back what was kept for the save with this mark. */
void PutBack(int slot, const std::string& mark);

}  // namespace file_records
}  // namespace pce

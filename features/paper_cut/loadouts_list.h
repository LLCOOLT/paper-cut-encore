#pragma once
#include <string>

namespace pce {
namespace paper_cut {

/** The file's badge loadouts in the game's own list, over the badges: worn, stored, named and shared there. */
void OpenLoadouts();

/** What the rows of "Loadout codes" do, by a loadout: copies its code, or asks for one to load; its answer in English, or "". */
std::string ShareLoadout(int loadout);
void LoadLoadoutCode(int loadout);
/** What became of the code that was typed last. */
std::string GetLoadoutCodeAnswer();

}  // namespace paper_cut
}  // namespace pce

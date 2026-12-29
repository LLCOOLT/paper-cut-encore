#pragma once
// The game's scene can begin again, with another file and at another place (features/save_states).

namespace scene {
class Manager;
}

/**
 * The game's scene was told to end (wld::fld::Manager::m_ExitRequest), and nothing of the map is left. True: it begins
 * again with the parameters that are set now. False: nobody asked, and it stays as it is.
 */
bool pce_RestartFromState(scene::Manager* manager);

/** The game goes on from a save state, so it doesn't save by itself at a change of the map or a game over. Its save blocks do. */
bool pce_IsPractice();

/** A level of the player's own is made or played (features/levels). The save file stays as it is until it is over. */
bool pce_KeepsFile();

/** Whether the player's file may be written to disk now, in whatever form (save/data/pouch.cpp). */
bool pce_MaySaveFile();

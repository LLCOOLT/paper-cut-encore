// Where Mario is, for the Discord status (extern/paper_cut/settings/features/discord.cpp has the switch, the words and the
// way to Discord's program).
#include <stdio.h>

#include "framework/kit.h"
#include "pouch/pouch.h"
#include "wld/fld/manager.h"

extern "C" {

int portRaceChapterNow(void);  // device_places.cpp: 0 the prologue, 1 to 8, 9 after the last battle

int portDiscordGame(char* map, int size, int* inBattle) {
    if (map == nullptr || size <= 0) {
        return 0;
    }
    const bool isPlaying = pce::features::IsInGame() && pouch::g_PouchData != nullptr;
    snprintf(map, static_cast<size_t>(size), "%s", isPlaying ? &pouch::g_PouchData->mapName[0] : "");
    *inBattle = isPlaying && wld::fld::g_Manager->isBattle();
    return 1;
}

int portDiscordStory(int* chapter, int* level) {
    if (chapter == nullptr || level == nullptr || !pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        return 0;
    }
    *chapter = portRaceChapterNow();
    *level = pouch::g_PouchData->level;
    return 1;
}

}  // extern "C"

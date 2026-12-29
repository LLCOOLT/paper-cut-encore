// When Paper Cut's first-time tips are due in this game (port/tips.h): it asks where the game first shows what a tip is about,
// here each of them is looked for. Which was shown already, and where one may show, is the tips' own to know.
#include "coop/coop.h"
#include "coop/lent.h"
#include "framework/kit.h"
#include "online/online.h"
#include "paper_cut/comfort_setting.h"
#include "port/notes.h"
#include "port/tips.h"
#include "pouch/pouch.h"

namespace {

using namespace pce;

const paper_cut::Setting s_MovesForAll("coop_moves");
const paper_cut::Setting s_Crowd("audience_players");  // 2: nobody

/** Whether `player`, who isn't the one with Mario's partner, sits among those who watch. */
bool IsInCrowd(int player) {
    return player != 1 && s_Crowd.Get() != 2 && coop::IsPlaying(player) && !coop::HasFighter(player) && player != coop::GetDungeonMaster();
}

/** The room has a note that somebody left, and it shows. */
bool HasNote() {
    const std::string map = online::GetRelayMap(online::GetMapName());
    PortNote note;
    return portNotesOn() && !map.empty() && portNotesGet(map.c_str(), 0, &note);
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    static int s_Frames = 0;
    if (++s_Frames % 15 != 0) {
        return;  // twice a second will do
    }
    const bool isBattle = coop::IsInTurn(), isField = !isBattle && coop::IsFieldFree();
    for (int player = 1; player < coop::PLAYER_COUNT && (isBattle || isField); player++) {
        if (isBattle && coop::HasFighter(player)) {
            portTipOffer(PORT_TIP_FOUR_FIGHTERS);
        }
        if (isBattle && IsInCrowd(player)) {
            portTipOffer(PORT_TIP_AUDIENCE);
        }
        const s32 partner = isField ? coop::GetCompanion(player) : 0;
        if (partner > 0) {
            if (coop::IsLent(partner)) {
                portTipOffer(PORT_TIP_LENT);
            }
            if (s_MovesForAll.IsOn()) {
                portTipOffer(PORT_TIP_MOVES_FOR_ALL);
            }
        }
    }
    if (isField && !portTipSeen(PORT_TIP_NOTES) && HasNote()) {
        portTipOffer(PORT_TIP_NOTES);
    }
});

}  // namespace

// Another character is picked, or a partner's place is given to another friend of Luigi's, while the room goes on: the files of the new
// one are put behind those that the model already has, and he shows at once. (A model that is made afterwards has them from the start.)
#include <stdio.h>

#include "encore/play_as.h"
#include "encore/play_as_anims.h"
#include "framework/kit.h"
#include "paper_cut/linked_members.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace play_as_anims {
namespace {

const char MARIO[] = "P_MAR";

struct Shown {
    const void* model = nullptr;
    int who = 0;
};

bool IsStanding(const wld::fld::player::Player* mario) {
    return features::IsInGame() && !wld::fld::g_Manager->isBattle() && mario->m_Pera != nullptr && mario->m_Pera->m_Type == 0;
}

/** The one who is shown changes: the model gets the files of the other. */
void Change(wld::chr::ModelCtrl& loads, const wld::fld::data::ModelSet* set, const char* name) {
    if (set != nullptr && loads.m_Model.get() != nullptr && loads.m_MotionSource != set) {
        pce_SetLook(loads.m_Model.get(), pce_Look());
        pce_ChangeFiles(loads, set, name);
    }
}

features::EachFrame s_Frame([] {
    static Shown s_Mario, s_Party;
    wld::fld::player::Player* const mario = features::GetPlayer();
    if (mario == nullptr || !IsStanding(mario)) {
        return;
    }
    const void* const model = mario->m_ModelLoads.m_Model.get();
    const int who = portPlayAs();
    if (s_Mario.model != model) {
        s_Mario = {model, who};
    } else if (s_Mario.who != who) {
        s_Mario.who = who;
        const wld::fld::data::ModelSet* const set = pce_AddLooks(MARIO, pce_AddHammer(MARIO, wld::fld::data::FindModelPlayer(MARIO)));
        Change(mario->m_ModelLoads, set, mario->m_Name);
        if (mario->m_SubModel != nullptr) {
            Change(mario->m_SubModel->m_Loads4, set, mario->m_Name);
        }
        fprintf(stderr, "[play_as] %d from now on, in the same room\n", who);
    }

    wld::fld::party::Party* const party = mario->m_Party;
    const int place = party != nullptr ? party->m_PartyMemberType : 0;
    const void* const partner = party != nullptr ? party->m_ModelLoads.m_Model.get() : nullptr;
    const int friendNumber = place > 0 && place < pouch::PARTY_COUNT ? linked::GetWornLuigi(place) : 0;
    if (s_Party.model != partner) {
        s_Party = {partner, friendNumber};
    } else if (partner != nullptr && s_Party.who != friendNumber) {
        s_Party.who = friendNumber;
        const char* const id = party->m_Data->model;
        Change(party->m_ModelLoads, pce_AddLooks(id, wld::fld::data::FindModelNpc(id)), party->m_Name);
        fprintf(stderr, "[play_as] Luigi's partner %d from now on, in the same room\n", friendNumber);
    }
});

}  // namespace
}  // namespace play_as_anims
}  // namespace pce

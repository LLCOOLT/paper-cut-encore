// Paper Cut's modes are offered by the towns' own people, too, once their own talk is over (Paper Cut: the hosts called GAME in
// port/src/aurora/world_entrances_aurora.c): the stall seller, Merlon, the Trouble Center's clerk, Professor Frankly, a fan before
// the Glitz Pit and the quiz Thwomp. Nothing is offered while the row for it (world_entrances) or all of someone's modes are off,
// in a mode, or when the talk has led on to something else.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/script.h"

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/scripts.h"
#include "../mode_kit/kit.h"
#include "../world_entrances/host_talk.h"
#include "mode_kit/story.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace {

using namespace modes;

struct Offer {
    const char* map;
    const char* npc;  // this game's name for the one who talks
    const char* who;  // on a mode's page
    const char* since;
    const char* line;  // English, as Paper Cut has it in every language
    host_talk::Pick picks[4];
};
const Offer OFFERS[] = {
#include "people.inc"
};

bool IsOn() {
    const int* const setting = portSettingsFind("world_entrances");
    return portLabOn("world_entrances") != 0 && (setting == nullptr || *setting != 0) && portStateSyncOn() == 0 && !features::IsModeOn();
}

std::vector<host_talk::Pick> GetPicks(const Offer& offer) { return host_talk::GetOn(offer.picks, sizeof(offer.picks) / sizeof(offer.picks[0])); }

const Offer* s_Talked = nullptr;
int s_Frames = 0;  // since the talk

FrameFunction s_Frame([](bool isFree) {
    if (s_Talked == nullptr) {
        return;
    }
    // A battle, a shop's window or a scene after the talk: another time.
    if (++s_Frames > 60 || s_Talked->map != std::string(pouch::g_PouchData->mapName.c_str())) {
        s_Talked = nullptr;
        return;
    }
    if (!isFree || s_Frames < 4) {
        return;
    }
    fprintf(stderr, "[offer] %s in %s\n", s_Talked->npc, s_Talked->map);
    host_talk::Open(s_Talked->npc, s_Talked->who, GetPicks(*s_Talked), [line = s_Talked->line](const std::vector<host_talk::Pick>&) { return line; });
    s_Talked = nullptr;
});

}  // namespace
}  // namespace pce

namespace pce {
namespace {

/** Mario's talk with `npc` is over: the offer follows, if there is one. */
void EndTalk(const char* npc) {
    if (npc == nullptr || !features::IsInGame() || !IsOn()) {
        return;
    }
    for (const Offer& offer : OFFERS) {
        if (pouch::g_PouchData->mapName == offer.map && strcmp(npc, offer.npc) == 0 && modes::HasReached(offer.since) &&
            !GetPicks(offer).empty()) {
            s_Talked = &offer;
            s_Frames = 0;
        }
    }
}

/** The Trouble Center's clerk is spoken to through his counter or the board, which are things of the room and no talk of his. */
features::EachFrame s_Counter([] {
    static bool s_IsAsked = false;
    if (!features::IsInGame() || pouch::g_PouchData->mapName != "gor_02") {
        s_IsAsked = false;
    } else if (as::g_Manager->findContext("moji_msg_cases").get() != nullptr) {
        s_IsAsked = true;
    } else if (s_IsAsked && features::IsFieldFree()) {
        s_IsAsked = false;
        EndTalk("盗賊団３");
    }
});

// ---- The quiz Thwomp: a statue of the room, so his talk is a thing to be put there ----

const char THWOMP[] = "シンエモン1";

bool IsThwompWanted() {
    for (const Offer& offer : OFFERS) {
        if (strcmp(offer.npc, THWOMP) == 0) {
            return pouch::g_PouchData->mapName == offer.map && IsOn() && modes::HasReached(offer.since) && !GetPicks(offer).empty();
        }
    }
    return false;
}

void EndThwompTalk() {
    as::Context::current()->done();
    EndTalk(THWOMP);
}

void RunThwomp(const char* function) {
    static const as::ScriptHandle s_Script = features::LoadScript("town_offers/town_offers.as");
    if (s_Script.get() != nullptr) {
        as::g_Manager->createNamedContext("town_offers", s_Script, function, 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

features::EachFrame s_Thwomp([] {
    static bool s_CanTalk = false;
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    // (a room that is entered again is a new one, without what was put there)
    if (!features::IsInGame() || pouch::g_PouchData->mapName != "hei_07" ||
        (field->m_MaplinkManager != nullptr && field->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD)) {
        s_CanTalk = false;
        return;
    }
    if (features::IsFieldFree() && !features::IsModeOn() && s_CanTalk != IsThwompWanted()) {
        s_CanTalk = !s_CanTalk;
        RunThwomp(s_CanTalk ? "void town_offers::LetThwompTalk()" : "void town_offers::SilenceThwomp()");
    }
});

as::RegisterNamespace s_Namespace("town_offers");
as::RegisterGlobalFunction s_EndThwompTalk("town_offers", asFUNCTION(EndThwompTalk), "void EndThwompTalk()");

}  // namespace
}  // namespace pce

/** Mario's talk with someone is over (game/src/wld/fld/npc/state/talking.cpp). */
void pce_TalkEnded(const wld::fld::npc::Npc* npc) {
    if (npc != nullptr) {
        pce::EndTalk(npc->m_Name);
    }
}

/** Who of the town offers the mode, for its own page; null: nobody now (features/world_entrances). */
const char* pce_FindTownHost(const char* mode) {
    for (const pce::Offer& offer : pce::OFFERS) {
        for (const pce::host_talk::Pick& pick : offer.picks) {
            if (pick.id == mode && pce::modes::HasReached(offer.since)) {
                return offer.who;
            }
        }
    }
    return nullptr;
}

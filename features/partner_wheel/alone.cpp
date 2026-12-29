// Mario alone (Paper Cut's alone_pc.c): the partner who is out can be sent to rest, on the Start menu's Party tab with A, and on the
// wheel with A too. Then nobody follows Mario, and he fights alone as before Goombella joined.
//
// The file keeps it. What ends it is any partner who comes out: one chosen in the menu or on the wheel, or by the story. A scene that
// has something for the partner to say or to do brings the last one back first, at Mario's side. It is only for Mario on his own: when
// somebody else plays along, or Luigi in brothers mode, the last one comes back as well.
#include "encore/alone.h"

#include <stdio.h>
#include <string.h>

#include <string>

#include "angelscript.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "online/online.h"
#include "paper_cut/text_tags.h"
#include "port/players.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" int portBrothersOn(void);

namespace pce {
namespace partner_wheel {
namespace {

const int ALONE = 1;  // the bit of the file's word
bool s_IsWished = false, s_IsLeaving = false;

pouch::PouchData* GetPouch() { return features::IsInGame() ? pouch::g_PouchData : nullptr; }

bool IsOn() { return portSaveOpen() && (portSaveByte(PORT_GSW_ALONE_FIRST) & ALONE) != 0; }

void Set(bool isOn, const char* why) {
    if (IsOn() != isOn) {
        const int before = portSaveByte(PORT_GSW_ALONE_FIRST);
        portSaveBytePut(PORT_GSW_ALONE_FIRST, isOn ? before | ALONE : before & ~ALONE);
        fprintf(stderr, "[alone] %s: %s\n", isOn ? "Mario goes alone" : "alone ends", why);
    }
}

/** Nobody else plays. */
bool IsMarioOnHisOwn() {
    const pouch::PouchData* const pouch = GetPouch();
    return pouch != nullptr && pouch->side == pouch::SIDE_MARIO && portCoopPlayers() <= 1 && !online::IsTogether() && portBrothersOn() == 0;
}

bool IsOffered(int party) {
    const pouch::PouchData* const pouch = GetPouch();
    return IsMarioOnHisOwn() && !features::IsModeOn() && party > 0 && party == pouch->followingParty && !pouch->inBattle;
}

/** Who comes back: the one who was out last. */
int GetLast() {
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    const auto canCome = [pouch](int id) { return id > 0 && id < pouch::PARTY_COUNT && pouch->party[id].joined && !pouch->party[id].away; };
    if (canCome(pouch->followerPartyId)) {
        return pouch->followerPartyId;
    }
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        if (canCome(id)) {
            return id;
        }
    }
    return 0;
}

/** He stands beside Mario at once, as after a battle at whose end another one was out (wld/fld/state.cpp). */
bool BringBack(const char* why) {
    wld::fld::party::Manager* const manager = wld::fld::party::g_Manager;
    wld::fld::player::Player* const mario = features::GetPlayer();
    const int id = GetLast();
    if (id == 0 || manager == nullptr || mario == nullptr) {
        return false;
    }
    pouch::g_PouchData->followingParty = id;
    pouch::g_PouchData->followerPartyId = id;
    manager->m_ScriptEntry = true;
    const char* const name = wld::fld::party::g_PartyNames[id];
    wld::fld::party::EntryParam param{name, wld::fld::data::FindPartyData(name)};
    param.pos = mario->m_Position + math::Vec3(mario->m_Direction.isLeft() ? 2.0f : -2.0f, 0.0f, -0.2f);  // (behind him, or they stand in one place)
    const wld::fld::party::PartyHandle partner = manager->create(param);
    manager->addParty(partner.get(), false);
    partner->resetFollow(true);
    partner->show();
    partner->m_Dir = mario->m_Dir;
    partner->applyDir(true, false);
    Set(false, why);
    return true;
}

/** The script of a room: its file is called after the area ("gor_01_Npc", "aji"). */
bool IsRoomScript(const char* module) {
    for (int i = 0; i < 3; i++) {
        if (module[i] < 'a' || module[i] > 'z') {
            return false;
        }
    }
    const std::string area(module, 3);
    return (module[3] == '_' || module[3] == '\0') && area != "evt" && area != "btl" && area != "fld";
}

/** A scene of the room is what runs: its own script, while Mario can't walk. */
bool IsSceneRunning() {
    asIScriptContext* const context = asGetActiveContext();
    asIScriptFunction* const function = context != nullptr ? context->GetFunction(0) : nullptr;
    const char* const module = function != nullptr ? function->GetModuleName() : nullptr;
    if (module == nullptr || features::IsFieldFree()) {
        return false;
    }
    return IsRoomScript(module) || strncmp(module, "evt_lecture", 11) == 0 || strncmp(module, "evt_hakasetime", 14) == 0 ||
           strncmp(module, "evt_inn", 7) == 0;
}

// Only as long as it shows: a plate doesn't outlive the picture that a room or a battle has for its layouts.
game_ui::Plate* s_Plate = nullptr;
int s_PlateFrames = 0;

void ShowWord() {
    if (s_Plate == nullptr) {
        s_Plate = new game_ui::Plate(game_ui::PLATE_KEYS);
    }
    s_PlateFrames = 12;
    s_Plate->set(u"\ue0e0 " + paper_cut::ToGameText(portTrMessage("Go Alone")));
}

features::EachFrame s_Frame([] {
    if (s_Plate != nullptr && --s_PlateFrames <= 0) {
        delete s_Plate;
        s_Plate = nullptr;
    }
    if (s_IsLeaving && (GetPouch() == nullptr || pouch::g_PouchData->followingParty == 0)) {
        s_IsLeaving = false;
        if (GetPouch() != nullptr) {
            Set(true, "the partner rests");
        }
        return;
    }
    if (GetPouch() == nullptr || !IsOn()) {
        s_IsWished = s_IsWished && GetPouch() != nullptr;
        return;
    }
    if (pouch::g_PouchData->followingParty > 0) {
        Set(false, "a partner came out");
    } else if (!IsMarioOnHisOwn() && features::IsFieldFree()) {
        BringBack("somebody else plays along");
    }
});

/** For alone.as: the game's script that has the partner step behind Mario. */
as::ContextHandle Bye() {
    as::Context::current()->done();
    return as::g_Manager->createNamedContext("partner_wheel_bye", as::ScriptHandle(), "void party::party_bye()", 0, wld::fld::RUN_CTRL_PARTY,
                                             as::CONTEXT_MAIN_THREAD);
}
as::RegisterNamespace s_Namespace("partner_wheel");
as::RegisterGlobalFunction s_Bye("partner_wheel", asFUNCTION(Bye), "as::ContextHandle Bye()");

}  // namespace
}  // namespace partner_wheel
}  // namespace pce

using namespace pce::partner_wheel;

bool pce_IsMarioAlone() { return IsOn(); }

bool pce_IsRestWished() { return s_IsWished; }

bool pce_TakeRestWish() {
    const bool isWished = s_IsWished;
    s_IsWished = false;
    return isWished;
}

void pce_SendPartnerToRest() {
    static as::ScriptHandle s_Script;
    if (s_Script.get() == nullptr) {
        s_Script = pce::features::LoadScript("partner_wheel/alone.as");
    }
    if (s_Script.get() == nullptr || pouch::g_PouchData->followingParty <= 0) {
        return;
    }
    const as::ContextHandle context = as::g_Manager->createNamedContext("partner_wheel_rest", s_Script, "void partner_wheel::Rest()", 0,
                                                                        wld::fld::RUN_CTRL_MENU, as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        as::g_Manager->executeContext(context);
        s_IsLeaving = true;
    }
}

bool pce_PartyTabRests(s32 party, bool isChosen) {
    if (!IsOffered(party)) {
        return false;
    }
    ShowWord();
    if (isChosen) {
        s_IsWished = true;
    }
    return isChosen;
}

bool pce_WheelRests(s32 party) {
    if (!IsOffered(party)) {
        return false;
    }
    ShowWord();
    if ((hid::g_Manager->m_PadTrigger & hid::PAD_A) == 0) {
        return false;
    }
    s_IsWished = true;
    return true;
}

bool pce_SceneCallsPartner(bool isSpeaking) {
    static wld::fld::party::PartyHandle s_Coming;
    if (wld::fld::party::Party* const coming = s_Coming.get()) {
        if (coming == wld::fld::party::g_Manager->m_Following && !coming->isStateReady()) {
            return true;
        }
        s_Coming = wld::fld::party::PartyHandle();
        return false;
    }
    if (wld::fld::party::g_Manager->m_Following != nullptr || !IsOn() || pouch::g_PouchData->side != pouch::SIDE_MARIO ||
        (!isSpeaking && !IsSceneRunning()) || !BringBack("a scene has something for the partner")) {
        return false;
    }
    s_Coming = wld::fld::party::PartyHandle(wld::fld::party::g_Manager->m_Following);
    return !s_Coming->isStateReady();
}

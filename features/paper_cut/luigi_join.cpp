// How Luigi's partners join (Paper Cut's luigi_join_pc.c). Each stands in Rogueport after one of Luigi's stories, where the game
// itself puts him; from the end of that time until he joins, he waits in the same place. After the game's own line he asks to come
// along. He needn't wait for the partner whose place he takes (linked_members.cpp). Luigi points at the one beside him.
// Who has joined is with Mario, so the one in Rogueport is put away under the floor, as the GameCube version does it.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "port/superluigi.h"
#include "framework/kit.h"
#include "linked_members.h"
#include "luigi_join.h"
#include "text_tags.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "encore/luigis_partners.h"
#include "encore/open_world.h"
#include "encore/texts.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "port/luigi_join_words.h"
#include "port/luigi_setting.h"
#include "port/members.h"
#include "port/mod_host.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace {

using namespace pce;
using wld::fld::npc::Npc;

struct Friend {
    const char* model;  // the game's name for the character
    const char* waits;  // the name of the one who waits, ours
    const char* line;   // what the game has him say in Rogueport
    const char* tattle;  // and what Goombella says of him there
    const char* map;
    f32 x, y, z;  // as in the GameCube version (modes::ToRoom)
    int from;     // the story's point, in the GameCube version's numbers, from which he is there,
    int until;    // and the one up to which the game itself has him there
    const char* where;
};
/** In the order of their numbers, from 1. (Blooey: a step to the left of there, or Star Haven's pipe would hide him.) */
const Friend FRIENDS[] = {
    {"キック", "luigi_waits_1", "luigi_npc_01", "msg_kuri_npc_049", "gor_01", 360, 0, 300, 112, 163, "Rogueport's plaza"},
    {"チェリー", "luigi_waits_2", "luigi_npc_02", "msg_kuri_npc_096", "gor_03", 480, 0, -20, 164, 214, "Rogueport's west side"},
    {"トルク", "luigi_waits_3", "luigi_npc_03", "msg_kuri_npc_059", "gor_01", 160, 0, -240, 215, 260, "The bar in Rogueport"},
    {"ラクガン", "luigi_waits_4", "luigi_npc_04", "msg_kuri_npc_039", "gor_00", 460, 15, -210, 261, 338, "Rogueport Harbor"},
    {"ス・クリーミ", "luigi_waits_5", "luigi_npc_05", "msg_kuri_npc_113", "gor_04", 105, 0, 120, 339, 372, "Rogueport Station"},
    // (whom the game hasn't got: one of its Toads stands there with his figure, linked_paper_look.cpp)
    {"キノピオ", "luigi_waits_6", "pc_lj_hello6", "pc_lj_tattle6", "tik_07", -200, 0, 150, 1, 0, "Rogueport Sewers"},
};
const int FRIEND_COUNT = sizeof(FRIENDS) / sizeof(FRIENDS[0]);
const char* const LUIGI = "ルイージ";
const f32 AWAY_Y = -1000.0f;
const f32 LOST_Y = -50.0f;  // below it nobody stands in Rogueport

int GetMember(int number) { return PORT_MEMBER_LUIGI_FIRST + number - 1; }

/** Which of them has that model, 0: none. */
int FindFriend(const Npc* npc) {
    const char* const model = npc != nullptr && npc->m_Data != nullptr ? npc->m_Data->model : nullptr;
    for (int i = 0; i < FRIEND_COUNT; i++) {
        const bool isHe = i + 1 == PORT_SL_FRIEND_PATTY ? strcmp(npc != nullptr ? npc->m_Name : "", FRIENDS[i].waits) == 0
                                                        : model != nullptr && strcmp(model, FRIENDS[i].model) == 0;
        if (isHe) {
            return i + 1;
        }
    }
    return 0;
}

bool IsOn() { return linked::HasLuigisPartners() && !features::IsModeOn(); }
bool IsWithMario(int number) { return linked::HasJoined(GetMember(number)) || linked::IsAvailable(GetMember(number)); }
/** He stands where he waits: the game itself no longer has him in Rogueport. In the open world, where nobody's time has to come, always. */
bool HasTimeCome(int number) { return pce_IsOpenWorld() || modes::GetStory() > FRIENDS[number - 1].until; }

/** The friend whom the game or we have in this room, 0: nobody. */
int FindHere(int number) {
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        const int who = FindFriend(npc);
        if (who != 0 && (number == 0 || who == number) && npc->m_Position.get_y() > LOST_Y && npc->isVisible()) {
            return who;
        }
    }
    return 0;
}

void SetMessage(const char* label, const std::string& text) {
    portModsSetMessage(label, text.c_str());
    pce_IsSpokenText(label);  // in a speech balloon
}
std::string WithName(const char* line, int number) {
    std::string text = portTrMessage(line);
    const size_t at = text.find("%s");
    if (at != std::string::npos) {
        text.replace(at, 2, linked::GetName(GetMember(number)));
    }
    return text;
}

const as::ScriptHandle& GetScript() {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/luigi_join.as");
    }
    return s_Script;
}
bool Run(const char* name, const char* declaration) {
    return GetScript().get() != nullptr &&
           as::g_Manager->createNamedContext(name, GetScript(), declaration, 0, 0, as::CONTEXT_MAIN_THREAD).get() != nullptr;
}

// ----- after somebody's own talk -----

struct Talk {
    wld::fld::npc::NpcHandle npc;
    int number = 0;  // the friend, or whom Luigi points at
    bool isLuigi = false;
    bool isYes = false;
    int wait = 0;
};
Talk s_Talk;

void UpdateTalk() {
    if (s_Talk.wait == 0) {
        return;
    }
    if (features::IsFieldFree()) {
        s_Talk.wait = 0;
        Run("luigi_join", "void luigi_join::After()");
    } else {
        s_Talk.wait--;
    }
}

enum What { WHAT_NOTHING, WHAT_OFFER, WHAT_POINT };
s32 GetWhat() {
    as::Context::current()->done();
    const int number = s_Talk.number;
    if (s_Talk.npc.get() == nullptr || number == 0) {
        return WHAT_NOTHING;
    }
    if (s_Talk.isLuigi) {
        SetMessage("pc_lj_point", WithName(PORT_LUIGI_POINT_LINE, number));
        fprintf(stderr, "[luigi] he points at %s\n", linked::GetName(GetMember(number)).c_str());
        return WHAT_POINT;
    }
    pages::CloseAll();
    pages::Page page;
    page.text = [number] { return paper_cut::ToGameText(portTrMessage(portLuigiJoinVariant() ? kPortLuigiAskLuigi[number] : kPortLuigiAskOther[number])); };
    page.rows = [] {
        return std::vector<pages::Row>{{paper_cut::ToGameText(portTrMessage("Come along")), [] {
                                            s_Talk.isYes = true;
                                            pages::CloseAll();
                                        }},
                                       {paper_cut::ToGameText(portTrMessage("Not now")), [] { pages::CloseAll(); }}};
    };
    pages::Open(page);
    return WHAT_OFFER;
}
wld::fld::npc::NpcHandle GetTalker() {
    as::Context::current()->done();
    return s_Talk.npc;
}
/** "Yippee! Let's go!" */
bool IsYes() {
    as::Context::current()->done();
    if (s_Talk.isYes) {
        SetMessage("pc_lj_go", portTrMessage(kPortLuigiGo[s_Talk.number]));
    }
    return s_Talk.isYes;
}
void PutAway(Npc* npc) {
    npc->setCheckToHitMapLower(false);
    npc->m_Position.set_y(AWAY_Y);  // again and again, in case he falls or a script places him
    npc->hide();
}
void Join() {
    as::Context::current()->done();
    const int member = GetMember(s_Talk.number);
    fprintf(stderr, "[luigi] %s joined\n", linked::GetName(member).c_str());
    linked::Join(member);
    linked::Wear(linked::GetPlace(member), member);
    if (Npc* const npc = s_Talk.npc.get()) {
        PutAway(npc);  // (he walks beside Mario from now on)
    }
    pages::OpenText(paper_cut::ToGameText(WithName(PORT_LUIGI_JOINED_LINE, s_Talk.number).c_str()));
}

// ----- the ones who wait -----

int s_Coming = 0;

bool IsWaiting(int number) {
    const Friend& one = FRIENDS[number - 1];
    return IsOn() && (number != PORT_SL_FRIEND_PATTY || linked::HasPatty()) && pouch::g_PouchData->mapName == one.map && HasTimeCome(number) && !IsWithMario(number) && FindHere(number) == 0;
}
as::string GetWaitingName() {
    as::Context::current()->done();
    return FRIENDS[s_Coming - 1].waits;
}
as::string GetWaitingKind() {
    as::Context::current()->done();
    return FRIENDS[s_Coming - 1].model;
}
math::Vec3 GetWaitingPlace() {
    as::Context::current()->done();
    const Friend& one = FRIENDS[s_Coming - 1];
    return modes::ToRoom(one.map, one.x, one.y, one.z);
}
/** Whether the character is on the map but not ready yet; Mario may have left it meanwhile. */
bool IsComing(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const Npc* const npc = handle.get();
    return npc != nullptr && !npc->m_StateReady;
}
bool IsThere(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    return handle.get() != nullptr;
}
as::string GetLine(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const int number = FindFriend(handle.get());
    return number != 0 ? FRIENDS[number - 1].line : "";
}
as::string GetTattle(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const int number = FindFriend(handle.get());
    return number != 0 ? FRIENDS[number - 1].tattle : "";
}

void UpdateWaiting() {
    static int s_Wait = 0;
    static std::string s_Map;
    if (!features::IsInGame() || !features::IsFieldFree() || wld::fld::npc::g_Manager == nullptr) {
        s_Wait = 0;
        return;
    }
    if (s_Map != pouch::g_PouchData->mapName) {
        s_Map = pouch::g_PouchData->mapName;
        s_Wait = 0;
    }
    if (++s_Wait < 15) {  // (the room's own people are there by then)
        return;
    }
    s_Wait = 0;
    for (int number = 1; number <= FRIEND_COUNT; number++) {
        if (IsWaiting(number) && wld::fld::npc::g_Manager->find(FRIENDS[number - 1].waits) == nullptr) {
            s_Coming = number;
            if (number == PORT_SL_FRIEND_PATTY) {
                SetMessage("pc_lj_hello6", portTrMessage(PORT_LUIGI_PATTY_HELLO));
                SetMessage("pc_lj_tattle6", portTrMessage(PORT_LUIGI_PATTY_TATTLE));
            }
            fprintf(stderr, "[luigi] %s waits in %s\n", FRIENDS[number - 1].waits, s_Map.c_str());
            Run("luigi_waits", "void luigi_join::Enter()");
            return;
        }
    }
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame()) {
        s_Talk = Talk();
        return;
    }
    UpdateTalk();
    UpdateWaiting();
});

as::RegisterNamespace s_Namespace("luigi_join");
as::RegisterGlobalFunction s_GetWhat("luigi_join", asFUNCTION(GetWhat), "int GetWhat()");
as::RegisterGlobalFunction s_GetTalker("luigi_join", asFUNCTION(GetTalker), "npc::Handle GetTalker()");
as::RegisterGlobalFunction s_IsYes("luigi_join", asFUNCTION(IsYes), "bool IsYes()");
as::RegisterGlobalFunction s_Join("luigi_join", asFUNCTION(Join), "void Join()");
as::RegisterGlobalFunction s_GetWaitingName("luigi_join", asFUNCTION(GetWaitingName), "string GetWaitingName()");
as::RegisterGlobalFunction s_GetWaitingKind("luigi_join", asFUNCTION(GetWaitingKind), "string GetWaitingKind()");
as::RegisterGlobalFunction s_GetWaitingPlace("luigi_join", asFUNCTION(GetWaitingPlace), "math::Vec3 GetWaitingPlace()");
as::RegisterGlobalFunction s_IsComing("luigi_join", asFUNCTION(IsComing), "bool IsComing(npc::Handle person)");
as::RegisterGlobalFunction s_IsThere("luigi_join", asFUNCTION(IsThere), "bool IsThere(npc::Handle person)");
as::RegisterGlobalFunction s_GetLine("luigi_join", asFUNCTION(GetLine), "string GetLine(npc::Handle person)");
as::RegisterGlobalFunction s_GetTattle("luigi_join", asFUNCTION(GetTattle), "string GetTattle(npc::Handle person)");

}  // namespace

void pce_PutLuigisPartnersAway() {
    static s32 s_Wait = 0;
    if (++s_Wait < 10 || !linked::HasLuigisPartners() || !features::IsFieldFree() || wld::fld::npc::g_Manager == nullptr) {
        return;
    }
    s_Wait = 0;
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        const int number = FindFriend(npc);
        if (number != 0 && IsWithMario(number)) {
            PutAway(npc);
        }
    }
}

void pce_NpcTalked(Npc* npc) {
    if (!IsOn() || npc == nullptr || npc->m_Data == nullptr || npc->m_Data->model == nullptr) {
        return;
    }
    const bool isLuigi = strcmp(npc->m_Data->model, LUIGI) == 0;
    const int number = isLuigi ? FindHere(0) : FindFriend(npc);
    if (number == 0 || IsWithMario(number)) {
        return;
    }
    s_Talk = Talk();
    s_Talk.npc = wld::fld::npc::NpcHandle(npc);
    s_Talk.number = number;
    s_Talk.isLuigi = isLuigi;
    s_Talk.wait = 60;
}

std::vector<linked::WaitingFriend> linked::GetWaitingFriends() {
    std::vector<WaitingFriend> friends;
    for (int number = 1; number <= FRIEND_COUNT; number++) {
        const Friend& one = FRIENDS[number - 1];
        if (IsOn() && !IsWithMario(number) && (number != PORT_SL_FRIEND_PATTY || linked::HasPatty()) && (pce_IsOpenWorld() || modes::GetStory() >= one.from)) {
            friends.push_back({GetMember(number), one.where});
        }
    }
    return friends;
}

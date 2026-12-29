// "Sorry, Mario" (port/sorry.h): after the story Doopliss waits on the top floor of Creepy Steeple, Beldam and Marilyn in
// Twilight Town, each with an apology that is said once on a file. The words and where they stand are Paper Cut's.
#include <stdio.h>
#include <string.h>

#include <string>

#include "encore/texts.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "mode_kit/kit.h"
#include "port/mod_host.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace {

enum Who { DOOPLISS, BELDAM, MARILYN, WHO_COUNT };

struct Person {
    const char* name;
    const char* kind;  // the game's name for the character
    const char* map;
    f32 x, y, z;    // as in the GameCube version (modes::ToRoom)
    f32 direction;  // 270 looks to the left
    const char* tattle;
    const char* said;  // ours, in the save: the apology was heard
};
const Person PEOPLE[WHO_COUNT] = {
    // On his own rug, a step from the stairs where he first stood.
    {"sorry_doopliss", "ランペル", "jin_04", 70.0f, 670.0f, -30.0f, 270.0f, "pc_sorry_tattle_doopliss", "GSWF_PCE_SORRY_DOOPLISS"},
    // Side by side east of the square's middle, clear of the way across it.
    {"sorry_beldam", "マジョリン", "usu_00", 80.0f, 0.0f, 40.0f, 270.0f, "pc_sorry_tattle_beldam", "GSWF_PCE_SORRY_BELDAM"},
    {"sorry_marilyn", "マリリン", "usu_00", 135.0f, 0.0f, 40.0f, 270.0f, "pc_sorry_tattle_marilyn", "GSWF_PCE_SORRY_MARILYN"},
};

const char* const LINES[][2] = {
    {"pc_sorry_dp_00",
     "Oh. It's you. The REAL Mario. Great. Just great.<p>Go on, then. Laugh at the guy who lost his big starring "
     "role.<k>"},
    {"pc_sorry_dp_01",
     "...You're not laughing? Hmph. Then I suppose I'll have to say it.<p>Ahem! I, the great Doopliss, am... am... "
     "SORRY! For stealing your name, your body, your friends and your whole show!<p>There! I said it! And I'm never "
     "saying it again, so don't ask for an encore!<k>"},
    {"pc_sorry_dp_viv",
     "And you, Vivian... I called you a traitor back there. That was a cheap line, even for me.<k>"},
    {"pc_sorry_dp_r_viv",
     "...Thank you, Doopliss. That's the nicest thing you've ever said.<k>"},
    {"pc_sorry_dp_02",
     "What, you want an encore? Forget it! That apology was a one-night-only show!<p>...OK, fine. I'm still sorry. "
     "Now shoo! I'm rehearsing!<k>"},
    {"pc_sorry_bd_00",
     "Well, well. If it isn't the mustached meddler himself.<p>Hmph! Don't look at me like that. I'm only here "
     "because Vivian made me promise to be... nicer.<k>"},
    {"pc_sorry_bd_01",
     "So. I am... s-s... sor... Ugh! SORRY! There! For the ice, the Super Bombomb, the Shadow Queen... all of "
     "it.<p>And if you tell anyone I said that, I'll freeze your mustache solid!<k>"},
    {"pc_sorry_bd_viv",
     "And Vivian, darling... I haven't been mean to you once all week. Not even a tiny bit. You saw that, didn't "
     "you?<k>"},
    {"pc_sorry_bd_r_viv",
     "I saw, Beldam. Keep it up, OK?<k>"},
    {"pc_sorry_bd_02",
     "What? I've already apologized! Once is more than any meddler deserves.<p>...Hmph. Are you eating well? Not "
     "that I care.<k>"},
    {"pc_sorry_mr_00",
     "Nnnngh...<p>Nngh. Nnnngh nngh...<p>...S-sowwy.<k>"},
    {"pc_sorry_mr_r_viv",
     "Marilyn means it, Mario. She told me she felt bad about zapping you. ...Well, she grunted it. I could "
     "tell.<k>"},
    {"pc_sorry_mr_02",
     "Nngh! Nnngh nngh!<k>"},
    // Goombella's of them
    {"pc_sorry_tattle_doopliss",
     "That's Doopliss. He's the one who stole your name and your body, and took your place on our "
     "adventure!<p>Looks like he's been hiding up here ever since, rehearsing an apology.<p>Honestly? I think he "
     "means it. He's just way too dramatic to say it like a normal person.<k>"},
    {"pc_sorry_tattle_beldam",
     "That's Beldam, the oldest of the Shadow Sirens. She bossed Vivian around and tried to stop us everywhere we "
     "went!<p>She promised Vivian she'd never be mean to her again. I guess saying sorry to you is part of the "
     "deal.<p>She's trying SO hard not to look like she means it... but I think she kinda does!<k>"},
    {"pc_sorry_tattle_marilyn",
     "That's Marilyn, the middle Shadow Siren. She's super strong and super quiet. She mostly just grunts.<p>She "
     "zapped us with lightning plenty of times, but look at her now! She can't even look you in the eye.<p>I think"
     " that's a Marilyn apology, Mario. From her, that's a lot!<k>"},
};

void SetWords() {
    for (const auto& line : LINES) {
        portModsSetMessage(line[0], portTrMessage(line[1]));
        if (strstr(line[0], "_tattle_") == nullptr) {
            pce_IsSpokenText(line[0]);  // in a speech balloon
        }
    }
}

as::ContextHandle s_Context;
int s_Coming = 0;

/** After the way home from the ending, in the player's own story. */
bool IsWanted() {
    return !features::IsModeOn() && pouch::g_PouchData->side == pouch::SIDE_MARIO && portStateSyncOn() == 0 && !portReplayActive() &&
           pouch::GswEvent().CompareLE("STG9_02");
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame() || !features::IsFieldFree() || !IsWanted()) {
        return;
    }
    const as::Context* const context = s_Context.get();
    if (context != nullptr && context->m_State == as::Context::STATE_RUNNING) {
        return;
    }
    for (s_Coming = 0; s_Coming < WHO_COUNT; s_Coming++) {
        const Person& person = PEOPLE[s_Coming];
        if (pouch::g_PouchData->mapName == person.map && wld::fld::g_Manager->m_NpcManager->find(person.name) == nullptr) {
            break;
        }
    }
    if (s_Coming == WHO_COUNT) {
        return;
    }
    static as::ScriptHandle& s_Script = *new as::ScriptHandle(features::LoadScript("sorry/sorry.as"));  // (never deleted)
    if (s_Script.get() != nullptr) {
        fprintf(stderr, "[sorry] %s comes to %s\n", PEOPLE[s_Coming].name, PEOPLE[s_Coming].map);
        s_Context = as::g_Manager->createNamedContext("sorry", s_Script, "void sorry::Enter()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// For the script
// ---------------------------------------------------------------------------------------------------------------------

as::string GetName() {
    as::Context::current()->done();
    return PEOPLE[s_Coming].name;
}
as::string GetKind() {
    as::Context::current()->done();
    return PEOPLE[s_Coming].kind;
}
enum Part { PART_X, PART_Y, PART_Z, PART_DIRECTION };
f32 GetPart(s32 part) {
    as::Context::current()->done();
    const Person& person = PEOPLE[s_Coming];
    const math::Vec3 place = modes::ToRoom(person.map, person.x, person.y, person.z);
    return part == PART_X ? place.get_x() : part == PART_Y ? place.get_y() : part == PART_Z ? place.get_z() : person.direction;
}
/** Whether the character is on the map but not ready yet; Mario may have left it meanwhile. */
bool IsComing(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const wld::fld::npc::Npc* const npc = handle.get();
    return npc != nullptr && !npc->m_StateReady;
}
bool IsThere(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    if (wld::fld::npc::Npc* const npc = handle.get()) {
        SetWords();
        npc->m_HelpLabel = PEOPLE[s_Coming].tattle;
        return true;
    }
    return false;
}
/** A talk begins: the words in the menu's language of now. Which of the three it is. */
s32 Begin(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    SetWords();
    const wld::fld::npc::Npc* const npc = handle.get();
    for (s32 who = 0; who < WHO_COUNT; who++) {
        if (npc != nullptr && wld::fld::g_Manager->m_NpcManager->find(PEOPLE[who].name) == npc) {
            return who;
        }
    }
    return -1;
}
bool IsSaid(s32 who) {
    as::Context::current()->done();
    return pouch::g_Switch->getGswf(PEOPLE[who].said);
}
void SetSaid(s32 who) {
    as::Context::current()->done();
    pouch::g_Switch->setGswf(PEOPLE[who].said, true);
    fprintf(stderr, "[sorry] %s has said it\n", PEOPLE[who].name);
}
bool IsVivianThere() {
    as::Context::current()->done();
    return pouch::g_PouchData->followingParty == pouch::PARTY_VIVIAN;
}

as::RegisterNamespace s_Namespace("sorry");
as::RegisterGlobalFunction s_GetName("sorry", asFUNCTION(GetName), "string GetName()");
as::RegisterGlobalFunction s_GetKind("sorry", asFUNCTION(GetKind), "string GetKind()");
as::RegisterGlobalFunction s_GetPart("sorry", asFUNCTION(GetPart), "as_f32 GetPart(int part)");
as::RegisterGlobalFunction s_IsComing("sorry", asFUNCTION(IsComing), "bool IsComing(npc::Handle person)");
as::RegisterGlobalFunction s_IsThere("sorry", asFUNCTION(IsThere), "bool IsThere(npc::Handle person)");
as::RegisterGlobalFunction s_Begin("sorry", asFUNCTION(Begin), "int Begin(npc::Handle person)");
as::RegisterGlobalFunction s_IsSaid("sorry", asFUNCTION(IsSaid), "bool IsSaid(int who)");
as::RegisterGlobalFunction s_SetSaid("sorry", asFUNCTION(SetSaid), "void SetSaid(int who)");
as::RegisterGlobalFunction s_IsVivianThere("sorry", asFUNCTION(IsVivianThere), "bool IsVivianThere()");

}  // namespace
}  // namespace pce

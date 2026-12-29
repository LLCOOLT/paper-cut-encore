// What single rooms ask in an open world. The GameCube game's scripts were given questions of their own for this; here the
// scripts stay as they are, and the answer they get about the story, a thing in Mario's bag or a choice is another one while
// the function that asks is one of these.
#include "world_open.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>

#include "angelscript.h"
#include "encore/open_world.h"
#include "encore/story.h"
#include "port/open_world.h"
#include "port/open_world_host.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "world_numbers.h"
#include "world_open_scenes.h"

namespace {

bool IsRoom(const char* map) { return strcmp(portOpenHostMap(), map) == 0; }

/** The name of the script function that runs now, or of the one that called it, and so on; "" past the last. */
const char* GetFunction(asUINT level) {
    asIScriptContext* const context = asGetActiveContext();
    asIScriptFunction* const function = context != nullptr && level < context->GetCallstackSize() ? context->GetFunction(level) : nullptr;
    return function != nullptr && function->GetName() != nullptr ? function->GetName() : "";
}
bool IsIn(const char* name) { return strcmp(GetFunction(0), name) == 0; }

int GetStepOf(const char* event) { return pce::paper_cut::GetStoryStep(pouch::pce_FindStoryEvent(event)); }

}  // namespace

namespace pce {
namespace paper_cut {

bool IsInScript(const char* name) {
    asIScriptContext* const context = asGetActiveContext();
    const asUINT count = context != nullptr ? context->GetCallstackSize() : 0;
    for (asUINT i = 0; i < count; i++) {
        if (strcmp(GetFunction(i), name) == 0) {
            return true;
        }
    }
    return false;
}

void RoomEntered() {}

// Punio joins in the sewers before chapter 2 and is there in its scenes, which don't ask whether he is. An open world passes that
// scene by, and Mario can leave the forest or come to it at any step.
void PrepareGuide() {
    const s32 GUIDE = 11;
    pouch::PouchData* const pouch = pouch::g_PouchData;
    if (!pce_IsOpenWorld() || pouch->side != pouch::SIDE_MARIO) {
        return;
    }
    PrepareRoom();
    // The chapters' scenes need a partner beside Mario. The first one who came from a server or as a find may not have been called.
    for (s32 i = 1; pouch->followingParty == 0 && i < pouch::PARTY_COUNT; i++) {
        if (pouch->party[i].joined && !pouch->kagemarioMode && portOpenHostStory() >= GetStepOf("STG0_END")) {
            pouch->followingParty = pouch->followerPartyId = i;
        }
    }
    const std::string room = pouch->mapName.c_str();
    const int story = portOpenChapterStory(2);
    const bool isForest = room.compare(0, 4, "win_") == 0 || room.compare(0, 4, "mri_") == 0;
    // By the pipe he comes out of his hiding place by himself, but for the first time.
    const bool isPipe = room == "win_06" && story >= GetStepOf("STG2_00");
    const bool isWith = (story >= GetStepOf("STG1_END") && story < GetStepOf("STG2_02")) ||
                        (story >= GetStepOf("STG2_03_02") && story < GetStepOf("STG2_10")) ||
                        (story == GetStepOf("STG2_10") && pouch::g_Switch->getGswf("GSWF_MRI_00_DOOR1ST"));
    if (isForest && isWith && !isPipe && pouch->exParty == 0) {
        pouch->exParty = GUIDE;
    } else if (pouch->exParty == GUIDE && !(isForest && isWith)) {
        pouch->exParty = 0;
    }
}

void PrepareQuestion() {
    if (!IsRoom("gor_04")) {
        return;
    }
    // The station has the blimp of chapter 3 and the train of chapter 6: whose scene it is, tells its function's name.
    const char* const function = GetFunction(0);
    if (strstr(function, "ekiin") != nullptr || strstr(function, "train") != nullptr || strstr(function, "Train") != nullptr) {
        portOpenRoomChapter(6);
    } else if (strstr(function, "ikou") != nullptr) {
        portOpenRoomChapter(3);
    }
}

int GetRoomStory(int story) {
    if (IsRoom("tik_00") && (IsIn("entry_sw") || IsIn("tensou_sw_core") || IsIn("tensou_event")) && portOpenMoonAgain()) {
        // The way to the moon stays open after its fortress is gone: what lies there can be needed still.
        return GetStepOf("STG7_26") - 1;
    }
    if (IsRoom("aji_00") && IsIn("start") && portOpenMoonAgain()) {
        return GetStepOf("STG7_25") - 1;
    }
    if (IsRoom("bom_01") && IsIn("_talk_soncho") && story < GetStepOf("STG7_05") && !portOpenTripReady(2)) {
        // The cannon, from whose far end there is no way back before the chapter's.
        SayNext(portTr("Once you're up there, there's no way back down until the job's done.<p>Get everything you'll need first,<p>then come see me!<k>"));
        return GetStepOf("STG7_05");
    }
    if (IsIn("check_match_make_sub") && portOpenRanksBook(IsRoom("tou_10") ? 1 : 0)) {
        // A story that ran ahead of the ranks doesn't stop the matches.
        return GetStepOf("STG3_20_00") - 1;
    }
    if (IsRoom("pik_00") && strncmp(GetFunction(0), "talk_", 5) == 0 && strstr(GetFunction(0), "ekiin") == nullptr) {
        return portOpenStoryCaseNpc(story, GetStepOf("STG7_02"));
    }
    return story;
}

bool AnswerRoom(int step, pce_StoryQuestion question, int* story) {
    if (question == PCE_STORY_PAST && IsRoom("tik_05") && IsIn("setDoorStarStone")) {
        // The star of each chapter on the door, by the stars Mario has instead of the chapters that lie behind him.
        static const char* const ENDS[] = {"STG1_30", "STG2_40", "STG3_50", "STG4_30", "STG5_60", "STG6_70", "STG7_52"};
        for (int i = 0; i < static_cast<int>(std::size(ENDS)); i++) {
            if (step == GetStepOf(ENDS[i])) {
                *story = portOpenStarShown(i + 1) ? std::max(*story, step) : step - 1;
                return true;
            }
        }
    }
    if (question == PCE_STORY_BEFORE && IsRoom("usu_00") && step == GetStepOf("STG4_15_02") && portOpenNamelessMayLeave()) {
        *story = step;  // the pipe out of Twilight Town works without his name too: what gives it back can lie elsewhere
        return true;
    }
    if (question == PCE_STORY_AT && IsRoom("jin_04") && *story == step && step == GetStepOf("STG4_10") - 1 && !MayFightDoopliss()) {
        *story = step + 1;
        return true;
    }
    if (question == PCE_STORY_BEFORE && IsRoom("tou_04") && IsIn("talk_g_4") && step == GetStepOf("STG3_03") && IsOfficeOpen()) {
        *story = step - 1;  // as before the first match the guard steps aside and lets Mario in
        return true;
    }
    if (question == PCE_STORY_PAST && IsRoom("pik_00") && IsIn("start") && step == GetStepOf("STG6_54") && *story < GetStepOf("STG6_00") &&
        portOpenStationSays() != nullptr) {
        // The platform's door leads straight into the train. While Mario may not ride yet, the attendant is asked at the door, as
        // after the chapter, and says why (pce_AnswerOpenChoice).
        *story = step;
        return true;
    }
    return false;
}

bool LeavesStory(int step) { return IsRoom("tou_10") && step == GetStepOf("STG3_20_03") && portOpenYellowBlockEarly(); }

}  // namespace paper_cut
}  // namespace pce

bool pce_HidesOpenItem(const char* id) {
    if (!pce_IsOpenWorld()) {
        return false;
    }
    if (IsRoom("gor_01") && strcmp(id, "ITEM_KEY_HAMMER_LV3") == 0) {
        return true;  // the chest on the roof holds what the seed put there, whatever hammer Mario has
    }
    if (IsRoom("tou_06") && strcmp(id, "ITEM_KEY_KEY_TOU_NANIKA") == 0 && portOpenStorageKeyEarly()) {
        return true;
    }
    for (int number = 1; number < 0x80; number++) {
        const char* const name = pce::paper_cut::FindItem(number);
        if (name != nullptr && strcmp(name, id) == 0) {
            return portOpenItemEarly(number) != 0;
        }
    }
    return false;
}

bool pce_KeepsOpenItem(const char* id) {
    if (!pce_IsOpenWorld() || strncmp(id, "ITEM_KEY_KEY_", 13) != 0) {
        return false;
    }
    const char* const one = pce_GetOpenItem(id);
    for (const int number : {0x16, 0x17}) {
        const char* const key = pce::paper_cut::FindItem(number);
        if (key != nullptr && (strcmp(key, id) == 0 || strcmp(key, one) == 0)) {
            return (IsRoom("jin_08") && portOpenSteepleKeyKept() != 0) || portOpenLockKeepsKey(number) != 0;
        }
    }
    return false;
}

s32 pce_AnswerOpenChoice(s32 choice) {
    if (choice != 0 || !pce_IsOpenWorld()) {
        return choice;
    }
    // The rides from whose far end there is no way back before the chapter's: as after a "no", but he says why.
    static const struct {
        const char *map, *function;
        int trip;
        const char* text;
    } RIDES[] = {
        {"gor_04", "ekiin_talk_main", 1, "Once we leave, this train doesn't stop until the end of the line.<p>Better get ready first.<p>Something you'll need on the way isn't with you yet!<k>"},
        {"gor_04", "hikosenkakari_talk", 3, "Hold it!<p>Where this blimp is headed today, there's no flight back until the job's done.<p>Something you'll need out there isn't with you yet!<k>"},
        {"gor_00", "marco_talk", 0, "Hold on!<p>Once we set sail, there's no coming back until the job's done.<p>Make sure you've got everything you'll need out there first!<k>"},
    };
    for (const auto& ride : RIDES) {
        if (IsRoom(ride.map) && pce::paper_cut::IsInScript(ride.function) && !portOpenTripReady(ride.trip)) {
            pce::paper_cut::SayNext(portTr(ride.text));
            return 1;
        }
    }
    if (IsRoom("pik_00") && pce::paper_cut::IsInScript("talk_ekiin_evt_train")) {
        // The train back can be boarded before its chapter has begun: the attendant asks for what the way there needs.
        const char* const says = portOpenStationSays();
        if (says != nullptr) {
            // Without a ticket too: this area has no line about one, and the ticket is among what he will need.
            pce::paper_cut::SayNext(portTr(RIDES[0].text));
            return 1;
        }
        if (portOpenChapterStory(6) < GetStepOf("STG6_00")) {
            // What was missing has come meanwhile. This ride goes home and would pass the chapter by: the door is the way in.
            pce::tools::WhenFree([] { pce::tools::Warp("pik_00", "n_bero", nullptr); });
            return 1;
        }
    }
    return choice;
}

extern "C" {

void portOpenHostShadowOff(void) { pouch::g_PouchData->kagemarioMode = false; }
void portOpenHostEggGone(void) { pouch::g_PouchData->exParty = 0; }

// (what the Atomic Boo throws out is made by a scene here, and is the seed's as it comes: world_placing.cpp)
int portOpenHostBooItem(void) { return 0; }

}  // extern "C"

// The steps of the story that a way round their room would leave out. The game sets the story on in one room each: a file
// that comes to Rogueport without having walked through it (fast travel, a mode's way home, an older version's pipe) would
// find the pedestal dead and nothing left to do. Here the step is caught up in the room he comes to. As in Paper Cut
// (port/src/common/owed_mail_pc.c, story_line_pc.c); that the story never goes back is the game's own rule
// (GswEvent::set_v in game/src/pouch/script.cpp), and its chests stay where they are for a file that went past them.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../mode_kit/kit.h"
#include "../tool_kit/tools.h"
#include "../travel/travel.h"
#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/pages.h"
#include "encore/restart.h"
#include "encore/story.h"
#include "port/open_world.h"
#include "port/screening.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/data/ui_mail_data.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace owed_scenes {
namespace {

/** The letter called `name`, from the game's own list of mails; null if there is none. */
const wld::fld::data::UIMailData* FindMail(const char* name) {
    if (g_Wld == nullptr || g_Wld->m_UiData.get() == nullptr) {
        return nullptr;
    }
    const auto* mail = static_cast<const wld::fld::data::UIMailData*>(
        g_Wld->m_UiData.getAs<wld::res::ResElf>()->m_File->getSymbol("wld::fld::data::s_UIMailData"));
    for (; mail != nullptr && mail->name != nullptr; mail++) {
        if (strcmp(mail->name, name) == 0) {
            return mail;
        }
    }
    return nullptr;
}

const char FOLDER[] = "owed_scenes/owed_scenes.as";

/** Each mail: the event its room waits at, the one it leaves, the room, and those of Rogueport and the sewers before it. */
struct Mail {
    const char* waits;
    const char* gives;
    const char* mail;  // null: a step without one
    const char* room;
    const char* before;
    const char* only;  // the step is needed in this room only
};
const Mail MAILS[] = {
    {"STG1_20", "STG1_21", "MAIL_ID_STG1_FROM_PEACH", "hei_01", nullptr, nullptr},
    {"STG2_26", "STG2_27", "MAIL_ID_STG2_FROM_PEACH", "win_01", nullptr, nullptr},
    {"STG3_34", "STG3_35", "MAIL_ID_STG3_FROM_PEACH", "gor_03", "gor_04", nullptr},
    {"STG4_16", "STG4_17", "MAIL_ID_STG4_FROM_PEACH", "tik_07", "tik_08", nullptr},
    {"STG5_59", "STG5_59_01", "MAIL_ID_STG5_FROM_PEACH", "gor_00", nullptr, nullptr},
    {"STG6_56", "STG6_57", "MAIL_ID_STG6_FROM_PEACH", "gor_04", nullptr, nullptr},
    // Chapter 2's beginning: the Puni runs off as Mario comes into tik_04, and tik_03's meeting waits for that.
    {"STG1_31", "STG1_32", nullptr, "tik_04", nullptr, "tik_03"},
};

const Mail* s_Mail = nullptr;  // to be read as soon as Mario stands free
bool s_IsReading = false;

const char* GetStory() { return pouch::g_PouchData->gswEvent; }
bool IsAt(const char* event) { return strcmp(GetStory(), event) == 0; }
bool IsReached(const char* event) { return pouch::pce_FindStoryEvent(GetStory()) >= pouch::pce_FindStoryEvent(event); }
bool IsIn(const std::string& room, const char* area) { return room.compare(0, strlen(area), area) == 0; }

/** The file's own story, played by Mario: no mode, level, visit or screening, and no world whose order is another. */
bool IsOwnStory() {
    return pouch::g_PouchData != nullptr && !features::IsModeOn() && !pce_KeepsFile() && portOpenOn() == 0 &&
           portScreeningActive() < 0 && portStateSyncOn() == 0;
}

/** Rooms that are no part of the world to walk: scenes, minigames, the Pit and Bowser's stages. */
bool IsInWorld(const std::string& room) {
    static const char* const OTHERS[] = {"aaa_", "dmo_", "end_", "sys_", "yuu_", "jon_", "kpa_"};
    return std::none_of(std::begin(OTHERS), std::end(OTHERS), [&room](const char* area) { return IsIn(room, area); });
}

// ---------------------------------------------------------------------------------------------------------------------
// Back to where the story waits
// ---------------------------------------------------------------------------------------------------------------------

/** Where the story keeps Mario from `from` until `to`, with no way of the game's own back in. */
struct Stretch {
    const char *from, *to;
    const char* inside[4];
    const char* text;  // Paper Cut's, in English
};
const Stretch STRETCHES[] = {
    {"STG5_11", "STG5_58", {"muj_", "dou_"}, "The story is waiting on Keelhaul Key, and no ship sails there yet. Go back now?"},
    {"STG6_01", "STG6_54", {"rsh_", "hom_", "eki_", "pik_"}, "The story is waiting on the Excess Express. Go back now?"},
    {"STG7_06", "STG7_26", {"moo_", "aji_"},
     "The story is waiting on the Moon, and the cannon won't fire again. Go back now?"},
};

/** The room and the way into it. */
struct Place {
    std::string room, entrance;
};
Place GetWayBack(const Stretch& stretch) {
    if (stretch.from == STRETCHES[0].from) {
        return {"muj_00", "e_bero"};
    }
    if (stretch.from == STRETCHES[2].from) {
        return {"moo_00", "e_bero"};
    }
    // The train, and where it stands by then.
    if (IsReached("STG6_27") && !IsReached("STG6_43")) {
        return {"hom_00", "n_bero_1"};
    }
    return IsReached("STG6_49") ? Place{"pik_00", "n_bero"} : Place{"rsh_02", "w_bero"};
}

/** The stretch that the file has left though the story waits in it; null for none. */
const Stretch* FindLeft(const std::string& room) {
    for (const Stretch& stretch : STRETCHES) {
        if (!IsReached(stretch.from) || IsReached(stretch.to)) {
            continue;
        }
        const bool isOutside = IsIn(room, "gor_") || IsIn(room, "tik_") || IsIn(room, "bom_");
        // The fortress's teleporter goes both ways, once Mario has come out of its house in the sewers.
        const bool hasTeleporter =
            stretch.from == STRETCHES[2].from &&
            (pouch::g_Switch->getGswf("GSWF_TIK_00_TENSOU_DOOR") ||
             (room == "tik_00" && (pouch::g_Switch->getGswf("GSWF_TIK_00_TENSOU") || pouch::g_Switch->getGswf("GSWF_TIK_00_AJI2TIK_00"))));
        // (chapter 6 has no door to Poshley Heights before the train is there)
        const bool isTooEarly = stretch.from == STRETCHES[1].from && !IsReached("STG6_48_01") && IsIn(room, "pik_");
        return (isOutside && !hasTeleporter) || isTooEarly ? &stretch : nullptr;
    }
    return nullptr;
}

std::string s_AskedIn;  // the area where the question was put: once each time Mario comes into one
int s_FreeFrames = 0;

void Ask(const Stretch& stretch) {
    const std::string room = pouch::g_PouchData->mapName;
    s_AskedIn = room.substr(0, 4);
    fprintf(stderr, "[owed] asked back in %s at %s\n", room.c_str(), GetStory());
    features::Page page;
    page.text = [&stretch] { return features::ToWide(portTr(stretch.text)); };
    page.rows = [&stretch] {
        std::vector<features::Page::Row> rows;
        rows.push_back({features::ToWide(portTr("Yes")), [&stretch] {
            const Place place = GetWayBack(stretch);
            features::CloseAllPages();
            fprintf(stderr, "[owed] back to %s %s\n", place.room.c_str(), place.entrance.c_str());
            travel::RequestTravel(place.room, place.entrance);
        }});
        rows.push_back({features::ToWide(portTr("No")), [] { features::CloseAllPages(); }});
        return rows;
    };
    features::OpenPage(page);
}

/** The game loads its script of the mails only with a room that has one. */
void LoadMailScript() {
    static as::ScriptHandle& s_MailScript = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_MailScript.get() == nullptr) {
        s_MailScript = as::g_Manager->openScriptNow("contents:/script/wld/fld/evt/evt_mail.bin", true, true);
        if (s_MailScript.get() == nullptr || !as::g_Manager->buildScript(s_MailScript, true)) {
            fprintf(stderr, "[owed] the script of the mails can't be loaded\n");
        }
    }
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame()) {
        s_AskedIn.clear();
        s_Mail = nullptr;
        s_IsReading = false;
        s_FreeFrames = 0;
        return;
    }
    s_FreeFrames = features::IsFieldFree() && !features::IsPageOpen() ? s_FreeFrames + 1 : 0;
    if (s_FreeFrames < 15) {
        return;
    }
    if (s_Mail != nullptr) {
        if (!s_IsReading) {
            LoadMailScript();
            s_IsReading = modes::RunScript(FOLDER, "owed_scenes::Mail");
        }
        return;
    }
    const std::string room = pouch::g_PouchData->mapName;
    if (!s_AskedIn.empty() && !IsIn(room, s_AskedIn.c_str())) {
        s_AskedIn.clear();
    }
    if (s_AskedIn.empty() && IsOwnStory() && !pce_IsPractice()) {
        if (const Stretch* stretch = FindLeft(room)) {
            Ask(*stretch);
        }
    }
});

// For the script.
as::string GetMail() {
    as::Context::current()->done();
    return s_Mail != nullptr ? s_Mail->mail : "";
}
as::string GetLetter() {
    as::Context::current()->done();
    const wld::fld::data::UIMailData* mail = s_Mail != nullptr ? FindMail(s_Mail->mail) : nullptr;
    return mail != nullptr && mail->body != nullptr ? mail->body : "";
}
void Done() {
    as::Context::current()->done();
    s_Mail = nullptr;
    s_IsReading = false;
}
as::RegisterNamespace s_Namespace("owed");
as::RegisterGlobalFunction s_GetMail("owed", asFUNCTION(GetMail), "string GetMail()");
as::RegisterGlobalFunction s_GetLetter("owed", asFUNCTION(GetLetter), "string GetLetter()");
as::RegisterGlobalFunction s_Done("owed", asFUNCTION(Done), "void Done()");

}  // namespace

/** A room is about to be made, whose scripts read the story next. */
void OpenRoom(const std::string& room) {
    // Every way to the pedestal leads through Rogueport and its sewers.
    if (!IsOwnStory() || (!IsIn(room, "gor_") && !IsIn(room, "tik_"))) {
        return;
    }
    for (const Mail& mail : MAILS) {
        if (!IsAt(mail.waits)) {
            continue;
        }
        if (room == mail.room || (mail.before != nullptr && room == mail.before) || (mail.only != nullptr && room != mail.only)) {
            return;  // (its own room plays it, now or next)
        }
        pouch::GswEvent().set_v(mail.gives);
        s_Mail = mail.mail != nullptr ? &mail : nullptr;
        fprintf(stderr, "[owed] %s: the step %s of %s was left out: now %s\n", room.c_str(), mail.waits, mail.room, mail.gives);
        return;
    }
}

/** The end of chapter 7: TEC's farewell, the fortress's end and Professor Frankly by the door each belong to one way. */
void Leave(wld::fld::maplink::LinkNode* link) {
    const std::string next = link->nextMapOrNull() != nullptr ? link->nextMapOrNull() : "";
    if (!IsOwnStory() || next.empty() || !IsInWorld(next)) {
        return;
    }
    const std::string room = pouch::g_PouchData->mapName;
    const bool isInside = IsIn(next, "aji_") || IsIn(next, "moo_");
    if (IsAt("STG7_25_00_1") && !isInside) {
        link->m_NextMap = "aji_17";
        link->m_NextName = "w_bero";
    } else if (IsAt("STG7_25") && !isInside) {
        link->m_NextMap = "moo_04";
        link->m_NextName = "from_aji_07";
    } else if (IsAt("STG7_26") && next != "tik_00") {
        pouch::GswEvent().set_v("STG7_50");
    } else if (IsReached("STG6_01") && !IsReached("STG6_54") && IsIn(room, "gor_04") && IsIn(next, "rsh_")) {
        // On board at Rogueport the train is where the story has it by now.
        const Place place = GetWayBack(STRETCHES[1]);
        link->m_NextMap = place.room;
        link->m_NextName = place.entrance;
    } else {
        return;
    }
    fprintf(stderr, "[owed] %s to %s at %s: %s %s\n", room.c_str(), next.c_str(), GetStory(), link->nextMapOrNull(),
            link->m_NextName.c_str());
}

}  // namespace owed_scenes
}  // namespace pce

void pce_RoomOpens() {
    if (pouch::g_PouchData != nullptr) {
        pce::owed_scenes::OpenRoom(pouch::g_PouchData->mapName);
    }
}

void pce_StoryExit(wld::fld::maplink::LinkNode* link) {
    if (pouch::g_PouchData != nullptr) {
        pce::owed_scenes::Leave(link);
    }
}

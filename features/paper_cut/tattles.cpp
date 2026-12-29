// Goombella's Tattle on the field for Paper Cut's own people, in Paper Cut's words and the language that is played
// (extern/paper_cut/src/aurora/npc_tattles_aurora.c). The game's people have a label each for it; ours have none, and she would talk
// about the room instead. One without words of his own gets the line in which she doesn't know him.
#include "encore/tattles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <iterator>
#include <map>
#include <string>

#include "encore/features.h"
#include "encore/texts.h"
#include "framework/package.h"
#include "linked_fights.h"
#include "linked_joining.h"
#include "linked_members.h"
#include "msg/manager.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/labs.h"
#include "port/pm64_text.h"
#include "port/pit1000.h"
#include "port/postgame.h"
#include "port/postgame_extra.h"
#include "port/qol.h"
#include "port/rogue.h"
#include "port/tattles_log.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "screening_room/screening_room.h"
#include "star_haven/haven.h"
#include "text_tags.h"
#include "trophy_shelf/trophy_shelf.h"
#include "wld/fld/npc/npc.h"

namespace {

std::map<std::string, const char*>& GetWords() {
    static std::map<std::string, const char*> s_Words;
    return s_Words;
}

void TakeWords(const PortPgText* texts, int count) {
    for (int i = 0; i < count; i++) {
        GetWords()[texts[i].tag] = texts[i].english;
    }
}

}  // namespace

// The table itself is only in this file of Paper Cut's.
#define portPgAddTexts TakeWords
#define portNpcTattlesRegister RegisterTattles
#include "../../extern/paper_cut/src/aurora/npc_tattles_aurora.c"
#undef portPgAddTexts
#undef portNpcTattlesRegister

namespace {

using namespace pce;

/** Our people by the name that they have on the map, and Paper Cut's tag for them. */
const char* const kPeople[][2] = {
    {"new_items_merchant", "pc_merchant"},       {"linked_rowf", "pc_pm64_rowf"},       {"people_dark_boo", "pc_darkboo"},
    {"people_detective", "pc_rsh_det"},          {"people_dining_car", "pc_rsh_wit1"},  {"people_front_car", "pc_rsh_wit2"},
    {"people_coach", "pc_trial_coach"},          {"world_entrances_pit", "pc_we_pit"},  {"world_entrances_door", "pc_we_door"},
    {"world_entrances_arena", "pc_we_clerk"},    {"world_entrances_plaza", "pc_we_stage"}, {"after_story_quiz", "pg_quiz_boo"},
    {"after_story_editor", "pg_news_editor"},    {"after_story_reader", "pg_news_reader"}, {"after_story_seller", "pg_token_seller"},
    {"after_story_hawk", "pg_rawk_hawk"},        {"paper_cut_usher", "pb_usher"},          {"people_wanted_toad", "pc_wp_toad"},
    {"photo_jobs_reporter", "pc_sj_reporter"},
};

/** Those that come in numbers: the number follows the name, and the tag. */
const char* const kNumbered[][2] = {{"your_troubles_", "pc_ptr_client"}, {"linked_npc_", "pc_np_home%d"}, {"visits_", "pc_home_%d"}};

/** The names that Paper Cut's features give to those whom they put in a room; no one of the game's is called like that. */
const char* const kOurs[] = {"new_items_", "linked_", "people_", "world_entrances_", "your_troubles_", "paper_cut_", "modes_", "after_story_", "visits_", "photo_jobs_", "star_haven_"};

bool StartsWith(const char* text, const char* start) { return strncmp(text, start, strlen(start)) == 0; }

void FillWords() {
    if (GetWords().empty()) {
        RegisterTattles();
        // (this one's words stand in port/src/common/dark_boo_pc.c)
        GetWords()["pc_darkboo"] = "Whoa... That's an Atomic Boo, but made of Dark Boos! I didn't know they could do that.<p>It looks way tougher "
                                   "than the one we beat. Let's heal up before we talk to it, Mario.<k>";
    }
}

std::string FindTag(const char* name) {
    FillWords();
    if (const char* const tag = gPortTattleTagHook != nullptr ? gPortTattleTagHook(name) : nullptr) {
        return tag;  // a person of a map edit
    }
    for (const auto& person : kPeople) {
        if (strcmp(person[0], name) == 0) {
            return person[1];
        }
    }
    char tag[32];
    if (StartsWith(name, "linked_boss_")) {
        const int fight = linked::GetPlaceFight(atoi(name + strlen("linked_boss_")));
        const char* const kDojo[] = {"pc_pm64_dj_chan", "pc_pm64_dj_lee", "pc_pm64_dj_master"};
        if (fight >= linked::fights::FIGHT_DOJO && fight < linked::fights::FIGHT_DOJO + 3) {
            return kDojo[fight - linked::fights::FIGHT_DOJO];
        }
        int members[2];
        if (fight < linked::fights::FIGHT_DOJO && linked::GetHeld(fight, members) > 0) {
            snprintf(tag, sizeof(tag), "pc_pm64_free%d", fight);  // (a partner joins once he is beaten)
            return tag;
        }
        snprintf(tag, sizeof(tag), fight >= linked::fights::FIGHT_SS ? "pc_ssb_%d" : fight >= linked::fights::FIGHT_SPM ? "pc_spmb_%d" : "pc_pm64_boss%d",
                 fight >= linked::fights::FIGHT_SPM ? fight % 10 : fight);
        return tag;
    }
    for (const auto& kind : kNumbered) {
        if (StartsWith(name, kind[0])) {
            snprintf(tag, sizeof(tag), kind[1], atoi(name + strlen(kind[0])));
            return tag;
        }
    }
    for (const char* ours : kOurs) {
        if (StartsWith(name, ours)) {
            return "pc_tattle_npc";
        }
    }
    return "";
}

/** The text of `tag` is known to the game under its name from now on. */
const char* GetLabel(const std::string& tag) {
    FillWords();
    auto found = GetWords().find(tag);
    if (found == GetWords().end()) {
        found = GetWords().find("pc_tattle_npc");
    }
    features::SetText(found->first, paper_cut::ToGameText(portTr(found->second)));
    pce_IsSpokenText(found->first.c_str());
    return found->first.c_str();
}

// ----- Goombario (pm64_field_pc.c) -----
// Whom and what Paper Mario 64 has too he tells of in his own game's words, read from the player's ROM; here are only their numbers.

const struct {
    const char* map;     // nullptr: any
    const char* person;  // nullptr: the room itself
    unsigned message;
} kGoombario[] = {
    {nullptr, "ルイージ", PM64_MSG(0x1A, 0x69)},
    {"gor_02", "パワーアップ屋", PM64_MSG(0x1A, 0x21)},  // Merlon
    {"tik_12", "まじない師", PM64_MSG(0x1A, 0x9B)},      // Merlee
    {nullptr, "linked_rowf", PM64_MSG(0x1A, 0x24)},
    {"muj_00", "コブロン", PM64_MSG(0x1A, 0x89)},        // a Whacka
    {"nok_01", "ノコノコG", PM64_MSG(0x1A, 0x32)},       // a Bub-ulb
    {"gon_00", nullptr, PM64_MSG(0x19, 0x3F)},
    {"las_27", nullptr, PM64_MSG(0x19, 0x3F)},
    {"las_02", nullptr, PM64_MSG(0x19, 0x140)},
    {"mri_11", nullptr, PM64_MSG(0x19, 0xFF)},
};

/** His old friends: the ROM's words where they are still true, else Paper Cut's. */
const struct {
    unsigned message;
    const char* own;
} kOldFriends[PM64_PARTNER_COUNT] = {
    {0, nullptr},
    {0, nullptr},
    {0, "That's {N}! He got his shell back and turned into a real adventurer.<p>Someday he wants to be a famous "
        "archaeologist. I bet he will be!<k>"},
    {PM64_MSG(0x1A, 0x7D), nullptr},
    {PM64_MSG(0x1A, 0x23), nullptr},
    {0, "That's {N}. She's just a baby, but she can light up the darkest room.<p>Careful, though. Hug her too tight "
        "and... ZAP!<k>"},
    {PM64_MSG(0x1A, 0xCF), nullptr},
    {0, "That's {N}. He talks like a tough guy, but don't let him fool you.<p>Under that cloud, he's a big softie.<k>"},
    {0, "That's {N}, the princess of the Boos.<p>She's proud and a little bossy, but she never leaves a friend "
        "behind.<k>"},
};

bool IsGoombarioOut() {
    const s32 place = pouch::g_PouchData != nullptr ? pouch::g_PouchData->followingParty : 0;
    return place > 0 && linked::GetWorn(place) == PORT_MEMBER_PM64_FIRST + PM64_PARTNER_GOOMBARIO - 1;
}

/** The label of what he says of a person (nullptr: of the room); nothing: what Goombella says. */
const char* GetGoombarios(const char* person) {
    if (!IsGoombarioOut()) {
        return nullptr;
    }
    const std::string map = pouch::g_PouchData->mapName.c_str();
    unsigned message = 0;
    std::string text;
    for (const auto& one : kGoombario) {
        if ((one.map == nullptr || map == one.map) && (person == nullptr ? one.person == nullptr : one.person != nullptr && strcmp(one.person, person) == 0)) {
            message = one.message;
            break;
        }
    }
    const int friendOf = person != nullptr && StartsWith(person, "linked_npc_") ? atoi(person + strlen("linked_npc_")) : 0;
    if (friendOf > 0 && friendOf < PM64_PARTNER_COUNT) {
        message = kOldFriends[friendOf].message;
        if (kOldFriends[friendOf].own != nullptr) {
            text = portTr(kOldFriends[friendOf].own);
            const size_t at = text.find("{N}");
            if (at != std::string::npos) {
                text.replace(at, 3, portPm64PartnerName(friendOf));
            }
        }
    }
    char raw[1536];
    if (message != 0 && portPm64MessageUtf8(message, portPm64GameLanguage(), raw, sizeof(raw)) > 0) {
        text = raw;
        // An empty line is a new window there, and the lines are as long as its own windows.
        for (size_t at = 0; (at = text.find('\n', at)) != std::string::npos;) {
            const size_t end = text.find_first_not_of('\n', at);
            const size_t count = (end == std::string::npos ? text.size() : end) - at;
            text.replace(at, count, end == std::string::npos ? "" : count > 1 ? "<p>" : " ");
        }
        text += "<k>";
    }
    if (text.empty()) {
        return nullptr;
    }
    fprintf(stderr, "[tattle] Goombario's own of %s in %s\n", person != nullptr ? person : "the room", map.c_str());
    static const char LABEL[] = "pc_goombario";
    features::SetText(LABEL, paper_cut::ToGameText(text.c_str()));
    pce_IsSpokenText(LABEL);
    return LABEL;
}

}  // namespace

const char* pce_GetTattle(const wld::chr::Chr* chr) {
    linked::ShowTattled(chr->m_Position.get_x(), chr->m_Position.get_y(), chr->m_Position.get_z(), chr->m_HitHeight);
    if (const char* const label = GetGoombarios(chr->m_Name)) {
        return label;
    }
    if (!chr->m_HelpLabel.empty()) {
        return chr->m_HelpLabel.c_str();
    }
    const std::string tag = FindTag(chr->m_Name);
    if (tag.empty()) {
        return "";
    }
    fprintf(stderr, "[tattle] %s: %s\n", chr->m_Name, tag.c_str());
    return GetLabel(tag);
}

namespace {

/** The game answers with one space where it has no text of the name, never with nothing. */
bool HasText(const char* label) {
    const u16* const text = msg::g_Manager->getText(label);
    return text != nullptr && !(text[0] == ' ' && msg::g_Manager->getTextSize(label) <= static_cast<s32>(sizeof(char16_t)));
}

}  // namespace

namespace {

/** Goombella's words for the rooms of Paper Cut's own and of its modes, from its tattles_plus_aurora.c. */
const PortPgText PLACES[] = {
    {"pc_tp_place_pit1000",
     "Floor {FLOOR} of the Pit of 1000! That's, like, ten Pits of 100 Trials stacked on top of each other.<p>"
     "There's a rest every 10 floors, a boss every 50, and a new rule every 100. Pace yourself, Mario!<k>"},
    {"pc_tp_place_rogue",
     "This floor's part of a roguelike run. Every fight we win, we get to pick one of three rewards.<p>And if we "
     "go down, the whole run's over. Your own pouch is safe, though. This run lent you everything!<k>"},
    {"pc_tp_place_rogue_chapter",
     "Hey, I know this place! But it's a roguelike stretch now: no story, no townsfolk, just enemies.<p>Make it "
     "across the rooms and there's a boss at the end. Then we get to pick a reward!<k>"},
    {"pc_tp_place_tower",
     "The Paper Tower! It's made of rooms from all over, stacked into one big climb.<p>Thirty floors to the top: "
     "paper-thin gaps, low walls to roll under, gusts of wind... and a fight every fifth floor.<k>"},
    {"pc_tp_place_trophy",
     "Whoa, a trophy room right under Rogueport! Everything you've done is on show down here.<p>The Crystal Stars "
     "you've found sit on their pedestals, and the bosses you've beaten stand around as cut-outs.<p>Stand on the "
     "middle and your achievements show up!<k>"},
    {"pc_tp_place_house_yard",
     "So this is your house, Mario? The Mario Bros.' very own home... Aww, it's adorable!<p>And there's a pipe "
     "right in the yard that goes straight to Rogueport. Talk about an easy trip home!<k>"},
    {"pc_tp_place_house_inside",
     "Ooh, so this is the inside of your house! It's way cozier than I pictured.<p>So this is where you rest up "
     "between adventures? I'm totally putting this in my notes!<k>"},
    {"pc_tp_place_house_shelf",
     "Ooh, so this is the inside of your house! It's way cozier than I pictured.<p>So this is where you rest up "
     "between adventures? I'm totally putting this in my notes!<p>And look at that shelf! Our trophies, all lined "
     "up in a row. Stand in front of it to read what each one's for.<k>"},
    {"pc_tp_place_haven",
     "Star Haven! This is where friends and rivals from all kinds of adventures gather.<p>The bosses you've beaten "
     "wait here for a rematch, so pick any fight you like.<p>And talk to the partners standing around, too!<k>"},
    {"pc_tp_place_screening",
     "A screening room! You can watch the scenes from our adventure all over again down here.<p>I wonder if I "
     "look good on the big screen...<k>"},
};

/** Which of them Mario is in, or null. The modes' rooms have theirs only with Labs > more Tattles. */
const char* FindPlace() {
    const std::string map = pouch::g_PouchData->mapName.c_str();
    if (portTrophyRoomHere() != 0) {
        return "pc_tp_place_trophy";
    }
    if (star_haven::IsHere()) {
        return "pc_tp_place_haven";
    }
    if (screening_room::IsHere()) {
        return "pc_tp_place_screening";
    }
    if (portLabOn("tattles_plus") == 0) {
        return nullptr;
    }
    if (map == "aaa_00") {
        return trophy_shelf::Collect() > 0 ? "pc_tp_place_house_shelf" : "pc_tp_place_house_inside";
    }
    if (portPit1000Active() != 0) {
        return "pc_tp_place_pit1000";
    }
    if (portRogueActive() != 0) {
        return map.compare(0, 4, "jon_") == 0 ? "pc_tp_place_rogue" : "pc_tp_place_rogue_chapter";
    }
    return portTowerActive() != 0 ? "pc_tp_place_tower" : nullptr;
}

const char* GetPlaceLabel(const char* tag) {
    FillWords();
    if (GetWords().find(tag) == GetWords().end()) {
        TakeWords(PLACES, static_cast<int>(std::size(PLACES)));
    }
    if (strcmp(tag, "pc_tp_place_pit1000") != 0) {
        return GetLabel(tag);
    }
    char text[1200];
    portTattlesFillTokens(text, sizeof(text), portTr(PLACES[0].english), nullptr, 0, 0, 0, nullptr, nullptr, portPit1000Floor());
    features::SetText(tag, paper_cut::ToGameText(text));
    pce_IsSpokenText(tag);
    return PLACES[0].tag;
}

}  // namespace

const char* pce_GetRoomTattle(const char* label) {
    if (label == nullptr || !StartsWith(label, "msg_kuri_map_")) {
        return label;
    }
    if (const char* const own = GetGoombarios(nullptr)) {
        return own;
    }
    if (const char* const place = FindPlace()) {
        fprintf(stderr, "[tattle] the room: %s\n", place);
        return GetPlaceLabel(place);
    }
    if (HasText(label)) {
        return label;
    }
    return GetLabel("pc_tattle_map");
}

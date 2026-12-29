// Paper Cut's "Story recap": the story so far in a few sentences: what has happened, what comes next and who is with Mario. It opens when a file is
// loaded that was not played for some days.
#include <stdio.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "story_recap/story_recap.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "mode_kit/kit.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "port/tr.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "shared/places.h"
#include "shared/save_files.h"
#include "shared/shared.h"
#include "story_extras/people.h"

namespace pce {
namespace story_recap {
namespace {

using modes::GetText;

enum NameKind { NONE, PLACE, PARTNER, ENEMY, ITEM };
/** What a sentence's "%s" stands for, by the game's own name for it. */
struct Name {
    NameKind kind;
    const char* id;
    int partner;
};
/** One of Paper Cut's sentences, which it has in every language of the menus. */
struct Sentence {
    const char* english;
    Name names[2];
};
/** The events of the story from which on there is something new to say. */
const struct Part {
    const char* event;
    Sentence soFar, next;
    const char* ticket;  // with this in the bag the next step is another one
    Sentence withTicket;
} PARTS[] = {
    {"STG0_00", {"Mario sailed to %s with a map that leads to treasure.", {{PLACE, "gor"}}},
     {"Explore %s and look for the princess who sent the map.", {{PLACE, "gor"}}}},
    {"STG0_07", {"%s joined Mario to help read the map.", {{PARTNER, nullptr, pouch::PARTY_CHRISTINE}}},
     {"Follow the clues down into %s, beneath the town.", {{PLACE, "tik"}}}},
    {"STG0_16", {"Under the town, the map showed where the first Crystal Star rests.", {}},
     {"Make your way through %s and out to %s.", {{PLACE, "tik"}, {PLACE, "hei"}}}},
    {"STG1_00", {"The first star is in %s, home of the dragon %s.", {{PLACE, "gon"}, {ENEMY, "GONBABA"}}},
     {"Cross %s and ask around in %s for a way to the castle.", {{PLACE, "hei"}, {PLACE, "nok"}}}},
    {"STG1_07", {"%s joined the party to face the dragon.", {{PARTNER, nullptr, pouch::PARTY_NOKOTARO}}},
     {"Climb through %s and defeat %s.", {{PLACE, "gon"}, {ENEMY, "GONBABA"}}}},
    {"STG1_17", {"%s was beaten, and the %s is yours.", {{ENEMY, "GONBABA"}, {ITEM, "ITEM_KEY_DIAMOND_STAR"}}},
     {"Return to %s; the map points to %s next.", {{PLACE, "gor"}, {PLACE, "win"}}}},
    {"STG1_END", {"The second star rests inside a great tree in %s.", {{PLACE, "win"}}},
     {"Find a way into %s, with help from the woods' residents.", {{PLACE, "mri"}}}},
    {"STG2_09", {"%s joined the party, and the tree's hidden door is open.", {{PARTNER, nullptr, pouch::PARTY_CLOUD}}},
     {"Free the tree's tiny residents and climb deep into %s.", {{PLACE, "mri"}}}},
    {"STG2_21_04", {"The tiny residents now follow Mario through the tree.", {}},
     {"Stop %s before the star is carried off.", {{ENEMY, "MAGNUM_BATTENDER"}}}},
    {"STG2_25", {"The %s is safe in Mario's hands.", {{ITEM, "ITEM_KEY_EMERALDSTAR"}}},
     {"Head back to %s and see where the map points next.", {{PLACE, "gor"}}}},
    {"STG2_40", {"The map now points to a city high in the sky.", {}},
     {"Help someone in %s to earn a %s.", {{PLACE, "gor"}, {ITEM, "ITEM_KEY_AIRSHIP_TICKET"}}}, "ITEM_KEY_AIRSHIP_TICKET",
     {"Take the %s and board the blimp from %s.", {{ITEM, "ITEM_KEY_AIRSHIP_TICKET"}, {PLACE, "gor"}}}},
    {"STG2_END", {"In %s, Mario signed up to fight in the arena.", {{PLACE, "tou"}}},
     {"Win your matches and climb the ranks, and keep an eye out for odd letters.", {}}},
    {"STG3_12", {"%s hatched from an egg and joined the team.", {{PARTNER, nullptr, pouch::PARTY_YOSHI}}},
     {"Rise through the ranks and take on %s for the title.", {{ENEMY, "CHAMPION"}}}},
    {"STG3_30", {"Mario is now the champion of %s.", {{PLACE, "tou"}}}, {"Find out what the arena's owner is hiding.", {}}},
    {"STG3_32", {"The arena's owner has shown his true face.", {}},
     {"Defeat %s and claim the %s.", {{ENEMY, "MACHO_GANCE"}, {ITEM, "ITEM_KEY_GOLD_STAR"}}}},
    {"STG3_33", {"The %s is found, and %s is free of the scheme.", {{ITEM, "ITEM_KEY_GOLD_STAR"}, {PLACE, "tou"}}},
     {"Head back to %s and see where the map points next.", {{PLACE, "gor"}}}},
    {"STG3_END", {"The fourth star lies near %s, where a curse hangs over the town.", {{PLACE, "usu"}}},
     {"Follow %s to %s and see what lurks there.", {{PLACE, "gra"}, {PLACE, "jin"}}}},
    {"STG4_10_02", {"%s took Mario's name and his looks.", {{ENEMY, "RAMPELL"}}},
     {"Win Mario's name back from %s.", {{ENEMY, "RAMPELL"}}}},
    {"STG4_13", {"%s joined the party to help win Mario's name back.", {{PARTNER, nullptr, pouch::PARTY_VIVIAN}}},
     {"Learn the thief's real name and beat %s.", {{ENEMY, "RAMPELL"}}}},
    {"STG4_15_03", {"Mario is himself again, and the %s is found.", {{ITEM, "ITEM_KEY_RUBYSTAR"}}},
     {"In %s, find a sailor willing to sail to %s.", {{PLACE, "gor"}, {PLACE, "muj"}}}},
    {"STG4_END", {"The ship ran aground on %s, and the crew scattered.", {{PLACE, "muj"}}},
     {"Round up the crew and search the island for its hidden cave.", {}}},
    {"STG5_18_01", {"%s joined the party, ready to sail again.", {{PARTNER, nullptr, pouch::PARTY_BARREL}}},
     {"Search %s for the next star.", {{PLACE, "dou"}}}},
    {"STG5_33", {"%s is no longer a foe, and the ship is ready.", {{ENEMY, "CORTEZ"}}},
     {"Drive off the attack on the island's shore.", {}}},
    {"STG5_44", {"The %s is safe, and everyone sailed back to %s.", {{ITEM, "ITEM_KEY_SAPPHIRESTAR"}, {PLACE, "gor"}}},
     {"Help the people of %s to earn a %s.", {{PLACE, "gor"}, {ITEM, "ITEM_KEY_TRAIN_TICKET"}}}, "ITEM_KEY_TRAIN_TICKET",
     {"Take the %s and board the train in %s.", {{ITEM, "ITEM_KEY_TRAIN_TICKET"}, {PLACE, "gor"}}}},
    {"STG5_END", {"Mario is riding the %s to %s.", {{PLACE, "rsh"}, {PLACE, "pik"}}},
     {"Help the passengers with their troubles along the way.", {}}},
    {"STG6_21", {"Odd things keep happening on the %s.", {{PLACE, "rsh"}}}, {"Catch whoever is behind the trouble on board.", {}}},
    {"STG6_27", {"The train stopped at %s, and the way ahead is blocked.", {{PLACE, "eki"}}},
     {"Climb through %s and lower the bridge for the train.", {{PLACE, "eki"}}}},
    {"STG6_45", {"The train is moving again, but something lies in wait.", {}}, {"Protect the train from %s.", {{ENEMY, "MOAMOA"}}}},
    {"STG6_48", {"The train arrived in %s.", {{PLACE, "pik"}}}, {"Find the real star hidden in %s.", {{PLACE, "pik"}}}},
    {"STG6_54", {"The %s is found, and the map points farther still.", {{ITEM, "ITEM_KEY_GARNETSTAR"}}},
     {"Head back to %s and see where the map points next.", {{PLACE, "gor"}}}},
    {"STG6_END", {"The next star is somewhere above %s.", {{PLACE, "bom"}}}, {"Find a way to reach the sky from %s.", {{PLACE, "bom"}}}},
    {"STG7_06", {"Mario reached %s, where a hidden base waits.", {{PLACE, "moo"}}},
     {"Get inside %s and find the last star.", {{PLACE, "aji"}}}},
    {"STG7_25_00", {"The %s is in hand, and all seven stars are found.", {{ITEM, "ITEM_KEY_CRYSTAL_STAR"}}},
     {"Return to %s and open the great door.", {{PLACE, "tik"}}}},
    {"STG7_END", {"The great door is open, and %s lies beyond it.", {{PLACE, "las"}}},
     {"Go deeper into %s and stop the plot inside.", {{PLACE, "las"}}}},
    {"STG8_15", {"At the heart of the palace, %s is waiting.", {{ENEMY, "BATTEN_LEADER"}}},
     {"Defeat %s and stop the shadow behind him.", {{ENEMY, "BATTEN_LEADER"}}}},
    {"STG8_END", {"The shadow was beaten, and peace returned.", {}},
     {"The story is done: explore, finish side quests, or take on new challenges.", {}}},
};

/** The event that ends each chapter, the prologue first. */
const char* const CHAPTER_ENDS[] = {"STG0_END", "STG1_END", "STG2_END", "STG3_END", "STG4_END", "STG5_END", "STG6_END", "STG7_END", "STG8_END"};

// Ours, in the save: the last day the file was played on.
/** How many days ago the file was saved: for one that was never played with the recap on, which has no day of its own yet. */
int GetSaveDays(int slot) {
    std::error_code error;
    const auto saved = std::filesystem::last_write_time(shared::GetSaveFile(slot), error);
    if (error) {
        return 0;
    }
    const auto hours = std::chrono::duration_cast<std::chrono::hours>(std::filesystem::file_time_type::clock::now() - saved).count();
    return hours > 0 && hours < 50LL * 365 * 24 ? static_cast<int>(hours / 24) : 0;
}

const char LAST_DAY[] = "GSW_PCE_RECAP_DAY";

std::string GetHeading() {
    int chapter = 0;
    for (const char* end : CHAPTER_ENDS) {
        if (!people::IsStoryAt(end)) {
            char heading[64];
            snprintf(heading, sizeof(heading), portTr("Chapter %d"), chapter);
            return chapter == 0 ? portTr("Prologue") : heading;
        }
        chapter++;
    }
    return portTr("After the story");
}

std::string GetParty() {
    std::string names;
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        if (pouch::g_PouchData->party[i].joined) {
            names += (names.empty() ? "" : ", ") + modes::GetPartnerName(i);
        }
    }
    return names;
}

std::string GetName(const Name& name) {
    switch (name.kind) {
    case PLACE:
        return shared::ToUtf8(shared::GetGameAreaName(name.id));
    case PARTNER:
        return modes::GetPartnerName(name.partner);
    case ENEMY:
        return modes::GetEnemyName(name.id);
    case ITEM:
        return modes::GetItemName(name.id);
    default:
        return "";
    }
}

std::string MakeSentence(const Sentence& sentence) {
    std::string text = portTr(sentence.english);
    for (const Name& name : sentence.names) {
        const size_t at = text.find("%s");
        if (at != std::string::npos) {
            text.replace(at, 2, GetName(name));
        }
    }
    return text;
}

/** `away`: how many days the file lay there, 0 when the recap was asked for. */
std::string MakeText(int away) {
    const Part* part = &PARTS[0];
    for (const Part& known : PARTS) {
        if (people::IsStoryAt(known.event)) {
            part = &known;
        }
    }
    const bool hasTicket = part->ticket != nullptr && pouch::g_PouchData->checkItem(part->ticket) != 0;
    std::string text = GetHeading() + "\n";
    if (away > 0) {
        char line[128];
        snprintf(line, sizeof(line), portTrGame("You last played %d days ago."), away);
        text += std::string(line) + "\n";
    }
    text += MakeSentence(part->soFar) + "\n";
    text += std::string(portTr("What's next")) + ": " + MakeSentence(hasTicket ? part->withTicket : part->next);
    const std::string party = GetParty();
    if (!party.empty()) {
        text += std::string("\n") + portTr("Your party") + ": " + party;
    }
    return text;
}

void Open(int away) {
    const std::u16string text = modes::MakePages(features::IsInGame() ? MakeText(away) : GetText("STORY_RECAP_NO_FILE"));
    features::Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}
const paper_cut::Setting s_IsOn("recap_on"), s_Days("recap_days");

void Update() {
    if (!s_IsOn.IsOn() || features::IsModeOn() || !features::IsInGame() || save::g_Manager == nullptr || save::g_Manager->m_Pouch == nullptr) {
        return;
    }
    // A file has been loaded if it is another one, or if the time it was played went back.
    static int s_Slot = -1;
    static s64 s_PlayTime = 0;
    static int s_AwayDays = 0;
    static std::vector<int> s_Told;  // the slots of which it was asked since the program started
    const int slot = save::g_Manager->m_Pouch->m_Slot;
    const s64 playTime = pouch::g_PouchData->playTime;
    const int last = pouch::g_Switch->getGsw(LAST_DAY);
    if (slot != s_Slot || playTime < s_PlayTime) {
        s_Slot = slot;
        // After a lost battle the same old file is loaded again, and the recap isn't wanted twice.
        bool isTold = false;
        for (const int told : s_Told) {
            isTold = isTold || told == slot;
        }
        if (!isTold) {
            s_Told.push_back(slot);
        }
        s_AwayDays = isTold ? 0 : last != 0 ? modes::GetDay() - last : GetSaveDays(slot);
    }
    s_PlayTime = playTime;
    if (last != modes::GetDay()) {
        pouch::g_Switch->setGsw(LAST_DAY, modes::GetDay());
    }
    if (s_AwayDays > 0 && features::IsFieldFree()) {
        if (s_AwayDays >= s_Days.Get()) {
            Open(s_AwayDays);
        }
        s_AwayDays = 0;
    }
}
features::EachFrame s_Update(Update);

}  // namespace

void OpenRecap() { Open(0); }

}  // namespace story_recap
}  // namespace pce

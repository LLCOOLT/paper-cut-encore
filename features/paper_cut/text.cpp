// What Paper Cut's texts ask of the game they are in: its language, its font, and who is played in Mario's place. The
// translations, the names, the pronouns and the button tags are Paper Cut's own code (extern/paper_cut: tr.cpp,
// play_as_text_pc.c, text_letters_pc.c, port_text_pc.c, button_markup.cpp).
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "brothers/brothers.h"
#include "versus/sides.h"
#include "comfort_setting.h"
#include "encore/features.h"
#include "encore/story.h"
#include "font/manager.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mods/mods.h"
#include "online_versus.h"
#include "other_letters.h"
#include "msg/manager.h"
#include "port/brothers.h"
#include "port/char_pack.h"
#include "port/dual_text.h"
#include "port/fast_travel.h"
#include "port/large_text.h"
#include "port/mod_host.h"
#include "port/mods.h"
#include "port/play_as_text.h"
#include "port/player_trouble.h"
#include "port/playmodes.h"
#include "port/practice.h"
#include "port/port_text.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/text_fit.h"
#include "port/tr.h"
#include "port/translations.h"
#include "port/versus.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "text_tags.h"
#include "tool_kit/tools.h"
#include "travel/travel.h"
#include "wld/fld/player/player.h"

const char* pce_GetChosenLanguage();     // comfort_language.cpp
const char* pce_GetTranslationLanguage();

namespace {

using namespace pce;

// portGameFontHas is asked for each letter of a text that is drawn, so each answer is kept: 1 no, 2 yes.
std::atomic<u8> s_KnownLetters[0x10000];

/** The game's languages by Paper Cut's codes and by the places of tr.h (6: another one, of which only names are known). */
struct Language {
    nn::settings::Language language;
    const char* code;
    int place;
};
const Language LANGUAGES[] = {
    {nn::settings::Language_Japanese, "ja", 5},
    {nn::settings::Language_AmericanEnglish, "en", 0},
    {nn::settings::Language_BritishEnglish, "en", 0},
    {nn::settings::Language_French, "fr", 2},
    {nn::settings::Language_CanadianFrench, "fr", 2},
    {nn::settings::Language_German, "de", 1},
    {nn::settings::Language_Italian, "it", 4},
    {nn::settings::Language_Spanish, "es", 3},
    {nn::settings::Language_LatinAmericanSpanish, "es", 3},
    {nn::settings::Language_Chinese, "zh-hans", 6},
    {nn::settings::Language_SimplifiedChinese, "zh-hans", 6},
    {nn::settings::Language_Taiwanese, "zh-hant", 6},
    {nn::settings::Language_TraditionalChinese, "zh-hant", 6},
    {nn::settings::Language_Korean, "ko", 6},
    {nn::settings::Language_Dutch, "nl", 6},
    {nn::settings::Language_Portuguese, "pt-br", 6},  // (the nearest that Paper Cut has)
    {nn::settings::Language_BrazilianPortuguese, "pt-br", 6},
    {nn::settings::Language_Russian, "ru", 6},
};

/** Null before the game has chosen its language, which it does before it makes its messages. */
const Language* GetLanguage() {
    if (msg::g_Manager != nullptr) {
        for (const Language& language : LANGUAGES) {
            if (language.language == sys::g_Language) {
                return &language;
            }
        }
    }
    return nullptr;
}

// Messages that Paper Cut's code has set, in its own form; the game's form of each is among the features' texts. Every text
// stays where it is: who asked for one may still read it when the message has another.
std::mutex s_MessageMutex;
std::set<std::string> s_MessageTexts;
std::map<std::string, const std::string*> s_Messages;

/** A set-up of trick practice: the same list, and the same file, as features/trick_practice has. */
struct Trick {
    std::string name, map, entrance, story;
    bool isBuiltIn = false;
    bool hasPosition = false;
    f32 position[4] = {};
};
const struct {
    const char* name;
    const char* map;
    const char* story;
} BUILT_IN[] = {
    {"Ch. 1: The flip bridge", "hei_01", "STG1_01"}, {"Ch. 1: Hooktail Castle", "gon_01", "STG1_09"},
    {"Ch. 1: The paper bridge", "gon_04", "STG1_14"}, {"Ch. 1: Hooktail", "gon_11", "STG1_16"},
    {"Ch. 2: The blimp ticket", "gor_03", "STG2_46"}, {"Ch. 3: The arena", "tou_03", "STG3_01"},
    {"Ch. 4: Doopliss", "jin_04", "STG4_10"}, {"Ch. 5: Bobbery's bridge", "muj_04", "STG5_13"},
    {"Ch. 6: Smorg", "eki_00", "STG6_39"}, {"Ch. 6: Away from the Smorgs", "rsh_05", "STG6_47"},
    {"Ch. 8: The palace garden", "las_09", "STG8_03"}, {"Ch. 8: Gloomtail", "las_26", "STG8_04"},
};
const char TRICK_FILE[] = "tricks.txt";
std::vector<Trick> s_Tricks;
bool s_AreTricksRead = false;

const std::vector<Trick>& GetTricks() {
    if (s_AreTricksRead) {
        return s_Tricks;
    }
    s_AreTricksRead = true;
    s_Tricks.clear();
    for (const auto& entry : BUILT_IN) {
        if (tools::HasMap(entry.map)) {
            Trick trick;
            trick.name = portTr(entry.name);
            trick.map = entry.map;
            trick.story = entry.story;
            trick.isBuiltIn = true;
            s_Tricks.push_back(trick);
        }
    }
    std::vector<std::string> lines;
    tools::ReadLines(TRICK_FILE, &lines);
    for (const std::string& line : lines) {
        const std::vector<std::string> parts = tools::Split(line, '|');
        if (line.compare(0, 1, "#") == 0 || parts.size() < 4 || parts[1].empty()) {
            continue;
        }
        Trick trick;
        trick.name = parts[0];
        trick.map = parts[1];
        trick.entrance = parts[2];
        trick.story = parts[3];
        if (parts.size() > 4) {
            f32* p = trick.position;
            trick.hasPosition = sscanf(parts[4].c_str(), "%f %f %f %f", &p[0], &p[1], &p[2], &p[3]) >= 3;
        }
        s_Tricks.push_back(trick);
    }
    return s_Tricks;
}

bool CanWarp(const char** why) {
    if (!features::IsInGame() || !features::IsFieldFree()) {
        *why = "Warp in the field, with a file loaded.";
    } else if (features::IsModeOn()) {
        *why = "Not while a mode runs.";
    } else {
        return true;
    }
    return false;
}

}  // namespace

void pce::paper_cut::ForgetKnownLetters() {
    for (std::atomic<u8>& known : s_KnownLetters) {
        known.store(0, std::memory_order_relaxed);
    }
}

extern "C" {

// --- The language and the font (port/tr.h) ---

// Paper Cut's menus follow a translation of the game's before anything else; here the game's own language is what they
// follow, and before it starts the one chosen for it. Null leaves them the computer's.
const char* portTranslationMenuLanguage(void) {
    if (const char* const code = pce_GetTranslationLanguage()) {
        return code;
    }
    const Language* language = GetLanguage();
    return language != nullptr ? language->code : pce_GetChosenLanguage();
}

// No patches of the GameCube disc's text here.
const PortTranslationInfo* portTranslationActive(void) { return nullptr; }

int portPlayAsGameTextLang(void) {
    if (pce_GetTranslationLanguage() != nullptr) {
        return 6;  // (only the names: the words around them are of a language whose rules aren't known)
    }
    const Language* language = GetLanguage();
    return language != nullptr ? language->place : 0;
}

int portGameFontReady(void) { return font::g_Manager != nullptr && font::g_Manager->m_IsReady; }

int portGameFontHas(unsigned codepoint) {
    if (codepoint >= 0x10000 || !portGameFontReady()) {
        return 0;
    }
    u8 known = s_KnownLetters[codepoint].load(std::memory_order_relaxed);
    if (known == 0) {
        known = font::g_Manager->pairFont(0).HasGlyph(codepoint) ? 2 : 1;
        s_KnownLetters[codepoint].store(known, std::memory_order_relaxed);
    }
    return known == 2;
}

// Letters of Paper Cut's own for a font without them: this game's has all of its language.
int portFontExtLead(unsigned) { return 0; }
int portFontExtSlot(uint32_t) { return -1; }
unsigned portFontExtCodepoint(int) { return 0; }
int portFontExtEncode(unsigned, char[2]) { return 0; }

// The second language here is features/second_language, with choices of its own.
const char* portDualTextChoiceOff(const int* value, int pick) {
    static const int* const s_Choice = portSettingsFind("second_text");
    return value != nullptr && value == s_Choice && pick == PORT_DUAL_TEXT_JAPANESE
               ? "This game has only the letters of its own language, and Japanese has others."
               : nullptr;
}

int portModsFolderOff(const char*, const char* folder) {
    // (not the list of this run: the launcher asks, too, and may still change it)
    for (const mods::Entry& mod : mods::GetNextList()) {
        if (mod.name == folder) {
            return !mod.isOn;
        }
    }
    return 0;
}

// --- Who is played (port/play_as_text.h, port/play_as_picks.h) ---

int portBrothersSetting(void) {
    static const pce::paper_cut::Setting s_Mode("brothers_mode");
    return s_Mode.IsOn() ? 1 : 0;
}

int portBrothersLuigiPartner(void) { return pce::brothers::IsPartner() ? 1 : 0; }

int portVersusOn(void) { return pce::paper_cut::IsVersusOn() ? 1 : 0; }

int portPlayAs(void) {
    if (pce::brothers::IsComing() || pce::versus::IsLuigiComing()) {
        return 1;  // Luigi: the model being made is that of Brothers mode's second hero in a battle
    }
    const s32 who = pce_GetOption("play_as.who");
    // The brothers mode and versus are always the brothers.
    return who > PORT_PLAY_AS_MARIO && who < PORT_PLAY_AS_COUNT && !portBrothersSetting() && !portVersusOn() ? who : PORT_PLAY_AS_MARIO;
}

// --- Messages set by the code (port/mod_host.h, port/mods.h) ---

int portModsSetMessage(const char* tag, const char* text) {
    if (tag == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(s_MessageMutex);
    if (text == nullptr) {
        // Missing: the features' texts can't be taken back, so the game goes on with the last one.
        s_Messages.erase(tag);
        return 1;
    }
    if (strlen(text) >= 64 * 1024) {
        return 0;
    }
    s_Messages[tag] = &*s_MessageTexts.insert(text).first;
    features::SetText(tag, paper_cut::ToGameText(text));  // (keeps the old one where it is the same)
    return 1;
}

const char* portModMsgSearch(const char* tag, const char*) {
    std::lock_guard<std::mutex> lock(s_MessageMutex);
    const auto found = tag != nullptr ? s_Messages.find(tag) : s_Messages.end();
    return found != s_Messages.end() ? found->second->c_str() : nullptr;
}

// In the GameCube game's units, 480 lines to the picture. Its capitals are 13.75 of them high; letters here are measured
// by a size of which a capital is about 0.7.
unsigned portModsMessageWidth(const char* text) {
    const f32 size = 100.0f;
    return static_cast<unsigned>(hud::Canvas::Measure(paper_cut::ToPlainText(text), {.size = size}).x * (13.75f / 0.7f) / size);
}

// The game's windows break their lines and pages by the rules of their own.
int portMsgPagesOverflow(const char*) { return -1; }

// The game takes no random numbers for the letters it draws, so there are none to put back.
static thread_local int s_Drawing = 0;
void portTextBegin(void) { s_Drawing++; }
void portTextEnd(void) { s_Drawing -= s_Drawing > 0; }
int portTextDrawing(void) { return s_Drawing > 0; }

// The tests that measure each text against its box know the GameCube game's boxes: off.
int portTextFitOn(void) { return 0; }
void portTextFitScreen(const char*) {}
void portTextFit(const char*, const char*, float, float, int) {}
void portTextFitLines(const char*, const char*, int, int) {}
void portTextFitHelp(const char*, const char*) {}
void portTextFitEnglish(const char*, int) {}
void portTextFitKey(const char*, const char*) {}
void portTextFitMsgIcon(const char*, float, int, int, int) {}

// --- Where Mario is ---

const char* portTravelDepartRefusal(void) {
    if (!features::IsInGame() || features::GetPlayer() == nullptr) {
        return "Only in the field.";
    }
    if (portReplayActive()) {
        return "Not while a replay records or plays.";
    }
    if (features::IsModeOn()) {
        return "Not while a mode runs.";
    }
    if (pouch::g_PouchData->side != pouch::SIDE_MARIO) {
        return "Only Mario can travel.";
    }
    return travel::GetRefusal();
}

// Any thread may ask where he is, so the game's frame keeps it. Troubles count in the GameCube game's units, ten to one of
// this game's (features/your_troubles does the same).
static std::mutex s_HereMutex;
static struct {
    bool isValid;
    int place, x, y, z;
} s_Here;
static features::EachFrame s_HereFrame([] {
    wld::fld::player::Player* const mario = features::IsFieldFree() ? features::GetPlayer() : nullptr;
    const int place = mario != nullptr ? portTroublePlaceOfMap(travel::GetRoom().c_str()) : -1;
    std::lock_guard<std::mutex> lock(s_HereMutex);
    s_Here = {};
    if (mario != nullptr) {
        // As in the GameCube version, for a code that means the same spot in both.
        const math::Vec3 at = modes::FromRoom(travel::GetRoom(), mario->getPos());
        s_Here = {true, place, static_cast<int>(at.get_x()), static_cast<int>(at.get_y()), static_cast<int>(at.get_z())};
    }
});

int portTroubleHere(int* place, int* x, int* y, int* z) {
    std::lock_guard<std::mutex> lock(s_HereMutex);
    if (!s_Here.isValid) {
        return 0;
    }
    *place = s_Here.place;
    *x = s_Here.x;
    *y = s_Here.y;
    *z = s_Here.z;
    return 1;
}

// --- Trick practice (port/playmodes.h) ---

int portTrickCount(void) { return static_cast<int>(GetTricks().size()); }

const char* portTrickName(int i) { return i >= 0 && i < portTrickCount() ? GetTricks()[i].name.c_str() : ""; }

int portTrickBuiltin(int i) { return i >= 0 && i < portTrickCount() && GetTricks()[i].isBuiltIn; }

void portTricksReload(void) { s_AreTricksRead = false; }

int portTrickWarp(int i, const char** why) {
    if (i < 0 || i >= portTrickCount()) {
        *why = "No such set-up.";
        return 0;
    }
    if (!CanWarp(why)) {
        return 0;
    }
    const Trick trick = GetTricks()[i];
    // The room is loaded after this, so it is built for the new point of the story.
    char* const story = pouch::g_PouchData->gswEvent;
    const std::string before = story;
    if (pouch::pce_FindStoryEvent(trick.story.c_str()) >= 0) {
        snprintf(story, sizeof(pouch::g_PouchData->gswEvent), "%s", trick.story.c_str());
    }
    if (!tools::Warp(trick.map, trick.entrance, trick.hasPosition ? trick.position : nullptr)) {
        snprintf(story, sizeof(pouch::g_PouchData->gswEvent), "%s", before.c_str());
        *why = "Warp in the field, with a file loaded.";
        return 0;
    }
    portPracticeTaint();  // (the story may have jumped: no achievement comes from that)
    return 1;
}

int portTrickSaveHere(const char* name, const char** why) {
    if (!CanWarp(why)) {  // (true only with Mario on the field)
        return 0;
    }
    wld::fld::player::Player* const mario = features::GetPlayer();
    std::string line = name != nullptr && name[0] != '\0' ? name : "My spot";
    for (char& c : line) {
        c = c == '|' || c == '\n' ? '/' : c;
    }
    const math::Vec3 at = mario->getPos();
    char place[128];
    snprintf(place, sizeof(place), "%.2f %.2f %.2f %.2f", at.get_x(), at.get_y(), at.get_z(), mario->m_Dir);
    line += std::string("|") + travel::GetRoom() + "||" + pouch::g_PouchData->gswEvent + "|" + place;
    s_AreTricksRead = false;
    if (!tools::AppendLine(TRICK_FILE, line)) {
        *why = "tricks.txt can't be written.";
        return 0;
    }
    return 1;
}

}  // extern "C"

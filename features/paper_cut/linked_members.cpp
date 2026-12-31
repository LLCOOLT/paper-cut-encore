// Who stands in the partners' places (linked_members.h), and the partners' wheel, where the player picks him: Y goes on to the
// next one of the place the wheel points at.
#include "port/superluigi.h"
#include "linked_members.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>

#include "character_packs.h"
#include "encore/lent_places.h"
#include "encore/linked.h"
#include "encore/open_world.h"
#include "encore/texts.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "linked_boss.h"
#include "linked_joining.h"
#include "linked_sprite.h"
#include "mode_kit/kit.h"
#include "port/char_pack.h"
#include "port/pixl.h"
#include "text_tags.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pm64_partner_rows.h"
#include "port/pm64_text.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/spm_lines.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "shared/shared.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "wld/fld/player/player.h"

#include "../../extern/paper_cut/src/common/pixl_help.inc"
#include "mode_kit/story.h"
#include "world_pool.h"

namespace linked {

using namespace pce;

namespace {

const char FILE_NAME[] = "linked_games.txt";
const int PM64_PARTNERS = PM64_PARTNER_COUNT - 1;
const int LUIGI_PARTNERS = 6;

struct LuigisPartner {
    int place;
    const char* name;   // labels of texts (features/luigis_partners/texts)
    const char* about;
};
const LuigisPartner LUIGIS[LUIGI_PARTNERS] = {
    {pouch::PARTY_CHRISTINE, "LUIGIS_PARTNERS_BLOOEY", "LUIGIS_PARTNERS_BLOOEY_PARTY"},
    {pouch::PARTY_BARREL, "LUIGIS_PARTNERS_JERRY", "LUIGIS_PARTNERS_JERRY_PARTY"},
    {pouch::PARTY_NOKOTARO, "LUIGIS_PARTNERS_TORQUE", "LUIGIS_PARTNERS_TORQUE_PARTY"},
    {pouch::PARTY_CLOUD, "LUIGIS_PARTNERS_HAYZEE", "LUIGIS_PARTNERS_HAYZEE_PARTY"},
    {pouch::PARTY_VIVIAN, "LUIGIS_PARTNERS_SCREAMY", "LUIGIS_PARTNERS_SCREAMY_PARTY"},
    {pouch::PARTY_YOSHI, "LUIGIS_PARTNERS_PATTY", "LUIGIS_PARTNERS_PATTY_PARTY"},
};

// What belongs to a save stands in the save itself, as words of the port's own among the game's (as port/save_words.h has them
// in Paper Cut): a copy has it, a new game begins without it, and what came after the last save goes with it.
const char WORDS[] = "PCE_LINKED_";
// Set once a file has its words. A file without it is from the time when they stood in linked_games.txt, by the file's place.
const char MOVED[] = "PCE_LINKED_IN_FILE";

bool IsFileOpen() { return pouch::g_Switch != nullptr && save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr; }

/** The words of the file in play that are still in linked_games.txt go into the file. The text stays: older saves may need it. */
void MoveIntoFile() {
    if (pouch::g_Switch->hasGsw(MOVED)) {
        return;
    }
    const std::string start = std::to_string(save::g_Manager->m_Pouch->m_Slot) + ".";
    int moved = 0;
    for (const std::string& line : features::ReadLines(FILE_NAME)) {
        const size_t at = line.find('=');
        if (at != std::string::npos && at > start.size() && line.compare(0, start.size(), start) == 0) {
            pouch::g_Switch->setGsw((WORDS + line.substr(start.size(), at - start.size())).c_str(), atoi(line.c_str() + at + 1));
            moved++;
        }
    }
    pouch::g_Switch->setGsw(MOVED, 1);
    if (moved != 0) {
        fprintf(stderr, "[linked] %d words of file %s are in the file itself now\n", moved, start.c_str());
    }
}

int GetPm64(int member) { return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_PM64_FIRST + PM64_PARTNERS ? member - PORT_MEMBER_PM64_FIRST + 1 : 0; }
int GetPixl(int member) { return member >= PORT_MEMBER_PIXL_FIRST && member < PORT_MEMBER_PIXL_FIRST + PORT_SPM_PIXLS ? member - PORT_MEMBER_PIXL_FIRST + 1 : 0; }
int GetLuigis(int member) { return member >= PORT_MEMBER_LUIGI_FIRST && member < PORT_MEMBER_LUIGI_FIRST + LUIGI_PARTNERS ? member - PORT_MEMBER_LUIGI_FIRST + 1 : 0; }

bool IsPartnerHere(int place) {
    return pouch::g_PouchData != nullptr && place >= 1 && place < pouch::PARTY_COUNT && pouch::g_PouchData->party[place].joined &&
           !pouch::g_PouchData->party[place].away;
}

unsigned s_Changes = 0;

/** Labels of the game that have another text for one battle, and the label of that. */
std::map<std::string, std::string> s_Replaced;
bool s_AsksOwn = false;

}  // namespace

int GetSetting(const char* key, int standard, int low, int high) {
    const int* const value = portSettingsDeclare(key, standard, low, high);
    return value != nullptr ? *value : standard;
}

int GetKept(const std::string& key, int standard) {
    if (!IsFileOpen()) {
        return standard;
    }
    if (features::IsInGame()) {
        MoveIntoFile();
    }
    const std::string word = WORDS + key;
    return pouch::g_Switch->hasGsw(word.c_str()) ? pouch::g_Switch->getGsw(word.c_str()) : standard;
}

void Keep(const std::string& key, int value) {
    if (IsFileOpen() && features::IsInGame() && GetKept(key, value - 1) != value) {
        pouch::g_Switch->setGsw((WORDS + key).c_str(), value);
    }
}

void BeginFile() {
    if (IsFileOpen()) {
        pouch::g_Switch->setGsw(MOVED, 1);
    }
}

void CopyOldKept(int from, int to) {
    const std::string source = std::to_string(from) + ".", target = std::to_string(to) + ".";
    std::vector<std::string> lines, copied;
    for (const std::string& line : features::ReadLines(FILE_NAME)) {
        if (line.compare(0, target.size(), target) != 0) {
            lines.push_back(line);
        }
        if (line.compare(0, source.size(), source) == 0) {
            copied.push_back(target + line.substr(source.size()));
        }
    }
    if (!copied.empty()) {
        lines.insert(lines.end(), copied.begin(), copied.end());
        features::WriteLines(FILE_NAME, lines);
    }
}

int GetPlace(int member) {
    if (const int partner = GetPm64(member)) {
        return gPm64PartnerWho[partner].host;
    }
    if (const int pixl = GetPixl(member)) {
        return portSpmPixlHost(pixl);
    }
    if (const int luigis = GetLuigis(member)) {
        return LUIGIS[luigis - 1].place;
    }
    return member >= 1 && member < pouch::PARTY_COUNT ? member : 0;
}

bool HasPm64Partners() { return portPm64Linked() != PM64_NONE && GetSetting("pm64_partners", 1, 0, 1) != 0; }
bool HasPixls() { return portSpmPixlPartyOn() != 0; }
bool HasLuigisPartners() { return GetSetting("luigi_partners", 0, 0, 2) != 0; }

void Join(int member) { Keep("joined" + std::to_string(member), 1); }
bool HasJoined(int member) { return GetKept("joined" + std::to_string(member)) != 0; }

// (a mode has a party of its own)
bool IsLent(int place) { return !features::IsModeOn() && place >= 1 && place < pouch::PARTY_COUNT && GetKept("lent" + std::to_string(place)) != 0; }

namespace {

/**
 * Friends who needn't wait for the partner of their place (port/src/common/pm64_partner_pc.c, luigi_partners_pc.c): Watt and Dottie,
 * whose Ms. Mowz may come much later or never, are there after chapter 4, and Watt with her boss's defeat after chapter 3; Luigi's
 * partners as soon as they have been asked.
 */
bool CanComeFirst(int member) {
    if (GetPm64(member) == PM64_PARTNER_WATT || GetPixl(member) == PIXL_DOTTIE) {
        const int GLITZVILLE_OVER = 172, SHADOW_FROM = 201, SHADOW_TO = 212, TWILIGHT_OVER = 222;
        const bool isBossRule = GetPm64(member) != 0 && GetSetting("pm64_join", 1, 0, 1) != 0 && GetSetting("pm64_met_all", 0, 0, 1) == 0 && HasPm64Bosses();
        return modes::HasReached(TWILIGHT_OVER) ||
               (isBossRule && modes::HasReached(GLITZVILLE_OVER) && !(modes::HasReached(SHADOW_FROM) && !modes::HasReached(SHADOW_TO)) &&
                                          IsPm64BossBeaten(portPm64BossOf(PM64_PARTNER_WATT)));
    }
    return GetLuigis(member) != 0;
}

bool IsPlaceOpen(int member) {
    const int place = GetPlace(member);
    if (IsPartnerHere(place) && !IsLent(place)) {
        return true;
    }
    return pouch::g_PouchData != nullptr && place >= 1 && place < pouch::PARTY_COUNT && !pouch::g_PouchData->party[place].away &&
           (CanComeFirst(member) || pce_IsFriendFound(member));
}

}  // namespace

bool IsAvailable(int member) {
    if (!IsPlaceOpen(member) || pce_IsFriendLocked(member)) {  // (locked: a seed has him somewhere)
        return false;
    }
    if (const int partner = GetPm64(member)) {
        // "Beat their boss" asks for the boss only where he can be met.
        const bool needsBoss = GetSetting("pm64_join", 1, 0, 1) != 0 && GetSetting("pm64_met_all", 0, 0, 1) == 0 && HasPm64Bosses();
        return HasPm64Partners() && (!needsBoss || HasJoined(member) || IsPm64BossBeaten(portPm64BossOf(partner)));
    }
    if (const int pixl = GetPixl(member)) {
        return HasPixls() && (!IsPixlByBoss() || HasJoined(member) || IsPixlFree(pixl));
    }
    if (GetLuigis(member) != 0) {
        if (GetLuigis(member) == PORT_SL_FRIEND_PATTY && !HasPatty()) {
            return false;  // (without the disc he has no figure)
        }
        return HasLuigisPartners() && (GetSetting("luigi_met_all", 0, 0, 1) != 0 || HasJoined(member));
    }
    return true;
}

std::vector<int> GetNewcomers() {
    std::vector<int> members;
    for (int member = PORT_MEMBER_PM64_FIRST; member < PORT_MEMBER_COUNT; member++) {
        const bool isLinked = GetPm64(member) != 0 ? HasPm64Partners() : GetPixl(member) != 0 ? HasPixls() : GetLuigis(member) != 0 && HasLuigisPartners();
        const int place = GetPlace(member);
        if (isLinked && place >= 1 && place < pouch::PARTY_COUNT && !pouch::g_PouchData->party[place].joined) {
            members.push_back(member);
        }
    }
    return members;
}

void PutInParty(int place, int member) {
    if (member > place) {
        Keep("joined" + std::to_string(member), 1);
    }
    Keep("place" + std::to_string(place), member);
}

std::vector<int> GetChoices(int place) {
    std::vector<int> choices;
    if (!IsPartnerHere(place)) {
        return choices;
    }
    if (!IsLent(place)) {
        choices.push_back(place);
    }
    for (int member = PORT_MEMBER_PM64_FIRST; member < PORT_MEMBER_COUNT; member++) {
        if (GetPlace(member) == place && IsAvailable(member)) {
            choices.push_back(member);
        }
    }
    return choices;
}

int GetWorn(int place) {
    if (place < 1 || place >= pouch::PARTY_COUNT) {
        return 0;
    }
    const int member = GetKept("place" + std::to_string(place));
    if (member > place && GetPlace(member) == place && IsAvailable(member)) {
        return member;
    }
    if (IsLent(place)) {
        for (int other = PORT_MEMBER_PM64_FIRST; other < PORT_MEMBER_COUNT; other++) {
            if (GetPlace(other) == place && IsAvailable(other)) {
                return other;
            }
        }
    }
    return place;
}

namespace {

/** Doopliss has Mario's name and his party, and Mario is in Twilight, where that plays: the scenes and the fight there go by his being alone. */
bool IsPartyTaken() {
    const std::string map = pouch::g_PouchData->mapName;
    const std::string area = map.substr(0, 4);
    return (area == "usu_" || area == "gra_" || area == "jin_") && pce_HasStoryReached("STG4_10_02") && !pce_HasStoryReached("STG4_15_02");
}

/** Gives a place to the friends who come first, and takes it back when none of them is there any more. */
features::EachFrame s_Places([] {
    static int s_Wait = 0;
    if (++s_Wait < 30) {
        return;
    }
    s_Wait = 0;
    if (!features::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    const bool isTaken = IsPartyTaken();
    for (int place = 1; place < pouch::PARTY_COUNT; place++) {
        pouch::PouchParty& party = pouch::g_PouchData->party[place];
        const std::string mark = "lent" + std::to_string(place);
        if (party.joined && !IsLent(place)) {
            continue;
        }
        int first = 0;
        for (int member = PORT_MEMBER_PM64_FIRST; member < PORT_MEMBER_COUNT && first == 0 && !isTaken; member++) {
            first = GetPlace(member) == place && IsAvailable(member) ? member : 0;
        }
        if (first != 0 && !party.joined) {
            party.joined = true;
            Keep(mark, 1);
            Wear(place, first);
            fprintf(stderr, "[linked] %s comes before the partner of place %d\n", GetName(first).c_str(), place);
        } else if (first == 0 && party.joined && pouch::g_PouchData->followingParty != place) {
            // (one who walks with Mario now stays until another takes his turn)
            party.joined = false;
            Keep(mark, 0);
        }
    }
});

}  // namespace

void Wear(int place, int member) {
    if (GetPlace(member) == place && GetWorn(place) != member) {
        Keep("place" + std::to_string(place), member == place ? 0 : member);
        s_Changes++;
    }
}

unsigned GetChangeCount() { return s_Changes; }

int GetWornPm64(int place) { return GetPm64(GetWorn(place)); }
int GetWornPixl(int place) { return GetPixl(GetWorn(place)); }
int GetWornLuigi(int place) { return GetLuigis(GetWorn(place)); }

std::string GetName(int member) {
    if (const int partner = GetPm64(member)) {
        return portPm64PartnerName(partner);
    }
    if (const int pixl = GetPixl(member)) {
        const char* const name = portSpmPixlDiscName(pixl);
        return name != nullptr ? name : gPortPixlHosts[pixl - 1].name;
    }
    if (const int luigis = GetLuigis(member)) {
        const std::u16string name = features::GetText(LUIGIS[luigis - 1].name);
        return std::string(name.begin(), name.end());  // (names of plain letters)
    }
    if (member == pouch::PARTY_YOSHI && pouch::g_PouchData != nullptr && pouch::g_PouchData->yoshiName[0] != '\0') {
        return pouch::g_PouchData->yoshiName;
    }
    const char* const label = member >= 1 && member < pouch::PARTY_COUNT && pouch::g_PouchData != nullptr ? pouch::g_PouchData->getPartyName(member) : nullptr;
    s_AsksOwn = true;  // (the label itself would give the friend's name)
    const std::u16string name = label != nullptr ? hud::GetGameText(label) : std::u16string();
    s_AsksOwn = false;
    return shared::ToUtf8(name);
}

namespace {

/** Lines no longer than the game's window for what a partner is. */
std::string Wrap(const char* text, size_t width, size_t lines) {
    std::string out, line, word;
    size_t count = 1;
    const auto addWord = [&] {
        if (word.empty()) {
            return;
        }
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            if (count == lines) {
                word.clear();
                return;
            }
            out += line + "\n";
            line.clear();
            count++;
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    int depth = 0;
    for (const char* at = text;; at++) {
        if (*at == '<') {
            depth++;  // a command for the GameCube game's own text
        } else if (*at == '>' && depth > 0) {
            depth--;
            continue;
        }
        if (*at == '\0' || *at == ' ' || *at == '\n') {
            addWord();
            if (*at == '\0') {
                return out + line;
            }
        } else if (depth == 0) {
            word += *at;
        }
    }
}

}  // namespace

void ReplaceText(const std::string& from, const std::u16string& text) {
    // A number for each time: a window may still show the text of the battle before.
    static int s_Count = 0;
    std::string& label = s_Replaced[from];
    label = "LINKED_TEXT_" + std::to_string(s_Count++ % 64);
    features::SetText(label, text);
}

void RestoreTexts() { s_Replaced.clear(); }

namespace {

/** The texts of Paper Mario 64's moves (pm64_guests/partners_moves.cpp has English ones) in the ROM's words, or Paper Cut's. */
void TranslateMoves() {
    static const char* const MOVES[PM64_PARTNERS][4] = {
        {"HEADBONK", nullptr, "CHARGE", "MULTIBONK"},         {"SHELL_TOSS", "POWER_SHELL", "DIZZY_SHELL", "FIRE_SHELL"},
        {"BODY_SLAM", "BOMB", "POWER_BOMB", "MEGA_BOMB"},     {"SKY_DIVE", "SHELL_SHOT", "AIR_LIFT", "AIR_RAID"},
        {"ELECTRO_DASH", "POWER_SHOCK", "TURBO_CHARGE", "MEGA_SHOCK"}, {"BELLY_FLOP", "SQUIRT", "WATER_BLOCK", "TIDAL_WAVE"},
        {"SPINY_FLIP", "SPINY_SURGE", "CLOUD_NINE", "HURRICANE"},      {"SMACK", "OUTTA_SIGHT", "SPOOK", "FAN_SMACK"},
    };
    static bool s_IsDone = false;
    static unsigned s_Key = 0;
    if (!HasPm64Partners() || (s_IsDone && s_Key == portPm64WordsKey())) {
        return;
    }
    s_IsDone = true;
    s_Key = portPm64WordsKey();
    for (int partner = 1; partner <= PM64_PARTNERS; partner++) {
        for (int move = 0; move < 4; move++) {
            char name[128], about[768];
            if (portPm64MoveWordsText(partner, move, name, sizeof(name), about, sizeof(about)) == PM64_WORDS_HOST || !portPm64Utf8(name)) {
                continue;
            }
            // (the names that his own moves' weapons have: extern/paper_cut/src/common/pm64_moves/weapons.inc)
            const std::string number = std::to_string(partner) + "_" + std::to_string(move);
            features::SetText("pm64_mv_" + number, features::ToWide(Wrap(name, 40, 1)));
            features::SetText("pm64_desc_" + number, features::ToWide(Wrap(about, 36, 3)));
            if (MOVES[partner - 1][move] == nullptr) {
                continue;
            }
            const std::string label = std::string("PM64_GUESTS_MV_") + MOVES[partner - 1][move];
            features::SetText(label, features::ToWide(Wrap(name, 40, 1)));
            features::SetText(label + "_ABOUT", features::ToWide(Wrap(about, 36, 3)));
        }
    }
}
features::EachFrame s_Frame(TranslateMoves);

// ---- The wheel ----

int s_WheelPlace = 0;
int s_WheelFrames = 0;  // it goes away soon after the wheel no longer asks

/** On the game's plates: who is there under Mario's feet, over whom the wheel stands, and in the corner the key for the next one. */
features::EachFrame s_WheelFrame([] {
    if (s_WheelFrames <= 0) {
        return;
    }
    s_WheelFrames--;
    const std::vector<int> choices = GetChoices(s_WheelPlace);
    if (choices.size() < 2) {
        return;
    }
    static game_ui::Plate* const s_Name = new game_ui::Plate(game_ui::PLATE_FRIEND);
    static game_ui::Plate* const s_Next = new game_ui::Plate(game_ui::PLATE_KEYS);
    const int worn = GetWorn(s_WheelPlace);
    f32 x = hud::WIDTH * 0.5f, y = 790.0f;
    hud::Point feet;
    const auto* const player = features::GetPlayer();
    if (player != nullptr && hud::Project(player->m_Position, &feet)) {
        x = std::clamp(feet.x, 280.0f, hud::WIDTH - 280.0f);
        y = std::clamp(feet.y + 50.0f, 230.0f, hud::HEIGHT - 170.0f);
    }
    s_Name->set(features::ToWide(GetName(worn)), x - hud::WIDTH * 0.5f, hud::HEIGHT * 0.5f - y);
    size_t next = 0;
    while (next < choices.size() && choices[next] != worn) {
        next++;
    }
    s_Next->set(paper_cut::ToGameText("{Y} ") + features::ToWide(GetName(choices[(next + 1) % choices.size()])), 0.0f, 60.0f);  // (over "Go Alone")
});

}  // namespace
}  // namespace linked

bool pce_HasPartnerHimself(s32 id) { return pouch::g_PouchData->party[id].joined && !linked::IsLent(id); }

void pce_PartnerJoins(s32 id) {
    if (linked::IsLent(id)) {
        linked::Keep("lent" + std::to_string(id), 0);
        linked::Wear(id, id);
    }
}

void pce_WheelFriend(s32 party) {
    using namespace linked;
    s_WheelPlace = party;
    s_WheelFrames = 2;
    if ((hid::g_Manager->m_PadTrigger & hid::PAD_Y) == 0) {
        return;
    }
    const std::vector<int> choices = GetChoices(party);
    const int worn = GetWorn(party);
    for (size_t i = 0; choices.size() > 1 && i < choices.size(); i++) {
        if (choices[i] == worn) {
            Wear(party, choices[(i + 1) % choices.size()]);
            snd::se::Play("", "SE_SYS_PartyChange_Slide", snd::Fade(0.0f), 0.0f, 1.0f);
            return;
        }
    }
}

namespace {
/**
 * What the linked disc's own menu tells of a Pixl, for those of whom it holds here as well, when the disc has it in the menu's language.
 * Its button is the partner's button here. False: Paper Cut's words then.
 */
bool GetDiscHelp(int pixl, char* out, size_t size) {
    static const int SAME[] = {PIXL_THOREAU, PIXL_BOOMER, PIXL_SLIM, PIXL_THUDLEY, PIXL_CUDGE, PIXL_DOTTIE, PIXL_PICCOLO};
    const int menu = portTrLanguage();  // English, German, French, Spanish, Italian, as the disc has them after Japanese
    const char* const region = portSpmRegion();
    if (std::find(std::begin(SAME), std::end(SAME), pixl) == std::end(SAME) || menu < 0 || menu > 4 || region == nullptr || strcmp(region, "Japan") == 0 ||
        (menu != 0 && strcmp(region, "Europe") != 0)) {
        return false;
    }
    char raw[600];
    if (portSpmPixlLine(pixl, PORT_SPM_LINE_HELP, 0, menu + 1, PORT_SPM_TEXT_RAW, raw, sizeof(raw), nullptr) == 0) {
        return false;
    }
    std::string words;
    for (const char* p = raw; *p != '\0'; p++) {
        if (*p == '<') {
            const char* const end = strchr(p, '>');
            if (end == nullptr) {
                break;
            }
            words += strncmp(p, "<icon PAD_1 ", 12) == 0 ? "{X}" : "";
            p = end;
        } else {
            words += *p == '\n' ? ' ' : *p;
        }
    }
    if (words.size() < 8 || words.find("{X}") == std::string::npos) {
        return false;
    }
    portTextFromGame(words.c_str(), out, size);
    return out[0] != '\0';
}
}  // namespace

const char* pce_GetFriendLabel(const char* label) {
    using namespace linked;
    static const struct {
        const char* name;
        const char* about;
        int place;
    } PLACES[] = {
        {"name_party0", "msg_menu_party_kuri", pouch::PARTY_CHRISTINE}, {"name_party1", "msg_menu_party_noko", pouch::PARTY_NOKOTARO},
        {"name_party2", "msg_menu_party_bom", pouch::PARTY_BARREL},     {"name_party3_naming", "msg_menu_party_yoshi", pouch::PARTY_YOSHI},
        {"name_party3", "msg_menu_party_yoshi", pouch::PARTY_YOSHI},  // (the Yoshi has no name of his own)
        {"name_party4", "msg_menu_party_cloud", pouch::PARTY_CLOUD},    {"name_party5", "msg_menu_party_vivi", pouch::PARTY_VIVIAN},
        {"name_party6", "msg_menu_party_chu", pouch::PARTY_CHUCHULINA},
    };
    if (label != nullptr && !s_Replaced.empty() && !s_AsksOwn) {
        const auto found = s_Replaced.find(label);
        if (found != s_Replaced.end()) {
            return found->second.c_str();
        }
    }
    // Every text of the game comes through here, so most have to leave at once.
    if (label == nullptr || s_AsksOwn || (strncmp(label, "name_party", 10) != 0 && strncmp(label, "msg_menu_party_", 15) != 0)) {
        return label;
    }
    for (const auto& known : PLACES) {
        const bool isName = strcmp(label, known.name) == 0;
        if (!isName && strcmp(label, known.about) != 0) {
            continue;
        }
        if (const int pack = isName ? GetWornPack(known.place) : -1; pack >= 0) {
            const char* const name = portCharPackName(pack, portTrLanguage(), 0, 1);
            if (name == nullptr) {
                return label;
            }
            const std::string own = "PACK_NAME_" + std::to_string(pack);
            static std::map<std::string, std::string> s_PackLabels;  // (as below)
            features::SetText(own, features::ToWide(name));
            return s_PackLabels.emplace(own, own).first->second.c_str();
        }
        const int member = GetWorn(known.place);
        if (member <= known.place || member < PORT_MEMBER_PM64_FIRST) {
            return label;
        }
        if (const int luigis = GetWornLuigi(known.place)) {
            return isName ? LUIGIS[luigis - 1].name : LUIGIS[luigis - 1].about;
        }
        static std::map<int, std::string> s_Labels;  // (the texts are looked up on the main thread)
        std::string& own = s_Labels[member * 2 + isName];
        own = (isName ? "LINKED_NAME_" : "LINKED_ABOUT_") + std::to_string(member);
        std::string text = GetName(member);
        if (!isName) {
            char words[1024];
            if (const int pixl = GetWornPixl(known.place)) {
                if (!GetDiscHelp(pixl, words, sizeof(words))) {
                    snprintf(words, sizeof(words), "%s", portTrMessage(kHelp[pixl - 1]));
                }
            } else if (const int partner = GetWornPm64(known.place); partner == 0 || portPm64PartnerWords(partner, words, sizeof(words)) == 0) {
                return label;
            }
            text = Wrap(words, 34, 3);
        }
        features::SetText(own, isName ? features::ToWide(text) : paper_cut::ToLetters(paper_cut::ToGameText(text.c_str())));  // (the menu has its buttons as letters)
        return own.c_str();
    }
    return label;
}

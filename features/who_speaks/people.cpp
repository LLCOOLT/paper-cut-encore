// Who has a name of their own, and whether the player knows it: once a page of a message had the name in it, or once the
// story is past the scene in which it is said. What was heard is kept for each save slot in a file beside the saves.
#include "people.h"

#include <string.h>

#include <algorithm>
#include <iterator>
#include <sstream>
#include <vector>

#include "framework/kit.h"
#include "hud/hud.h"
#include "message_pages/message_pages.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "story_events/story_events.h"
#include "wld/fld/npc/npc.h"

static const pce::paper_cut::Setting s_OwnSetting("who_speaks_names");

namespace {

const char* const FILE_NAME = "who_speaks-heard.txt";

struct Person {
    const char* label;
    const char* story;  // the event from which on the name is known in any case, null: only once it was heard
    bool isMystery;     // "?????" until then
};
const Person s_People[] = {
    {"WHO_SPEAKS_NAME_PODLEY", "STG4_35", false},
    {"WHO_SPEAKS_NAME_PODLER", nullptr, false},
    {"WHO_SPEAKS_NAME_HERB_T", nullptr, false},
    {"WHO_SPEAKS_NAME_ISHNAIL", nullptr, false},
    {"WHO_SPEAKS_NAME_LUCKY", nullptr, false},
    {"WHO_SPEAKS_NAME_MASTER_CRASH", nullptr, false},
    {"WHO_SPEAKS_NAME_GENERAL_WHITE", "STG7_04", false},
    {"WHO_SPEAKS_NAME_LAHLA", nullptr, false},
    {"WHO_SPEAKS_NAME_PEEKA", nullptr, false},
    {"WHO_SPEAKS_NAME_HAMMA_JAMMA", nullptr, false},
    {"WHO_SPEAKS_NAME_DARKLY", "STG3_52", false},
    {"WHO_SPEAKS_NAME_GLOOMER", nullptr, false},
    {"WHO_SPEAKS_NAME_MR_HOGGLE", nullptr, false},
    {"WHO_SPEAKS_NAME_WONKY", nullptr, false},
    {"WHO_SPEAKS_NAME_GRIFTY", nullptr, false},
    {"WHO_SPEAKS_NAME_FRED", nullptr, false},
    {"WHO_SPEAKS_NAME_NOB", nullptr, false},
    {"WHO_SPEAKS_NAME_ROB", nullptr, false},
    {"WHO_SPEAKS_NAME_SWOB", nullptr, false},
    {"WHO_SPEAKS_NAME_GOB", nullptr, false},
    {"WHO_SPEAKS_NAME_DAZZLE", nullptr, false},
    {"WHO_SPEAKS_NAME_MERLUVLEE", nullptr, false},
    {"WHO_SPEAKS_NAME_MERLEE", nullptr, false},
    {"WHO_SPEAKS_NAME_CHET_RIPPO", nullptr, false},
    {"WHO_SPEAKS_NAME_LUMPY", nullptr, false},
    {"btl_un_monban", nullptr, false},
    {"WHO_SPEAKS_NAME_GARF", nullptr, false},
    {"WHO_SPEAKS_NAME_GOOSE", nullptr, false},
    {"WHO_SPEAKS_NAME_MOUSIMILIAN", nullptr, false},
    {"WHO_SPEAKS_NAME_PIERRE", nullptr, false},
    {"WHO_SPEAKS_NAME_GOOMTHER", nullptr, false},
    {"WHO_SPEAKS_NAME_GOOMEZ", nullptr, false},
    {"WHO_SPEAKS_NAME_MCGOOMBA", nullptr, false},
    {"WHO_SPEAKS_NAME_GOOMFREY", nullptr, false},
    {"WHO_SPEAKS_NAME_GOOM_GOOM", nullptr, false},
    {"WHO_SPEAKS_NAME_SWINDELL", nullptr, false},
    {"WHO_SPEAKS_NAME_LARSON", nullptr, false},
    {"WHO_SPEAKS_NAME_EDDIE_THE_MASK", nullptr, false},
    {"WHO_SPEAKS_NAME_ARFUR", nullptr, false},
    {"WHO_SPEAKS_NAME_DON_PIANTA", "STG2_45", false},
    {"WHO_SPEAKS_NAME_VINNY", nullptr, false},
    {"WHO_SPEAKS_NAME_TONY", nullptr, false},
    {"WHO_SPEAKS_NAME_ROCKO", nullptr, false},
    {"WHO_SPEAKS_NAME_FRANCESCA", "STG2_47", false},
    {"WHO_SPEAKS_NAME_FRANKIE", "STG2_47", false},
    {"WHO_SPEAKS_NAME_TOADSWORTH", nullptr, false},
    {"WHO_SPEAKS_NAME_THRIFF_T", nullptr, false},
    {"WHO_SPEAKS_NAME_PLENN_T", nullptr, false},
    {"WHO_SPEAKS_NAME_NIFF_T", nullptr, false},
    {"WHO_SPEAKS_NAME_PORTER", nullptr, false},
    {"WHO_SPEAKS_NAME_LAKI", nullptr, false},
    {"WHO_SPEAKS_NAME_STEWART", nullptr, false},
    {"WHO_SPEAKS_NAME_PINE_T_JR", nullptr, false},
    {"WHO_SPEAKS_NAME_PINE_T_SR", nullptr, false},
    {"WHO_SPEAKS_NAME_TOCE_T", nullptr, false},
    {"WHO_SPEAKS_NAME_BOMBERTO", nullptr, false},
    {"WHO_SPEAKS_NAME_MAYOR_KROOP", nullptr, false},
    {"WHO_SPEAKS_NAME_KOOPLEY", "STG1_17", false},
    {"WHO_SPEAKS_NAME_KOOPIE_KOO", nullptr, false},
    {"WHO_SPEAKS_NAME_BUB_ULBER", nullptr, false},
    {"WHO_SPEAKS_NAME_KOOPOOK", nullptr, false},
    {"WHO_SPEAKS_NAME_MAYOR_DOUR", nullptr, false},
    {"WHO_SPEAKS_NAME_EVE", nullptr, false},
    {"WHO_SPEAKS_NAME_PUNIPER", "STG2_14", false},
    {"WHO_SPEAKS_NAME_PETUNI", "STG2_20", false},
    {"WHO_SPEAKS_NAME_JABBLE", "STG2_18", false},
    {"WHO_SPEAKS_NAME_PUNGRY", nullptr, false},
    {"WHO_SPEAKS_NAME_PUNGENT", nullptr, false},
    {"WHO_SPEAKS_NAME_PUNI_ELDER", nullptr, false},
    {"WHO_SPEAKS_NAME_DOE_T", nullptr, false},
    {"WHO_SPEAKS_NAME_PA_PATCH", "STG5_12", false},
    {"WHO_SPEAKS_NAME_FOUR_EYES", "STG5_31", false},
    {"WHO_SPEAKS_NAME_DUPREE", nullptr, false},
    {"WHO_SPEAKS_NAME_BANDY_ANDY", nullptr, false},
    {"WHO_SPEAKS_NAME_KING_K", nullptr, false},
    {"WHO_SPEAKS_NAME_SHELLSHOCK", nullptr, false},
    {"WHO_SPEAKS_NAME_SPIKY_JOE", nullptr, false},
    {"WHO_SPEAKS_NAME_KOOPINATOR", nullptr, false},
    {"WHO_SPEAKS_NAME_CLEFTOR", nullptr, false},
    {"WHO_SPEAKS_NAME_SIR_SWOOP", nullptr, false},
    {"WHO_SPEAKS_NAME_BOW", nullptr, false},
    {"WHO_SPEAKS_NAME_BOOTLER", nullptr, false},
    {"WHO_SPEAKS_NAME_ZIP_TOAD", "STG6_10", false},
    {"WHO_SPEAKS_NAME_HEFF_T", nullptr, false},
    {"WHO_SPEAKS_NAME_SYLVIA", nullptr, false},
    {"WHO_SPEAKS_NAME_GOLDBOB", nullptr, false},
    {"WHO_SPEAKS_NAME_BUB", "STG6_09", false},
    {"WHO_SPEAKS_NAME_TOODLES", nullptr, false},
    {"WHO_SPEAKS_NAME_TOADIA", nullptr, false},
    {"WHO_SPEAKS_NAME_GHOST_T", nullptr, false},
    {"WHO_SPEAKS_NAME_CHEF_SHIMI", nullptr, false},
    {"btl_un_powan", "STG6_06", false},
    {"btl_un_batten_leader", "STG1_19", false},
    {"btl_un_sanders", "STG4_33", false},
    {"WHO_SPEAKS_NAME_TOADETTE", nullptr, false},
    {"btl_un_rampell", "STG4_14", true},
    {"btl_un_christine", "STG0_07", true},
    {"btl_un_kanbu1", "STG0_04", true},
    {"btl_un_frankli", "STG0_09", true},
    {"btl_un_nokotarou", "STG1_03", true},
    {"btl_un_chuchurina", "STG1_15_01", true},
    {"btl_un_majolyne1", "STG1_18", true},
    {"btl_un_marilyn1", "STG1_18", true},
    {"btl_un_vivian", "STG1_18", true},
    {"btl_un_bunbaba", "STG8_04", true},
};

/** Who is who: by the name that a room has for the character, or by the kind it is made from. */
struct Match {
    const char* name;  // null: any
    const char* kind;  // null: any
    const char* map;   // how the room's name begins, null: any
    s32 person;
};
const Match s_Matches[] = {
    {"マスター", nullptr, "gor_01", 0},
    {"酒場店主", nullptr, nullptr, 1},
    {nullptr, "マスター（地下）", nullptr, 2},
    {nullptr, "盗賊団親分", nullptr, 3},
    {nullptr, "デブボムヘイ", nullptr, 4},
    {"オクトール", nullptr, nullptr, 5},
    {nullptr, "ホワイト将軍", nullptr, 6},
    {"カジノ店員", nullptr, "gor_03", 7},
    {"店員", nullptr, "gor_03", 8},
    {"ハンマーブロス", nullptr, "tou_", 9},
    {nullptr, "クラガリさん", nullptr, 10},
    {"村人Ａ", nullptr, "usu_", 11},
    {"ブタ村人Ａ", nullptr, "usu_", 11},
    {nullptr, "ホットドッグ屋", nullptr, 12},
    {nullptr, "情報屋ケチ", nullptr, 13},
    {nullptr, "情報屋完璧", nullptr, 14},
    {nullptr, "スラリー", nullptr, 15},
    {nullptr, "ニトロ", nullptr, 16},
    {nullptr, "ペントリット", nullptr, 17},
    {"ボムヘイE", nullptr, "bom_", 18},
    {"ボムヘイH", nullptr, "bom_", 19},
    {nullptr, "星マニア", nullptr, 20},
    {nullptr, "うらない師", nullptr, 21},
    {nullptr, "まじない師", nullptr, 22},
    {nullptr, "パワーダウン屋", nullptr, 23},
    {"モコリム", nullptr, nullptr, 24},
    {"盗賊団１", nullptr, nullptr, 25},
    {"盗賊団２", nullptr, nullptr, 26},
    {"盗賊団３", nullptr, nullptr, 27},
    {"チューさん１", nullptr, "gor_", 28},
    {"チューさん３", nullptr, "gor_", 29},
    {"クリボー１", nullptr, "gor_01", 30},
    {"クリボー１", nullptr, "gor_03", 31},
    {"クリボー３", nullptr, "gor_01", 32},
    {"クリボー４", nullptr, "gor_02", 33},
    {nullptr, "クリチェロ", nullptr, 34},
    {"ボロドー１", nullptr, "gor_02", 35},
    {"ボロドー２", nullptr, "gor_0", 36},
    {"ボロドー３", nullptr, "tik_00", 37},
    {"ロテン３", nullptr, nullptr, 38},
    {nullptr, "マフィアボス", nullptr, 39},
    {"マフィア１", nullptr, nullptr, 40},
    {"マフィア２", nullptr, nullptr, 41},
    {"マフィア３", nullptr, nullptr, 42},
    {nullptr, "モニー", nullptr, 43},
    {nullptr, "ピートン", nullptr, 44},
    {nullptr, "キノじい", nullptr, 45},
    {"店長", nullptr, "gor_00", 46},
    {"店員", nullptr, "gor_01", 46},
    {"店員", nullptr, "muj_", 46},
    {"店長", nullptr, "gor_01", 47},
    {"店員", nullptr, "nok_00", 48},
    {"駅員", nullptr, "gor_04", 49},
    {"ジュゲムＡ", nullptr, "gor_04", 50},
    {nullptr, "飛行船係員", nullptr, 51},
    {"キーノ", nullptr, nullptr, 52},
    {"マッキノ", nullptr, nullptr, 53},
    {"ノコノコK", nullptr, "nok_01", 54},
    {"水夫ボム兵Ａ", nullptr, "gor_00", 55},
    {nullptr, "ノコ村村長", nullptr, 56},
    {nullptr, "ノコタロウ父", nullptr, 57},
    {nullptr, "ノコリン", nullptr, 58},
    {nullptr, "フラワーさん", "nok_00", 59},
    {"ノッコス", nullptr, nullptr, 60},
    {nullptr, "ウスグラ村長", nullptr, 61},
    {nullptr, "ウスグラ村長音付き", nullptr, 61},
    {"ブタ村長", nullptr, "usu_", 61},
    {"おばさん", nullptr, "usu_", 62},
    {"ブタおばさん", nullptr, "usu_", 62},
    {nullptr, "ライバル", nullptr, 63},
    {nullptr, "ガイド妹", nullptr, 64},
    {nullptr, "ちびトゲ", nullptr, 65},
    {"プニ情報屋", nullptr, "mri_", 66},
    {nullptr, "プニ店員", nullptr, 67},
    {nullptr, "プニ族長老", nullptr, 68},
    {nullptr, "ファビオ", nullptr, 69},
    {nullptr, "ガラの悪い水夫", nullptr, 70},
    {nullptr, "めがね水夫", nullptr, 71},
    {nullptr, "キザ野郎", nullptr, 72},
    {nullptr, "ボロドーキング", nullptr, 73},
    {"マイケル", nullptr, nullptr, 74},
    {"ウラノコ", nullptr, "tou_", 75},
    {"トゲメット", nullptr, "tou_08", 76},
    {"トゲノコエース", nullptr, "tou_", 77},
    {"ガンガン", nullptr, nullptr, 78},
    {"ポグ", nullptr, nullptr, 79},
    {nullptr, "レサレサ", nullptr, 80},
    {nullptr, "セバスチャン", nullptr, 81},
    {nullptr, "トロン", nullptr, 82},
    {nullptr, "グルメキノピオ", nullptr, 83},
    {nullptr, "ナリキンママ", nullptr, 84},
    {nullptr, "ナリキンパパ", nullptr, 85},
    {nullptr, "コナリキン", nullptr, 86},
    {nullptr, "マダム", nullptr, 87},
    {"キノビア", nullptr, nullptr, 88},
    {nullptr, "ゆうれい", nullptr, 89},
    {nullptr, "コック", nullptr, 90},
    {nullptr, "ポワン探偵", nullptr, 91},
    {nullptr, "第三勢力総統", nullptr, 92},
    {nullptr, "バレル", nullptr, 93},
    {nullptr, "情開キノピコ", nullptr, 94},
    {nullptr, "ランペル", nullptr, 95},
    {nullptr, "ランペル音付き", nullptr, 95},
    {nullptr, "クリスチーヌ", nullptr, 96},
    {nullptr, "第三勢力幹部", nullptr, 97},
    {nullptr, "フランクリ", nullptr, 98},
    {nullptr, "ノコタロウ", nullptr, 99},
    {nullptr, "チュチュリーナ", nullptr, 100},
    {nullptr, "マジョリン", nullptr, 101},
    {nullptr, "謎の人", nullptr, 101},
    {nullptr, "マリリン", nullptr, 102},
    {nullptr, "ビビアン", nullptr, 103},
    {nullptr, "ブンババ", nullptr, 104},
};

std::vector<std::string> s_Heard;  // labels, of the slot
s32 s_Slot = -1;

void Load() {
    const s32 slot = pouch::g_PouchData->config.saveSlot;
    if (slot == s_Slot) {
        return;
    }
    s_Slot = slot;
    s_Heard.clear();
    for (const std::string& line : pce::features::ReadLines(FILE_NAME)) {
        std::istringstream words(line);
        s32 of;
        std::string label;
        if (words >> of >> label && of == slot) {
            s_Heard.push_back(label);
        }
    }
}

void Save() {
    std::vector<std::string> lines;
    for (const std::string& line : pce::features::ReadLines(FILE_NAME)) {
        if (atoi(line.c_str()) != s_Slot) {
            lines.push_back(line);
        }
    }
    for (const std::string& label : s_Heard) {
        lines.push_back(std::to_string(s_Slot) + " " + label);
    }
    pce::features::WriteLines(FILE_NAME, lines);
}

bool WasHeard(const Person& person) { return std::find(s_Heard.begin(), s_Heard.end(), person.label) != s_Heard.end(); }

bool IsKnown(const Person& person) {
    return s_OwnSetting.IsOn() || (person.story != nullptr && story_events::IsAtOrPast(person.story)) ||
           WasHeard(person);
}

/** A letter that a word goes on with. Japanese has no such borders between its words. */
bool IsOfWord(char16_t c) {
    return (c >= u'0' && c <= u'9') || (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') || c == u'-' || (c >= 0xc0 && c < 0x250);
}

/** Whether the name is in the text, as a word of its own; a line may end between its parts. */
bool IsNamedIn(std::u16string text, const std::u16string& name) {
    std::replace(text.begin(), text.end(), u'\n', u' ');
    for (size_t at = text.find(name); at != std::u16string::npos; at = text.find(name, at + 1)) {
        const size_t end = at + name.size();
        if ((at == 0 || !IsOfWord(text[at - 1]) || !IsOfWord(name.front())) &&
            (end == text.size() || !IsOfWord(text[end]) || !IsOfWord(name.back()))) {
            return true;
        }
    }
    return false;
}

message_pages::Listener s_Listener([](msg::Message& message, const std::u16string& text) {
    // The options name some of the people too, which is not hearing of them.
    if (message_pages::IsOfOptions(message)) {
        return;
    }
    // Heard also while no names are shown: they may be turned on later.
    Load();
    bool isNew = false;
    for (const Person& person : s_People) {
        if (WasHeard(person)) {
            continue;
        }
        const std::u16string name = who_speaks::GetAnyText(person.label);
        if (name.size() > 1 && IsNamedIn(text, name)) {
            s_Heard.push_back(person.label);
            isNew = true;
        }
    }
    if (isNew) {
        Save();
    }
}, [](const msg::Message&) {});

}  // namespace

std::u16string who_speaks::GetAnyText(const char* label) {
    const std::u16string text = strncmp(label, "WHO_SPEAKS_", 11) == 0 ? pce::hud::GetText(label) : pce::hud::GetGameText(label);
    return text == u"-" ? std::u16string() : text;  // a language that never says this name
}

std::u16string who_speaks::GetOwnName(const wld::fld::npc::Npc& npc) {
    const std::string& map = pouch::g_PouchData->mapName;
    const char* kind = npc.m_Data != nullptr && npc.m_Data->id != nullptr ? npc.m_Data->id : "";
    for (const Match& match : s_Matches) {
        if ((match.name != nullptr && strcmp(match.name, npc.m_Name) != 0) || (match.kind != nullptr && strcmp(match.kind, kind) != 0) ||
            (match.map != nullptr && map.compare(0, strlen(match.map), match.map) != 0)) {
            continue;
        }
        const Person& person = s_People[match.person];
        Load();
        return IsKnown(person) ? GetAnyText(person.label) : person.isMystery ? pce::hud::GetGameText("btl_un_hatena") : u"";
    }
    return u"";
}

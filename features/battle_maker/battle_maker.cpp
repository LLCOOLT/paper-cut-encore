// The battle maker: a place's stage and enemies, a Mario, a goal and rules. The battles are kept in battles.txt in the
// save folder, a line each, so that one can be given to somebody else.

#include <algorithm>
#include <sstream>

#include "../shared/desktop.h"
#include "battle_kit/challenge.h"
#include "nn/swkbd/swkbd_Api.h"
#include "paper_cut/fights_battles.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/fights_numbers.h"
#include "port/tr.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

using namespace kit;

const char FILE_NAME[] = "battles.txt";
const char CODE_PREFIX[] = "PCEBTL1:";
const char SHARED_PREFIX[] = "PCBATTLE1:";  // Paper Cut's codes, for both games
const size_t MOST_BATTLES = 64, MOST_FOES = 5, MOST_THINGS = 6, TITLE_MAX_BYTES = 24;
const int MOST_ROUNDS = 30;

const char* const PLACES[] = {"tik", "hei", "gon", "gor", "jin", "mri", "dou", "muj", "eki", "rsh", "bom", "moo", "aji", "gra", "pik", "las"};
const Goal GOALS[] = {GOAL_WIN, GOAL_SURVIVE, GOAL_PARTNER, GOAL_NO_HITS, GOAL_ITEMS, GOAL_NO_COMMANDS};
const Rule RULES[] = {RULE_NO_ITEMS, RULE_NO_DAMAGE, RULE_NO_JUMP, RULE_NO_HAMMER, RULE_NO_SPECIAL};
const char* const RULE_NAMES[] = {"BATTLE_KIT_NO_ITEMS", "BATTLE_KIT_NO_DAMAGE", "BATTLE_KIT_NO_JUMP", "BATTLE_KIT_NO_HAMMER", "BATTLE_KIT_NO_SPECIAL"};

const std::vector<std::string> BADGES = {
    "ITEM_BADGE_GATSUN_JUMP",       "ITEM_BADGE_TUGITUGI_JUMP",      "ITEM_BADGE_RENZOKU_JUMP",    "ITEM_BADGE_TATSUMAKI_JUMP",
    "ITEM_BADGE_MINIMINI_FUMI",     "ITEM_BADGE_NEMURASE_FUMI",      "ITEM_BADGE_FUNYAFUNYA_JUMP", "ITEM_BADGE_GATSUN_NAGURI",
    "ITEM_BADGE_JISHIN_HAMMER",     "ITEM_BADGE_HAMMER_NAGERU",      "ITEM_BADGE_TSURANUKI_NAGURI", "ITEM_BADGE_CONFUSE_HAMMER",
    "ITEM_BADGE_FIRE_NAGURI",       "ITEM_BADGE_ICE_NAGURI",         "ITEM_BADGE_CHARGE",          "ITEM_BADGE_SUPER_APPEAL",
    "ITEM_BADGE_POWER_PLUS",        "ITEM_BADGE_POWER_PLUS_P",       "ITEM_BADGE_MOROHA_NO_YAIBA", "ITEM_BADGE_ITI_KA_BATI_KA",
    "ITEM_BADGE_KIKEN_DE_POWER",    "ITEM_BADGE_PINCH_DE_GANBARU",   "ITEM_BADGE_PINCH_DE_MAMORU", "ITEM_BADGE_BOUGYO_PLUS",
    "ITEM_BADGE_NICE_DE_BOUGYO",    "ITEM_BADGE_HEART_FUERU",        "ITEM_BADGE_FLOWER_FUERU",    "ITEM_BADGE_FLOWER_SETUYAKU",
    "ITEM_BADGE_ICENO_CHIKARA",     "ITEM_BADGE_TOGE_WO_GUARD",      "ITEM_BADGE_ITUMO_GENKI",     "ITEM_BADGE_BIRIBIRI",
    "ITEM_BADGE_2BAI_DAMAGE",       "ITEM_BADGE_JUMP_ONLY",          "ITEM_BADGE_HAMMER_ONLY",     "ITEM_BADGE_DAMAGE_GAESHI",
    "ITEM_BADGE_HAPPY_HEART",       "ITEM_BADGE_HAPPY_FLOWER",       "ITEM_BADGE_HEART_SUITORU",   "ITEM_BADGE_FLOWER_SUITORU",
    "ITEM_BADGE_PINCH_DE_LUCKY",    "ITEM_BADGE_TAMA_NI_LUCKY",      "ITEM_BADGE_2KAI_ITEM",       "ITEM_BADGE_TIMING_OSHIEERU",
};
const std::vector<std::string> ITEMS = {
    "ITEM_USE_KINOKO",           "ITEM_USE_SUPER_KINOKO",     "ITEM_USE_ULTRA_KINOKO",      "ITEM_USE_KINKYUU_KINOKO",  "ITEM_USE_HONEY_SYRUP",
    "ITEM_USE_MAPLE_SYRUP",      "ITEM_USE_ROYAL_JELLY",      "ITEM_USE_SUKKIRI_DRINK",     "ITEM_USE_FIRE_FLOWER",     "ITEM_USE_KAMINARI_GOROGORO",
    "ITEM_USE_KAMINARI_DOKKAN",  "ITEM_USE_KIRAKIRA_OTOSHI",  "ITEM_USE_KOORINO_IBUKI",     "ITEM_USE_YURAYURA_JISHIN", "ITEM_USE_POW_BLOCK",
    "ITEM_USE_DEKADEKA_DRINK",   "ITEM_USE_KATIKATI_KOURA",   "ITEM_USE_TERESANO_FUKU",     "ITEM_USE_TEKI_YOKEERU",    "ITEM_USE_BIRIBIRI_KINOKO",
    "ITEM_USE_MADOWASENO_KONA",  "ITEM_USE_NEMURE_YOIKOYO",   "ITEM_USE_STOP_WATCH",        "ITEM_USE_GURUGURU_MEMAWASHI", "ITEM_USE_MINIMINI_KUN",
    "ITEM_USE_FUNYAFUNYA_KUN",   "ITEM_USE_SHIKAESHINO_KONA", "ITEM_USE_SUITOORU",          "ITEM_USE_IREKAEERU",       "ITEM_USE_ATTIIKE_SHISSHI",
};

struct MadeBattle {
    std::string place = PLACES[0];
    std::string stage;  // the battle whose stage it is; empty: the place's first
    std::vector<std::string> foes;
    int tier = 0;
    int partner = pouch::PARTY_CHRISTINE;
    std::vector<std::string> badges, items;
    int goal = GOAL_WIN;
    int rounds = 5;
    unsigned rules = 0;
    int isWon = 0;  // by whoever made it: it can be won
    std::string title;
};

/** Removes control characters and delimiters, trims spaces, and caps at TITLE_MAX_BYTES on a UTF-8 boundary. */
std::string SanitizeTitle(const std::string& raw) {
    std::string cleaned;
    for (const char c : raw) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f || c == ';' || c == '=') {
            continue;
        }
        cleaned += c;
    }
    const size_t start = cleaned.find_first_not_of(' ');
    if (start == std::string::npos) {
        return std::string();
    }
    const size_t end = cleaned.find_last_not_of(' ');
    cleaned = cleaned.substr(start, end - start + 1);
    if (cleaned.size() <= TITLE_MAX_BYTES) {
        return cleaned;
    }
    size_t cut = TITLE_MAX_BYTES;
    while (cut > 0 && (static_cast<unsigned char>(cleaned[cut]) & 0xc0) == 0x80) {
        cut--;
    }
    cleaned.erase(cut);
    while (!cleaned.empty() && cleaned.back() == ' ') {
        cleaned.pop_back();
    }
    return cleaned;
}

bool AskTitle(std::string* title) {
    nn::swkbd::ShowKeyboardArg arg;
    nn::swkbd::InitializeKeyboardConfig(&arg.keyboardConfig);
    nn::swkbd::MakePreset(&arg.keyboardConfig, nn::swkbd::Preset_Default);
    arg.keyboardConfig.textMinLength = 0;
    arg.keyboardConfig.textMaxLength = static_cast<int>(TITLE_MAX_BYTES);
    arg.keyboardConfig.isUseUtf8 = true;
    const Text header = Say("BATTLE_MAKER_NAME_ASK");
    nn::swkbd::SetHeaderText(&arg.keyboardConfig, header.c_str());
    std::vector<char> work(nn::swkbd::GetRequiredWorkBufferSize(false));
    arg.workBuf = work.data();
    arg.workBufSize = work.size();
    std::vector<char> typed(nn::swkbd::GetRequiredStringBufferSize());
    nn::swkbd::String text = {typed.data(), typed.size()};
    if (!nn::swkbd::ShowKeyboard(&text, arg).IsSuccess()) {
        return false;
    }
    *title = SanitizeTitle(typed.data());
    return true;
}

std::vector<std::string> Split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::stringstream stream(text);
    for (std::string part; std::getline(stream, part, separator);) {
        parts.push_back(part);
    }
    return parts;
}
std::string Merge(const std::vector<std::string>& parts) {
    std::string text;
    for (const std::string& part : parts) {
        text += (text.empty() ? "" : ",") + part;
    }
    return text;
}

/** Whether the place has this battle, met by chance or not. */
bool FindBattle(const std::string& place, const std::string& name) {
    const std::vector<fights::Group>& groups = fights::GetGroups(place);
    return std::any_of(groups.begin(), groups.end(), [&name](const fights::Group& group) { return group.name == name; });
}

/** "place=tik;stage=..;foes=..,..;tier=0;.." Only names of the game are in it. */
std::string Write(const MadeBattle& b) {
    std::string text = "place=" + b.place + ";stage=" + b.stage + ";foes=" + Merge(b.foes) + ";tier=" + std::to_string(b.tier) +
                       ";partner=" + std::to_string(b.partner) + ";badges=" + Merge(b.badges) + ";items=" + Merge(b.items) +
                       ";goal=" + std::to_string(b.goal) + ";rounds=" + std::to_string(b.rounds) + ";rules=" + std::to_string(b.rules) +
                       ";won=" + std::to_string(b.isWon);
    if (!b.title.empty()) {
        text += ";title=" + b.title;
    }
    return text;
}

/** Paper Cut's code. Its places, enemies and things are the GameCube game's, by numbers. */
bool ReadShared(const std::string& code, MadeBattle* battle, std::string* why) {
    Challenge made;
    std::string title;
    bool isWon = false;
    if (const char* reason = fights::ReadMadeCode(code, &made, &title, &isWon)) {
        *why = reason;
        return false;
    }
    MadeBattle b;
    b.place = made.waves.front().place;
    b.stage = made.waves.front().stage;
    for (const Foe& foe : made.waves.front().foes) {
        b.foes.push_back(foe.kind);
    }
    b.tier = made.tier;
    b.partner = made.partner;
    b.badges = made.badges;
    b.items = made.items;
    b.goal = made.goal;
    b.rounds = made.rounds;
    b.rules = made.rules;
    b.isWon = isWon ? 1 : 0;
    b.title = SanitizeTitle(title);
    *battle = b;
    return true;
}

/** False: the line is no battle that can be fought. What it says may come from somebody else. */
bool Read(const std::string& line, MadeBattle* battle, std::string* why = nullptr) {
    const size_t first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return false;
    }
    const size_t last = line.find_last_not_of(" \t\r\n");
    std::string trimmed = line.substr(first, last - first + 1);
    const size_t prefixLen = sizeof(CODE_PREFIX) - 1;
    if (trimmed.compare(0, prefixLen, CODE_PREFIX) == 0) {
        trimmed.erase(0, prefixLen);
    }
    if (trimmed.compare(0, sizeof(SHARED_PREFIX) - 1, SHARED_PREFIX) == 0) {
        std::string reason;
        return ReadShared(trimmed, battle, why != nullptr ? why : &reason);
    }
    MadeBattle b;
    for (const std::string& part : Split(trimmed, ';')) {
        const size_t equals = part.find('=');
        if (equals == std::string::npos) {
            return false;
        }
        const std::string name = part.substr(0, equals), value = part.substr(equals + 1);
        const int number = atoi(value.c_str());
        if (name == "place") {
            b.place = value;
        } else if (name == "stage") {
            b.stage = value;
        } else if (name == "foes") {
            b.foes = Split(value, ',');
        } else if (name == "tier") {
            b.tier = number;
        } else if (name == "partner") {
            b.partner = number;
        } else if (name == "badges") {
            b.badges = Split(value, ',');
        } else if (name == "items") {
            b.items = Split(value, ',');
        } else if (name == "goal") {
            b.goal = number;
        } else if (name == "rounds") {
            b.rounds = number;
        } else if (name == "rules") {
            b.rules = static_cast<unsigned>(number) & 31;
        } else if (name == "won") {
            b.isWon = number;
        } else if (name == "title") {
            b.title = SanitizeTitle(value);
        }
    }
    const auto isAllIn = [](const std::vector<std::string>& some, const std::vector<std::string>& all) {
        return some.size() <= MOST_THINGS &&
               std::all_of(some.begin(), some.end(), [&all](const std::string& one) {
                   // (a code of Paper Cut's may have any of the game's)
                   return std::find(all.begin(), all.end(), one) != all.end() || pce::field::GetItemNumber(one.c_str()) > 0;
               });
    };
    const bool isPlace = std::find(std::begin(PLACES), std::end(PLACES), b.place) != std::end(PLACES);
    const bool isGoal = std::find(std::begin(GOALS), std::end(GOALS), static_cast<Goal>(b.goal)) != std::end(GOALS);
    if (!isPlace || !isGoal || b.foes.empty() || b.foes.size() > MOST_FOES || !std::all_of(b.foes.begin(), b.foes.end(), IsKind) || b.tier < 0 ||
        b.tier >= TIERS || b.partner < 0 || b.partner >= pouch::PARTY_COUNT || b.rounds < 1 || b.rounds > MOST_ROUNDS || !isAllIn(b.badges, BADGES) ||
        !isAllIn(b.items, ITEMS)) {
        return false;
    }
    // The game has only the stages of the place at hand, and its enemies; the plain Goomba goes anywhere.
    const Area& area = GetArea(b.place);
    const bool isStage = b.stage.empty() || std::any_of(area.stages.begin(), area.stages.end(), [&b](const Area::Group& group) { return group.name == b.stage; }) ||
                         FindBattle(b.place, b.stage);
    if (!isStage || !std::all_of(b.foes.begin(), b.foes.end(), [&area](const std::string& foe) {
            return foe == "クリボー" || std::find(area.kinds.begin(), area.kinds.end(), foe) != area.kinds.end();
        })) {
        return false;
    }
    *battle = b;
    return true;
}

Challenge MakeChallenge(const MadeBattle& b) {
    Wave wave = {b.place, {}, b.stage};
    for (const std::string& foe : b.foes) {
        wave.foes.push_back({foe, 1});
    }
    return {{wave}, b.tier, b.partner, b.badges, b.items, {0, 0, 0, 0}, b.goal, 0, nullptr, b.rounds, b.rounds, b.rules, 0};
}

Text GetPlaceName(const std::string& place) {
    std::string label = "BATTLE_MAKER_PLACE_" + place;
    std::transform(label.begin(), label.end(), label.begin(), [](char c) { return static_cast<char>(toupper(static_cast<unsigned char>(c))); });
    return Say(label);
}
Text GetFoeNames(const MadeBattle& b) {
    std::vector<Text> names;
    for (const std::string& foe : b.foes) {
        names.push_back(GetKindName(foe));
    }
    return Join(names);
}

class BattleMaker : public Mode {
public:
    void Begin() override {
        for (const std::string& line : ReadLines(FILE_NAME)) {
            MadeBattle battle;
            if (Read(line, &battle)) {
                m_Battles.push_back(battle);
            } else {
                m_Others.push_back(line);  // they stay in the file
            }
        }
    }

    void Next() override {
        switch (m_Page) {
        case PAGE_LIST:
            AskList();
            break;
        case PAGE_BATTLE:
            AskBattle();
            break;
        case PAGE_FOES:
            AskFoes();
            break;
        case PAGE_BADGES:
            AskThings(&Get()->badges, BADGES, "BATTLE_MAKER_WHICH_BADGES");
            break;
        case PAGE_ITEMS:
            AskThings(&Get()->items, ITEMS, "BATTLE_MAKER_WHICH_ITEMS");
            break;
        case PAGE_RULES:
            AskRules();
            break;
        case PAGE_FIGHT:
            m_Run.FightWave();
            break;
        case PAGE_OVER:
            break;
        }
    }

    void Setup() override { m_Run.Setup(); }
    void Frame() override { m_Run.Frame(); }
    int Strike(wld::btl::unit::BTLUNIT*, int damage) override { return m_Run.Strike(damage); }

    void End() override {
        if (!m_Run.End()) {
            return;
        }
        m_Page = PAGE_BATTLE;
        Log(std::string("result: ") + (m_Run.IsSolved() ? "won" : "not won"));
        if (!m_Run.IsSolved()) {
            Show(Say("BATTLE_MAKER_LOST") + u"\n" + m_Run.GetReason());
            return;
        }
        const bool isFirst = Get()->isWon == 0;
        Get()->isWon = 1;
        Keep();
        Show(Say("BATTLE_MAKER_WON", {Number(m_Run.GetRounds())}));
        if (isFirst) {
            Show(Say("BATTLE_MAKER_CAN_BE_WON"));
        }
    }

private:
    enum Page { PAGE_LIST, PAGE_BATTLE, PAGE_FOES, PAGE_BADGES, PAGE_ITEMS, PAGE_RULES, PAGE_FIGHT, PAGE_OVER };

    MadeBattle* Get() { return &m_Battles[m_Battle]; }

    void Keep() {
        std::vector<std::string> lines;
        for (const MadeBattle& battle : m_Battles) {
            // The page in the settings has the same list, and knows Paper Cut's codes.
            const std::string code = fights::WriteMadeCode(MakeChallenge(battle), battle.title, battle.isWon != 0);
            lines.push_back(code.empty() ? Write(battle) : code);
        }
        lines.insert(lines.end(), m_Others.begin(), m_Others.end());
        if (!WriteLines(FILE_NAME, lines)) {
            Show(Say("BATTLE_MAKER_NOT_KEPT"));
        }
    }

    /** After a change it has to be won anew. */
    void Change() {
        Get()->isWon = 0;
        Keep();
    }

    void AskList() {
        std::vector<Row> rows;
        for (size_t i = 0; i < m_Battles.size(); i++) {
            const MadeBattle& b = m_Battles[i];
            const Text num = Number(static_cast<int>(i) + 1), foes = GetFoeNames(b);
            const Text rowText = b.title.empty() ? Say("BATTLE_MAKER_ROW", {num, foes}) : Say("BATTLE_MAKER_ROW_NAMED", {num, Plain(b.title), foes});
            rows.push_back({rowText, [this, i] { Open(i); }});
        }
        rows.push_back({Say("BATTLE_MAKER_NEW"), [this] {
                            if (m_Battles.size() >= MOST_BATTLES) {
                                Show(Say("BATTLE_MAKER_ENOUGH"));
                                return;
                            }
                            MadeBattle battle;
                            const std::vector<std::string>& kinds = GetArea(battle.place).kinds;
                            battle.foes = {kinds.empty() ? "クリボー" : kinds.front()};
                            m_Battles.push_back(battle);
                            Keep();
                            Open(m_Battles.size() - 1);
                        }});
        rows.push_back({Say("BATTLE_MAKER_PASTE"), [this] {
                            if (m_Battles.size() >= MOST_BATTLES) {
                                Show(Say("BATTLE_MAKER_ENOUGH"));
                                return;
                            }
                            MadeBattle battle;
                            std::string why;
                            if (!Read(shared::GetClipboard(), &battle, &why)) {
                                Show(why.empty() ? Say("BATTLE_MAKER_PASTE_BAD") : Plain(portTrGame(why.c_str())));
                                return;
                            }
                            battle.isWon = 0;
                            m_Battles.push_back(battle);
                            Keep();
                            Open(m_Battles.size() - 1);
                        }});
        rows.push_back({Say("BATTLE_MAKER_LEAVE"), [this] { m_Page = PAGE_OVER; }});
        Ask(Say("BATTLE_MAKER_PAGE", {Number(static_cast<int>(m_Battles.size())), Number(static_cast<int>(MOST_BATTLES))}), rows,
            std::min(m_Battle, m_Battles.size()));
    }

    void Open(size_t battle) {
        m_Battle = battle;
        m_Cursor = 0;
        m_Page = PAGE_BATTLE;
    }

    void AskBattle() {
        const MadeBattle& b = *Get();
        std::vector<Row> rows;
        const auto add = [this, &rows](const Text& text, const std::function<void()>& choose) {
            rows.push_back({text, [this, choose, row = rows.size()] {
                                m_Cursor = row;
                                choose();
                            }});
        };
        const auto open = [this](Page page) {
            return [this, page] {
                m_ListCursor = 0;
                m_Page = page;
            };
        };
        const auto count = [](size_t number) { return Number(static_cast<int>(number)); };
        add(Say("BATTLE_MAKER_PLAY"), [this] {
            m_Run.Begin(MakeChallenge(*Get()));
            m_Page = PAGE_FIGHT;
        });
        add(Say("BATTLE_MAKER_NAME", {b.title.empty() ? Say("BATTLE_MAKER_UNTITLED") : Plain(b.title)}), [this] {
            std::string title;
            if (AskTitle(&title)) {
                Get()->title = title;
                Keep();
            }
        });
        add(Say("BATTLE_MAKER_PLACE", {GetPlaceName(b.place)}), [this] { AskPlace(); });
        add(Say("BATTLE_MAKER_STAGE"), [this] { AskStage(); });
        add(Say("BATTLE_MAKER_FOES", {count(b.foes.size())}), open(PAGE_FOES));
        add(Say("BATTLE_MAKER_TIER", {Number(b.tier + 1)}), [this] { AskTier(); });
        add(Say("BATTLE_MAKER_PARTNER", {Say("BATTLE_MAKER_PARTNER_" + std::to_string(b.partner))}), [this] { AskPartner(); });
        add(Say("BATTLE_MAKER_BADGES", {count(b.badges.size())}), open(PAGE_BADGES));
        add(Say("BATTLE_MAKER_ITEMS", {count(b.items.size())}), open(PAGE_ITEMS));
        add(Say("BATTLE_MAKER_GOAL"), [this] { AskGoal(); });
        add(Say("BATTLE_MAKER_TURNS", {Number(b.rounds)}), [this] { AskRounds(); });
        add(Say("BATTLE_MAKER_RULES"), open(PAGE_RULES));
        add(Say("BATTLE_MAKER_COPY"), [this] {
            const std::string code = fights::WriteMadeCode(MakeChallenge(*Get()), Get()->title, Get()->isWon != 0);
            const bool ok = shared::SetClipboard(code.empty() ? std::string(CODE_PREFIX) + Write(*Get()) : code);
            Show(Say(ok ? "BATTLE_MAKER_COPIED" : "BATTLE_MAKER_COPY_FAILED"));
        });
        add(Say("BATTLE_MAKER_DELETE"), [this] {
            Ask(Say("BATTLE_MAKER_DELETE_ASK"), {{Say("BATTLE_MAKER_DELETE"),
                                                  [this] {
                                                      m_Battles.erase(m_Battles.begin() + static_cast<std::ptrdiff_t>(m_Battle));
                                                      m_Battle = 0;
                                                      Keep();
                                                      m_Page = PAGE_LIST;
                                                  }},
                                                 {Say("BATTLE_KIT_KEEP"), {}}},
                1);
        });
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_LIST; }});
        const Text heading = b.title.empty() ? GetFoeNames(b) : Plain(b.title) + u"\n" + GetFoeNames(b);
        Ask(heading + u"\n" + GetGoalText(MakeChallenge(b)) + (b.isWon != 0 ? u"\n" + Say("BATTLE_MAKER_IS_WON") : Text()), rows, m_Cursor);
    }

    void AskPlace() {
        std::vector<Row> rows;
        for (const char* place : PLACES) {
            if (GetArea(place).kinds.empty()) {
                continue;
            }
            rows.push_back({GetPlaceName(place), [this, place] {
                                MadeBattle* battle = Get();
                                if (battle->place != place) {
                                    // Its enemies are other ones.
                                    battle->place = place;
                                    battle->stage.clear();
                                    battle->foes = {GetArea(place).kinds.front()};
                                    Change();
                                }
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_WHICH_PLACE"), rows);
    }

    void AskStage() {
        std::vector<Row> rows;
        const Area& area = GetArea(Get()->place);
        size_t now = 0;
        for (size_t i = 0; i < area.stages.size(); i++) {
            now = area.stages[i].name == Get()->stage ? i : now;
            rows.push_back({Say("BATTLE_MAKER_STAGE_ROW", {Number(static_cast<int>(i) + 1)}), [this, name = area.stages[i].name] {
                                Get()->stage = name;
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_WHICH_STAGE"), rows, now);
    }

    void AskFoes() {
        std::vector<Row> rows;
        const std::vector<std::string>& foes = Get()->foes;
        for (size_t i = 0; i < foes.size(); i++) {
            rows.push_back({Say("BATTLE_MAKER_REMOVE", {GetKindName(foes[i])}), [this, i] {
                                if (Get()->foes.size() == 1) {
                                    Show(Say("BATTLE_MAKER_ONE_FOE"));
                                    return;
                                }
                                Get()->foes.erase(Get()->foes.begin() + static_cast<std::ptrdiff_t>(i));
                                Change();
                            }});
        }
        if (foes.size() < MOST_FOES) {
            rows.push_back({Say("BATTLE_MAKER_ADD_FOE"), [this] {
                                std::vector<Row> kinds;
                                for (const std::string& kind : GetArea(Get()->place).kinds) {
                                    kinds.push_back({GetKindName(kind), [this, kind] {
                                                         Get()->foes.push_back(kind);
                                                         Change();
                                                     }});
                                }
                                kinds.push_back({Say("BATTLE_KIT_KEEP"), {}});
                                Ask(Say("BATTLE_MAKER_WHICH_FOE"), kinds);
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_BATTLE; }});
        // The cursor starts on "add".
        Ask(Say("BATTLE_MAKER_WHICH_FOES", {Number(static_cast<int>(MOST_FOES))}), rows, foes.size());
    }

    void AskTier() {
        std::vector<Row> rows;
        for (int tier = 0; tier < TIERS; tier++) {
            rows.push_back({Say("BATTLE_MAKER_TIER_" + std::to_string(tier)), [this, tier] {
                                Get()->tier = tier;
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_WHICH_TIER"), rows, static_cast<size_t>(Get()->tier));
    }

    void AskPartner() {
        std::vector<Row> rows;
        for (int partner = 0; partner < pouch::PARTY_COUNT; partner++) {
            rows.push_back({Say("BATTLE_MAKER_PARTNER_" + std::to_string(partner)), [this, partner] {
                                Get()->partner = partner;
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_WHICH_PARTNER"), rows, static_cast<size_t>(Get()->partner));
    }

    /** What Mario has of these, to take away, and all others to add. The same thing may be there several times. */
    void AskThings(std::vector<std::string>* own, const std::vector<std::string>& all, const char* question) {
        std::vector<Row> rows;
        for (size_t i = 0; i < own->size(); i++) {
            rows.push_back({Say("BATTLE_MAKER_REMOVE", {GetItemName((*own)[i])}), [this, own, i] {
                                own->erase(own->begin() + static_cast<std::ptrdiff_t>(i));
                                Change();
                            }});
        }
        if (own->size() < MOST_THINGS) {
            for (const std::string& thing : all) {
                rows.push_back({GetItemName(thing), [this, own, thing] {
                                    own->push_back(thing);
                                    Change();
                                }});
            }
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_BATTLE; }});
        Ask(Say(question, {Number(static_cast<int>(MOST_THINGS))}), rows, own->size());
    }

    void AskGoal() {
        std::vector<Row> rows;
        for (const Goal goal : GOALS) {
            rows.push_back({Say("BATTLE_MAKER_GOAL_" + std::to_string(goal)), [this, goal] {
                                Get()->goal = goal;
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_WHICH_GOAL"), rows);
    }

    void AskRounds() {
        std::vector<Row> rows;
        for (int rounds = 1; rounds <= MOST_ROUNDS; rounds++) {
            rows.push_back({Number(rounds), [this, rounds] {
                                Get()->rounds = rounds;
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), {}});
        Ask(Say("BATTLE_MAKER_HOW_MANY"), rows, static_cast<size_t>(Get()->rounds) - 1);
    }

    void AskRules() {
        std::vector<Row> rows;
        for (size_t i = 0; i < sizeof(RULES) / sizeof(RULES[0]); i++) {
            const bool isOn = (Get()->rules & RULES[i]) != 0;
            rows.push_back({Say(isOn ? "BATTLE_MAKER_FORBIDDEN" : "BATTLE_MAKER_ALLOWED", {Say(RULE_NAMES[i])}), [this, i] {
                                m_ListCursor = i;
                                Get()->rules ^= RULES[i];
                                Change();
                            }});
        }
        rows.push_back({Say("BATTLE_KIT_KEEP"), [this] { m_Page = PAGE_BATTLE; }});
        Ask(Say("BATTLE_MAKER_WHICH_RULES"), rows, m_ListCursor);
    }

    std::vector<MadeBattle> m_Battles;
    std::vector<std::string> m_Others;
    Page m_Page = PAGE_LIST;
    size_t m_Battle = 0;
    size_t m_Cursor = 0, m_ListCursor = 0;
    ChallengeRun m_Run;
};

const ModeEntry s_Entry("battle_maker", [] { return static_cast<Mode*>(new BattleMaker); });

}  // namespace
}  // namespace pce

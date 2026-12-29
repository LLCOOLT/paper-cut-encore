// Paper Cut's battle grades ("battle_grades"), its battle recap ("battle_recap") and the numbers of a run's battles for its
// results page (extern/paper_cut/include/port/battlex.h, stats.h, results.h). The game keeps most of a battle's numbers
// itself (BattleWork's action record); the hits, guards and Stylish moves are counted here.
#include "fights_recap.h"

#include <stdio.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "fade/fade.h"
#include "fights_rules.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/input.h"
#include "port/battlex.h"
#include "port/pou.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/battle_set_data.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace fights {
namespace {

using wld::btl::BattleWork;
using wld::btl::unit::BTLUNIT;

// ---------------------------------------------------------------------------------------------------------------------
// Counting
// ---------------------------------------------------------------------------------------------------------------------

/** What the battle doesn't count itself, and its own numbers as of the last frame: they are gone when it is over. */
struct Count {
    int dealt = 0, bestHit = 0;
    int guards = 0, superguards = 0, stylish = 0;
    int enemies = 0;  // as it began
    std::set<int> fallen;
    int turns = 0, taken = 0, items = 0, specials = 0, fp = 0;
    int starPoints = 0;
    bool isWon = false;
};
Count s_Count;
bool s_IsBattle = false;
bool s_WasStylish = false;

PortBattleRecap s_Recap;
PortBattleGrade s_Grade;
unsigned s_Serial = 0;
bool s_IsLastWon = false;

void Look() {
    BattleWork* const work = wld::btl::g_BattleWork;
    s_Count.turns = work->m_Turn;
    s_Count.taken = static_cast<int>(work->m_MarioDamageTaken + work->m_PartyDamageTaken);
    s_Count.items = static_cast<int>(work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount +
                                     work->m_PartySpItemUseCount);
    s_Count.specials = static_cast<int>(work->m_MarioSpecialAttacks + work->m_MarioSpecialSupports);
    s_Count.fp = static_cast<int>(work->m_MarioFpSpent + work->m_PartyFpSpent);
    const bool isStylish = work->m_AC != nullptr && work->m_AC->m_AcrobatResult == wld::btl::acrobat::ACROBAT_SUCCESS;
    s_Count.stylish += isStylish && !s_WasStylish ? 1 : 0;
    s_WasStylish = isStylish;
    int enemies = 0;
    for (const BTLUNIT* unit : work->m_Units) {
        if (unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_KindId == wld::btl::UNITKIND_ENEMY &&
            unit->m_MaxHp > 0) {
            enemies++;
            if (unit->m_Hp <= 0) {
                s_Count.fallen.insert(unit->m_Id);
            } else {
                s_Count.fallen.erase(unit->m_Id);  // it got up again
            }
        }
    }
    s_Count.enemies = std::max(s_Count.enemies, enemies);
}

// ---------------------------------------------------------------------------------------------------------------------
// The grades
// ---------------------------------------------------------------------------------------------------------------------

const char GRADES_FILE[] = "paper_cut/battle_grades.txt";  // a line for each: its letter, and how many battles

int* GetGradeCounts() {
    static int s_Counts[PORT_GRADE_COUNT];
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : features::ReadLines(GRADES_FILE)) {
            char letter;
            int count;
            for (int grade = 0; sscanf(line.c_str(), "%c %d", &letter, &count) == 2 && grade < PORT_GRADE_COUNT; grade++) {
                s_Counts[grade] += letter == portBattleGradeLetter(grade)[0] ? count : 0;
            }
        }
    }
    return s_Counts;
}

/** Judges the battle that was won. The numbers are Paper Cut's own (its port/src/common/battlex_pc.c). */
void Judge() {
    PortBattleGrade grade = {};
    grade.stylish = s_Count.stylish;
    grade.superguards = s_Count.superguards;
    grade.damageTaken = s_Count.taken;
    grade.turns = s_Count.turns;
    grade.par = 1 + s_Count.enemies / 2;
    grade.score = 70 + std::min(grade.stylish * 5, 25) + std::min(grade.superguards * 10, 30) - std::min(grade.damageTaken * 3, 60) -
                  std::max(grade.turns - grade.par, 0) * 10 + (grade.damageTaken == 0 ? 10 : 0);
    grade.grade = grade.score >= 100  ? PORT_GRADE_S
                  : grade.score >= 85 ? PORT_GRADE_A
                  : grade.score >= 70 ? PORT_GRADE_B
                  : grade.score >= 50 ? PORT_GRADE_C
                                      : PORT_GRADE_D;
    grade.bonusCoins = grade.grade == PORT_GRADE_S ? 2 + s_Count.enemies : grade.grade == PORT_GRADE_A ? 1 : 0;
    grade.serial = s_Grade.serial + 1;
    s_Grade = grade;
    s_Recap.grade = grade.grade;
    s_Recap.bonusCoins = grade.bonusCoins;
    int* const counts = GetGradeCounts();
    counts[grade.grade]++;
    std::vector<std::string> lines;
    for (int i = 0; i < PORT_GRADE_COUNT; i++) {
        lines.push_back(portBattleGradeLetter(i) + (" " + std::to_string(counts[i])));
    }
    features::WriteLines(GRADES_FILE, lines);
    if (grade.bonusCoins > 0) {
        pouch::PouchData* const pouch = pouch::g_PouchData;
        pouch->coin = static_cast<s16>(std::min<int>(pouch->coin + grade.bonusCoins, pouch::COIN_MAX));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The card
// ---------------------------------------------------------------------------------------------------------------------

const char CARD[] = "battle-recap";
enum { STYLE_GRADE, STYLE_SHORT, STYLE_FULL };

int s_Style = STYLE_GRADE;
int s_FramesLeft = 0;
int s_Age = 0;               // of the card
const int FIELD_FRAMES = 90;   // what the Star Points, longer here than in Paper Cut's game, leave the card for the field
const int SETTLE_FRAMES = 45;  // before the buttons count: what is pressed as the battle ends is not meant for the card

/** A or B in the field puts the card away, and does nothing else until it is let go. */
u32 s_Kept = 0, s_HeldBefore = ~0u;
bool IsCardPutAway() { return s_FramesLeft > 0 && !s_IsBattle && s_Age > SETTLE_FRAMES && features::IsFieldFree() && !features::IsPageOpen(); }
keys::Filter s_Away([] { return s_Kept != 0 || s_FramesLeft > 0; }, [](input::PlayerState& pad) {
    const u32 buttons = static_cast<u32>(pad.buttons), fresh = buttons & ~s_HeldBefore & (input::Button_A | input::Button_B);
    s_HeldBefore = buttons;
    s_Kept &= buttons;
    if (fresh != 0 && IsCardPutAway()) {
        portUiSfx(PORT_UI_SFX_CLOSE);
        s_FramesLeft = 0;
        s_Kept |= fresh;
    }
    pad.buttons &= ~static_cast<decltype(pad.buttons)>(s_Kept);
});

void Text(float x, float y, float scale, unsigned colour, int flags, float width, const std::string& text) {
    portUiPostText(CARD, x, y, scale, colour, flags, width, text.c_str());
}

unsigned GetGradeColour(int grade) {
    static const unsigned s_Colours[PORT_GRADE_COUNT] = {0x808080FFu, 0x309048FFu, 0x3060C8FFu, 0xD83030FFu, 0xF0B010FFu};
    return s_Colours[grade];
}

void PostFull() {
    const bool isGraded = s_Recap.grade >= 0;
    const float left = isGraded ? 96.0f : 22.0f, column = 168.0f, gap = 22.0f, row = 19.0f;
    const float width = left + column * 2.0f + gap + 22.0f, height = 40.0f + row * 5.0f + 6.0f;
    const float x = -width / 2.0f, top = -94.0f;
    const char* const title = portTr("Battle recap");
    portUiPostWindowKind(CARD, PORT_UI_WIN_MENU, x, top, width, height, PORT_UI_WHITE);
    portUiPostTitle(CARD, 0.0f, top + 14.0f, portUiMeasure(title, 0.75f) + 48.0f, title);
    Text(x + left, top - 14.0f, 0.6f, PORT_UI_HEAD, PORT_UI_LEFT, 0.0f, portTrf("%d Star Points", s_Recap.starPoints));
    const struct {
        const char* label;
        int value;
    } cells[] = {
        {"Damage dealt", s_Recap.damageDealt}, {"Damage taken", s_Recap.damageTaken}, {"Best hit", s_Recap.bestHit},
        {"Enemies defeated", s_Recap.enemies}, {"Superguards", s_Recap.superguards},  {"Guards", s_Recap.guards},
        {"Stylish moves", s_Recap.stylish},    {"Turns", s_Recap.turns},              {"FP used", s_Recap.fpUsed},
        {"Items used", s_Recap.itemsUsed},
    };
    for (int i = 0; i < 10; i++) {
        const float cellX = x + left + static_cast<float>(i % 2) * (column + gap), y = top - 40.0f - static_cast<float>(i / 2) * row;
        Text(cellX, y, 0.6f, PORT_UI_HEAD, PORT_UI_LEFT | PORT_UI_SQUEEZE, column - 40.0f, portTr(cells[i].label));
        Text(cellX + column, y, 0.65f, PORT_UI_INK, PORT_UI_RIGHT, 0.0f, std::to_string(cells[i].value));
    }
    if (isGraded) {
        Text(x + 50.0f, top - 32.0f, 2.2f, GetGradeColour(s_Recap.grade), PORT_UI_CENTRE, 0.0f, portBattleGradeLetter(s_Recap.grade));
        Text(x + 50.0f, top - 98.0f, 0.55f, PORT_UI_HEAD, PORT_UI_CENTRE, 0.0f, portTr("Grade"));
        if (s_Recap.bonusCoins > 0) {
            Text(x + 50.0f, top - 114.0f, 0.6f, PORT_UI_INK, PORT_UI_CENTRE, 0.0f, portTrf("+%d coins", s_Recap.bonusCoins));
        }
    }
    if (portPouOffer("battle_popups", x, top, width, height, s_IsBattle ? PORT_POU_NO_BUTTON : PORT_POU_IN_FIELD) != 0) {
        Text(x + width - 20.0f, top - 14.0f, 0.6f, PORT_UI_HEAD, PORT_UI_RIGHT | PORT_UI_SQUEEZE, 150.0f, portPouPrompt());
    }
}

/** One line: the grade and, for the short recap, the main numbers; the grade alone with what it was made of. */
void PostLine() {
    const bool isGraded = s_Recap.grade >= 0;
    std::string line;
    if (s_Style == STYLE_SHORT) {
        line = portTrf("Dealt %d   Taken %d   Best hit %d   Turns %d", s_Recap.damageDealt, s_Recap.damageTaken, s_Recap.bestHit, s_Recap.turns);
        if (s_Recap.superguards > 0) {
            line += portTrf("   Superguards %d", s_Recap.superguards);
        }
    } else {
        line = portTrf("%d Stylish, %d Superguards, %d damage taken, %d turns", s_Recap.stylish, s_Recap.superguards, s_Recap.damageTaken,
                       s_Recap.turns);
    }
    if (isGraded && s_Recap.bonusCoins > 0) {
        line += "   " + std::string(portTrf("+%d coins", s_Recap.bonusCoins));
    }
    const float left = isGraded ? 64.0f : 22.0f;
    const float textWidth = std::min(portUiMeasure(line.c_str(), 0.65f), 468.0f - left - 22.0f);
    const float width = left + textWidth + 22.0f, height = 44.0f;
    const float x = -width / 2.0f, top = -172.0f;
    portUiPostWindowKind(CARD, PORT_UI_WIN_MENU, x, top, width, height, PORT_UI_WHITE);
    Text(x + left, top - 13.0f, 0.65f, PORT_UI_INK, PORT_UI_LEFT | PORT_UI_SQUEEZE, textWidth + 1.0f, line);
    if (isGraded) {
        Text(x + 34.0f, top - 5.0f, 1.3f, GetGradeColour(s_Recap.grade), PORT_UI_CENTRE, 0.0f, portBattleGradeLetter(s_Recap.grade));
    }
    if (portPouOffer("battle_popups", x, top, width, height, s_IsBattle ? PORT_POU_NO_BUTTON : PORT_POU_IN_FIELD) != 0) {
        // (its line is full: the prompt stands over its right end)
        Text(x + width - 8.0f, top + 24.0f * 0.6f + 2.0f, 0.6f, 0xFFFFFFFFu, PORT_UI_RIGHT | PORT_UI_EDGE | PORT_UI_SQUEEZE, 200.0f, portPouPrompt());
    }
}

void ShowCard() {
    static const int* const s_Mode = portSettingsDeclare("battle_recap", 1, 0, 2);
    s_Style = std::clamp(*s_Mode, 0, 2);
    s_Age = 0;
    s_HeldBefore = ~0u;
    // Paper Cut's frames are half as long as this game's.
    s_FramesLeft = s_Style == STYLE_GRADE && s_Recap.grade < 0 ? 0 : (s_Style == STYLE_FULL ? 480 : s_Style == STYLE_SHORT ? 270 : 300) / 2;
}

// ---------------------------------------------------------------------------------------------------------------------

void EndBattle() {
    const int result = pouch::g_PouchData->encount.battleInfo.m_Result;
    if (s_Count.isWon != (result == PORT_RESULTS_WON)) {
        s_IsLastWon = false;
    }
    if (features::IsModeOn()) {
        return;  // (a run tells of its battles itself: runs::TellBattle)
    }
    portRunStatsBattleOver(result, s_Count.dealt, s_Count.taken, s_Count.bestHit, s_Count.turns, s_Count.stylish, s_Count.superguards,
                           s_Count.guards, s_Count.items, s_Count.specials, s_Count.fp, static_cast<int>(s_Count.fallen.size()),
                           s_Count.isWon ? s_Count.starPoints : 0);
}

features::EachFrame s_Frame([] {
    const bool isBattle = hud::IsInBattle() && wld::btl::g_BattleWork != nullptr;
    if (isBattle) {
        if (!s_IsBattle || wld::btl::g_BattleWork->m_Turn < s_Count.turns) {
            s_Count = Count();  // a new one, or the same from its beginning
            s_WasStylish = false;
            s_FramesLeft = 0;
        }
        Look();
    } else if (s_IsBattle && pouch::g_PouchData != nullptr) {
        EndBattle();
    }
    s_IsBattle = isBattle;
    if (s_FramesLeft > 0) {
        // A run goes on to its next fight, and has its own page at its end.
        if (!hud::IsInGame() || features::IsModeOn()) {
            s_FramesLeft = 0;
            return;
        }
        const s32 step = isBattle ? wld::btl::g_BattleWork->m_SeqEnd : 0;
        if (step >= wld::btl::BTLSEQ_END_LEVEL_UP_CURTAIN && step <= wld::btl::BTLSEQ_END_LEVEL_UP_APPLY) {
            return;  // (it would lie over the help that says what each choice raises)
        }
        // Its time runs only while it shows: not in the fade to the field, and not behind a menu.
        if (features::IsPageOpen() || game_ui::IsListOpen() || game_ui::IsSheetOpen() || game_ui::IsStartMenuUp() || !fade::g_Manager->isBright()) {
            return;
        }
        s_FramesLeft = isBattle ? std::max(s_FramesLeft - 1, FIELD_FRAMES) : s_FramesLeft - 1;
        s_Age++;
        s_Style == STYLE_FULL ? PostFull() : PostLine();
    }
});

bool IsOurs(const BTLUNIT* unit) { return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER; }

}  // namespace

void NoteHit(const BTLUNIT* attacker, const BTLUNIT* target, int damage) {
    // (nobody's: the answer of a Superguard, poison)
    const bool isNobodys = attacker == nullptr || attacker->m_Kind == "UNITKIND_NPC_SYSTEM";
    if (damage > 0 && (IsOurs(attacker) || isNobodys) && target != nullptr && target->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER) {
        s_Count.dealt += damage;
        s_Count.bestHit = std::max(s_Count.bestHit, damage);
    }
}

void NoteGuard(bool isSuperguard) { (isSuperguard ? s_Count.superguards : s_Count.guards)++; }

void NoteWon(int starPoints) {
    if (s_Count.isWon || !hud::IsInBattle() || wld::btl::g_BattleWork == nullptr || adventure::IsLesson()) {
        return;
    }
    Look();
    s_Count.isWon = true;
    s_Count.starPoints = std::clamp(starPoints, 0, 100);
    s_Recap = {};
    s_Recap.damageDealt = s_Count.dealt;
    s_Recap.damageTaken = s_Count.taken;
    s_Recap.bestHit = s_Count.bestHit;
    s_Recap.superguards = s_Count.superguards;
    s_Recap.guards = s_Count.guards;
    s_Recap.stylish = s_Count.stylish;
    s_Recap.turns = s_Count.turns;
    s_Recap.fpUsed = s_Count.fp;
    s_Recap.itemsUsed = s_Count.items;
    s_Recap.enemies = static_cast<int>(s_Count.fallen.size());
    s_Recap.starPoints = s_Count.starPoints;
    s_Recap.grade = -1;
    s_Recap.serial = ++s_Serial;
    s_IsLastWon = true;
    const int* const isGraded = portSettingsFind("battle_grades");
    if (isGraded != nullptr && *isGraded != 0 && !features::IsModeOn()) {
        Judge();
    }
    ShowCard();
}

const PortBattleRecap* GetWonRecap() { return s_IsLastWon ? &s_Recap : nullptr; }

}  // namespace fights
}  // namespace pce

using namespace pce::fights;

extern "C" {

unsigned portBattleRecapLast(PortBattleRecap* out) {
    if (out != nullptr) {
        *out = s_Recap;
    }
    return s_Recap.serial;
}

unsigned portBattleGradeLast(PortBattleGrade* out) {
    if (out != nullptr) {
        *out = s_Grade;
    }
    return s_Grade.serial;
}

int portBattleGradeCount(int grade) { return grade >= 0 && grade < PORT_GRADE_COUNT ? GetGradeCounts()[grade] : 0; }

const char* portBattleGradeLetter(int grade) {
    static const char* const s_Letters[PORT_GRADE_COUNT] = {"D", "C", "B", "A", "S"};
    return grade >= 0 && grade < PORT_GRADE_COUNT ? s_Letters[grade] : "?";
}

void portBattlexStyleCounts(int* stylish, int* superguards, int* guards) {
    if (stylish != nullptr) {
        *stylish = s_Count.stylish;
    }
    if (superguards != nullptr) {
        *superguards = s_Count.superguards;
    }
    if (guards != nullptr) {
        *guards = s_Count.guards;
    }
}

}  // extern "C"

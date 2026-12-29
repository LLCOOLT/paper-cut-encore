// Battle grades and the battle recap: what happened in a battle is counted, and shown once it is won.

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "encore/features.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace pce;
using namespace wld::btl;

enum Recap { RECAP_OFF, RECAP_SHORT, RECAP_FULL };

struct Counts {
    s32 dealt, taken, best;
    s32 guards, superguards, stylish;
    s32 enemies;
};
Counts s_Counts;
/** The enemies in the battle's places in the last frame. */
unit::BTLUNIT* s_Enemies[UNIT_MAX];
bool s_WasInBattle = false;
bool s_IsJudged = false;

/** The card. */
bool s_IsOpen = false;
bool s_IsFull = false;
s32 s_Frames = 0;
std::u16string s_Grade, s_Line;
std::vector<std::pair<std::u16string, std::u16string>> s_Rows;

// The first frames of a card take no button: the player may still press them for the last blow.
const s32 DEAF_FRAMES = 30;
const s32 SHORT_FRAMES = 300;

bool IsCounting() { return pce_GetOption("battle_notes.grades") != 0 || pce_GetOption("battle_notes.recap") != RECAP_OFF; }

/** Enemies that come in later, called by others, count too. */
void CountEnemies() {
    for (s32 i = 0; i < UNIT_MAX; i++) {
        unit::BTLUNIT* unit = g_BattleWork->m_Units[i];
        if (unit != nullptr && (unit->m_DataKindId != UNITKIND_ENEMY || unit->m_Belong != unit::BTL_BELONG_MONSTER)) {
            unit = nullptr;
        }
        if (unit != nullptr && s_Enemies[i] == nullptr) {
            s_Counts.enemies++;
        }
        s_Enemies[i] = unit;
    }
}

/** A letter for the battle, D to S, and the coins it pays. */
const char16_t* Judge(s32* coins) {
    const Counts& c = s_Counts;
    const s32 turns = static_cast<s32>(g_BattleWork->m_TurnCount);
    const s32 fair = 1 + c.enemies / 2;
    s32 score = 70 + std::min(c.stylish * 5, 25) + std::min(c.superguards * 10, 30) - std::min(c.taken * 3, 60) -
                std::max(0, turns - fair) * 10;
    if (c.taken == 0) {
        score += 10;
    }
    *coins = score >= 100 ? 2 + c.enemies : score >= 85 ? 1 : 0;
    return score >= 100 ? u"S" : score >= 85 ? u"A" : score >= 70 ? u"B" : score >= 50 ? u"C" : u"D";
}

void AddRow(const char* label, s32 number) { s_Rows.emplace_back(hud::GetText(label), hud::ToText(number)); }

void OpenCard() {
    const BattleWork& work = *g_BattleWork;
    const s32 turns = static_cast<s32>(work.m_TurnCount);
    const s32 recap = pce_GetOption("battle_notes.recap");
    s_Grade.clear();
    s_Line.clear();
    s_Rows.clear();
    if (pce_GetOption("battle_notes.grades") != 0) {
        s32 coins = 0;
        const char16_t* letter = Judge(&coins);
        pouch::PouchData* pouch = pouch::g_PouchData;
        const s32 room = std::max(0, pouch::COIN_MAX - static_cast<s32>(pouch->coin));
        coins = std::min(coins, room);
        pouch->coin += coins;
        s_Grade = hud::GetText(coins == 0   ? "BATTLE_NOTES_GRADE"
                               : coins == 1 ? "BATTLE_NOTES_GRADE_COIN"
                                            : "BATTLE_NOTES_GRADE_COINS",
                               {letter, hud::ToText(coins)});
    }
    if (recap == RECAP_SHORT) {
        s_Line = hud::GetText(s_Counts.superguards != 0 ? "BATTLE_NOTES_LINE_SUPERGUARDS" : "BATTLE_NOTES_LINE",
                              {hud::ToText(s_Counts.dealt), hud::ToText(s_Counts.taken), hud::ToText(s_Counts.best),
                               hud::ToText(turns), hud::ToText(s_Counts.superguards)});
    } else if (recap == RECAP_FULL) {
        AddRow("BATTLE_NOTES_DEALT", s_Counts.dealt);
        AddRow("BATTLE_NOTES_TAKEN", s_Counts.taken);
        AddRow("BATTLE_NOTES_BEST", s_Counts.best);
        AddRow("BATTLE_NOTES_ENEMIES", s_Counts.enemies);
        AddRow("BATTLE_NOTES_SUPERGUARDS", s_Counts.superguards);
        AddRow("BATTLE_NOTES_GUARDS", s_Counts.guards);
        AddRow("BATTLE_NOTES_STYLISH", s_Counts.stylish);
        AddRow("BATTLE_NOTES_TURNS", turns);
        AddRow("BATTLE_NOTES_FP", static_cast<s32>(work.m_MarioFpSpent + work.m_PartyFpSpent));
        AddRow("BATTLE_NOTES_ITEMS", static_cast<s32>(work.m_MarioAtItemUseCount + work.m_MarioSpItemUseCount +
                                                      work.m_PartyAtItemUseCount + work.m_PartySpItemUseCount));
        AddRow("BATTLE_NOTES_STAR_POINTS", work.m_StoredExp);
    }
    s_IsFull = recap == RECAP_FULL;
    s_IsOpen = !s_Grade.empty() || !s_Line.empty() || !s_Rows.empty();
    s_Frames = 0;
}

void UpdateCard() {
    if (!s_IsOpen) {
        return;
    }
    s_Frames++;
    const bool isPressed = s_Frames > DEAF_FRAMES && (hid::g_Manager->m_PadTrigger & (hid::PAD_A | hid::PAD_B)) != 0;
    if (isPressed || !hud::IsInGame() || (!s_IsFull && s_Frames > SHORT_FRAMES)) {
        s_IsOpen = false;
    }
}

hud::Updater s_Updater([] {
    const bool isInBattle = hud::IsInBattle();
    if (isInBattle && !s_WasInBattle) {
        s_Counts = Counts();
        memset(s_Enemies, 0, sizeof(s_Enemies));
        s_IsJudged = false;
        s_IsOpen = false;
    }
    s_WasInBattle = isInBattle;
    if (isInBattle && !s_IsJudged) {
        CountEnemies();
        if (g_BattleWork->m_FieldBattleInfo != nullptr && g_BattleWork->m_FieldBattleInfo->m_Result == BATTLERESULT_WIN &&
            g_BattleWork->m_SeqEnd >= BTLSEQ_END_POINTS_INIT) {
            s_IsJudged = true;
            if (IsCounting()) {
                OpenCard();
            }
        }
    }
    UpdateCard();
});

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (!s_IsOpen) {
        return;
    }
    if (!s_IsFull) {
        // The grade first, the line under it.
        f32 top = 150.0f;
        for (const std::u16string* text : {&s_Grade, &s_Line}) {
            if (!text->empty()) {
                top = canvas.plate(hud::WIDTH / 2, top, *text, {.size = 38, .align = hud::ALIGN_CENTER}).bottom + 10.0f;
            }
        }
        return;
    }
    const f32 width = 560.0f, line = 44.0f, left = (hud::WIDTH - width) / 2, top = 150.0f, margin = 36.0f;
    const f32 height = margin * 2 + line * (s_Rows.size() + 1) + 16.0f;
    canvas.box(left, top, width, height, 24.0f, hud::PAPER, hud::INK);
    f32 y = top + margin;
    canvas.text(hud::WIDTH / 2, y, s_Grade.empty() ? hud::GetText("BATTLE_NOTES_HEAD") : s_Grade,
                {.size = 38, .color = hud::INK, .align = hud::ALIGN_CENTER});
    y += line + 16.0f;
    for (const auto& [name, number] : s_Rows) {
        canvas.text(left + margin, y, name, {.size = 32, .color = hud::INK});
        canvas.text(left + width - margin, y, number, {.size = 32, .color = hud::INK, .align = hud::ALIGN_RIGHT});
        y += line;
    }
});

}  // namespace

/** `target` loses `damage` HP. */
void pce_CountBattleHit(unit::BTLUNIT* target, s32 damage) {
    if (target == nullptr || damage <= 0) {
        return;
    }
    if (target->m_Belong == unit::BTL_BELONG_MONSTER) {
        s_Counts.dealt += damage;
        s_Counts.best = std::max(s_Counts.best, damage);
    } else if (target->m_Belong == unit::BTL_BELONG_PLAYER) {
        s_Counts.taken += damage;
    }
}

/** The game shows its word for a guard, a Superguard or a Stylish move. */
void pce_CountBattleWord(s32 kind) {
    switch (kind) {
    case BTL_PRIZELV_GUARD:
        s_Counts.guards++;
        break;
    case BTL_PRIZELV_COUNTER:
        s_Counts.superguards++;
        break;
    case BTL_PRIZELV_ACROBAT:
        s_Counts.stylish++;
        break;
    }
}

// The remixed bosses' phases (runs_boss_phases.h). The numbers are the GameCube version's, those of the bosses' own scripts,
// too: this game's scripts keep the same things in the same places.
#include "runs_boss_phases.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>

#include "battle_kit/battle_kit.h"
#include "encore/adventure.h"
#include "hud/hud.h"
#include "own_foes.h"
#include "port/boss_rush2.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/stage.h"
#include "wld/btl/stage/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"

namespace pce {
namespace runs {
namespace {

using namespace wld::btl;
using wld::btl::unit::BTLUNIT;

const BossPhase::Status NONE = {0, -1, 0, 0};
const BossPhase::Hit NO_HIT = {-1, 0, 0, 0};
const BossPhase::Steer NO_STEER = {0, -1, 0};
const int ALL = -1;
const char BLADES[] = "UNITKIND_ENEMY_CORTEZ_";

enum Boss { BOSS_MAGNUS = 5, BOSS_DOOPLISS = 7, BOSS_CORTEZ = 8, BOSS_SMORG = 10, BOSS_MAGNUS_2 = 11, BOSS_GLOOMTAIL = 12, BOSS_FALSE_MARIO = 16 };

bool s_IsRowdy = false;  // the crowd throws much more, to the end of this battle
hud::Updater s_Updater([] { s_IsRowdy = s_IsRowdy && hud::IsInBattle(); });

int GetWord(const BTLUNIT* unit, int number) {
    const wld::btl::unit::UnitWork& word = unit->m_UnitWork[number];
    return word.m_Type == wld::btl::unit::UNITWORK_INT ? static_cast<int>(word.m_Value.i) : 0;
}

void SetWord(BTLUNIT* unit, int number, int value) {
    if (unit->m_UnitWork[number].m_Type == wld::btl::unit::UNITWORK_INT) {
        fprintf(stderr, "[remix] %s: %d was %d, is %d\n", unit->m_Kind.c_str(), number, GetWord(unit, number), value);
        unit->m_UnitWork[number] = wld::btl::unit::UnitWork(static_cast<s32>(value));
    }
}

/** A few may be steered only in some of their states. */
bool IsSteeredNow(const BossPhases& fight, const BossPhase::Steer& steer, const BTLUNIT* unit);

}  // namespace

const BossPhases BOSS_PHASES[REMIXED_BOSSES] = {
    {{"第三勢力幹部１"}, 0,
     {{{{0, STATUS_CHARGE, 1, 2}, NONE}, {}, 0, NO_HIT, false, false, false, true, NO_STEER},
      {{{0, STATUS_QUICK, 2, 1}, NONE}, {}, 0, {STATUS_GURUGURU, 30, 2, 0}, false, false, false, false, NO_STEER}}},
    {{"ゲッソー"}, 0,
     {{{NONE, NONE}, {}, 0, {STATUS_GURUGURU, 40, 2, 0}, false, false, false, false, {0, 3, 1}},
      {{{0, STATUS_REGENERATION_HP, 3, 1}, NONE}, {"ハンマーブロス"}, 1, NO_HIT, false, false, false, false, {0, 3, 1}}}},
    {{"ゴールドチョロボン"}, 0,
     {{{{0, STATUS_CHARGE, 1, 1}, NONE}, {"チョロボン"}, 2, NO_HIT, false, false, false, false, NO_STEER},
      {{{0, STATUS_DODGE, 2, 0}, {0, STATUS_REGENERATION_HP, 3, 1}}, {}, 0, NO_HIT, false, false, false, false, NO_STEER}}},
    {{"ゴンババ"}, 10,
     {{{NONE, NONE}, {}, 0, {STATUS_POISON, 50, 3, 1}, false, false, false, false, {0, 5, 0}},
      {{{0, STATUS_TUYOTUYO, 2, 1}, NONE}, {"赤ホネノコ", "ホネノコ"}, 1, NO_HIT, false, true, false, false, NO_STEER}}},
    {{"マジョリン", "マリリン", "ボスビビアン"}, 0,
     {{{NONE, NONE}, {}, 0, {STATUS_FREEZE, 25, 1, 0}, false, false, false, false, {ALL, 7, 1}},
      {{{1, STATUS_CHARGE, 1, 2}, NONE}, {"モノクロクロクモーン"}, 1, NO_HIT, false, false, false, false, NO_STEER}}},
    {{"マグナムバッテンダー"}, 0,
     {{{{0, STATUS_BIRIBIRI, 2, 0}, NONE}, {}, 0, NO_HIT, false, false, false, false, NO_STEER},
      {{NONE, NONE}, {"軍団ザコ"}, 1, {STATUS_SOFT, 40, 2, 1}, false, true, false, false, NO_STEER}}},
    {{"マッチョガンス"}, 0,
     {{{{0, STATUS_CHARGE, 1, 3}, NONE}, {}, 0, NO_HIT, false, false, true, false, {0, 1, 2}},
      {{{0, STATUS_CHARGE, 1, 3}, {0, STATUS_TUYOTUYO, 2, 1}}, {}, 0, NO_HIT, false, false, false, true, NO_STEER}}},
    {{"ランペル"}, 0,
     {{{NONE, NONE}, {"テレサ"}, 1, NO_HIT, false, false, false, false, {0, 1, 999}},
      {{{0, STATUS_DODGE, 2, 0}, NONE}, {}, 0, {STATUS_CONFUSION, 40, 2, 0}, false, true, false, false, NO_STEER}}},
    {{"コルテス"}, 40,
     {{{NONE, NONE}, {"エルモス"}, 1, NO_HIT, false, false, false, false, NO_STEER},
      {{{0, STATUS_TUYOTUYO, 2, 1}, NONE}, {}, 0, {STATUS_POISON, 40, 3, 1}, false, false, false, true, NO_STEER}}},
    {{"第三勢力幹部３"}, 30,
     {{{{0, STATUS_CHARGE, 1, 3}, NONE}, {"ポイズンパックン"}, 1, NO_HIT, false, false, false, false, NO_STEER},
      {{{0, STATUS_QUICK, 2, 1}, NONE}, {}, 0, NO_HIT, false, true, false, false, NO_STEER}}},
    {{"モアモア"}, 0,
     {{{NONE, NONE}, {}, 0, {STATUS_GURUGURU, 40, 2, 0}, false, false, false, false, NO_STEER},
      {{{0, STATUS_REGENERATION_HP, 3, 3}, NONE}, {}, 0, NO_HIT, false, false, false, false, {0, 2, 1}}}},
    {{"マグナムバッテンダーmkII"}, 0,
     {{{NONE, NONE}, {"軍団ザコエリート"}, 1, NO_HIT, false, false, false, false, {0, 7, 0}},
      {{{0, STATUS_BIRIBIRI, 2, 0}, NONE}, {"軍団ザコ魔法使い"}, 1, NO_HIT, true, false, false, false, NO_STEER}}},
    {{"ブンババ"}, 0,
     {{{NONE, NONE}, {}, 0, {STATUS_FIRE, 40, 2, 0}, false, false, false, false, {0, 0, 4}},
      {{NONE, NONE}, {"カロン", "ワンワン"}, 1, NO_HIT, false, true, false, false, NO_STEER}}},
    {{"バッテンリーダー"}, 0,
     {{{NONE, NONE}, {"スーパーマホーン"}, 1, NO_HIT, false, false, false, false, {0, 2, 0}},
      {{{0, STATUS_QUICK, 2, 1}, NONE}, {}, 0, {STATUS_FIRE, 30, 2, 0}, false, false, false, false, NO_STEER}}},
    {{"クッパ", "カメックオババ"}, 0,
     {{{{0, STATUS_BIG, 2, 2}, NONE}, {}, 0, NO_HIT, false, false, false, false, {0, 4, 0}},
      {{{1, STATUS_CHARGE, 1, 2}, NONE}, {"カロン"}, 1, NO_HIT, false, false, false, true, NO_STEER}}},
    // The second battle begins with the possessed princess, who brings the queen.
    {{"影の女王"}, 0,
     {{{NONE, NONE}, {"ファントム"}, 1, NO_HIT, false, false, false, false, {0, 0, 1}},
      {{{0, STATUS_REGENERATION_HP, 3, 3}, NONE}, {}, 0, {STATUS_CONFUSION, 40, 2, 0}, false, false, false, false, NO_STEER}}},
    // Behind those of the rush: Doopliss in Mario's looks, as he fights in the story after the steeple.
    {{"ニセマリオ"}, 0,
     {{{NONE, NONE}, {"テレサ"}, 1, NO_HIT, false, false, false, false, NO_STEER},
      {{{0, STATUS_DODGE, 2, 0}, NONE}, {}, 0, {STATUS_CONFUSION, 40, 2, 0}, false, true, false, false, NO_STEER}}},
};

namespace {

// What Goombella says of them, in the order of the fights.
const paper_cut::OwnFoe REMIXED[] = {
    {"Lord Crump", "br2 Lord Crump gor",
     "Lord Crump, back for more. He's been training, if you can believe it!<p>Hurt him and he charges up, then "
     "he gets fast. The crowd may throw things at you too, so keep an eye on them.<k>"},
    {"Blooper", "br2 Blooper tik",
     "It's Blooper, remixed! Its ink can make you dizzy, and it doesn't stay down for long.<p>Later a Hammer Bro "
     "comes to help it. Take out the tentacles, then hit the body hard!<k>"},
    {"Gold Fuzzy", "br2 Gold Fuzzy hei",
     "The Gold Fuzzy again, and this time it brings friends from the start of its tantrum.<p>Then it gets "
     "slippery and heals itself. Don't let it drag on!<k>"},
    {"Hooktail", "br2 Hooktail gon",
     "That's Hooktail, remixed! Hurt her enough and she breathes poison like her brother Gloomtail.<p>Later the "
     "castle's Bones come to help her, and the stage starts falling apart. Keep your HP up!<k>"},
    {"the Shadow Sirens", "br2 the Shadow Sirens win",
     "The Shadow Sirens, remixed. They get angry much sooner: Marilyn's lightning and Vivian's fire come early, "
     "and their hits can freeze you.<p>Then a Dark Puff joins them. Beldam first, if you can!<k>"},
    {"Magnus von Grapple", "br2 Magnus von Grapple mri",
     "Magnus von Grapple, remixed! His body gets electrified, so don't touch him without protection.<p>His "
     "fists come back quicker, an X-Naut helps him, and his punches soften you up.<k>"},
    {"Macho Grubba", "br2 Macho Grubba tou",
     "Macho Grubba, remixed. He stacks charge on charge, so one hit from him can hurt a lot!<p>The Pit's jets "
     "fire and fog, and the crowd joins in. Guard his big hits, and hit him while he poses.<k>"},
    {"Doopliss", "br2 Doopliss jin",
     "Doopliss, remixed! He copies Mario much sooner, and a Boo comes to play.<p>Later his tricks can confuse "
     "you, and he gets hard to hit. Stay sharp!<k>"},
    {"Cortez", "br2 Cortez muj",
     "Cortez, remixed. An Ember joins his crew and his bone rain comes sooner.<p>Then his blades poison and "
     "come back faster. Break them, then go for him!<k>"},
    {"Lord Crump", "br2 Lord Crump muj",
     "Lord Crump again, remixed. He charges up, and a Putrid Piranha sprouts beside him.<p>Then he gets fast "
     "and the stage starts falling. Watch out for poison!<k>"},
    {"Smorg", "br2 Smorg rsh",
     "Smorg, remixed! Its tentacles grow back really fast, and the miasma makes you dizzy.<p>Later it heals "
     "itself and brings out the claw. Hit hard while its tentacles are down!<k>"},
    {"Magnus von Grapple 2.0", "br2 Magnus von Grapple 2.0 aji",
     "Magnus 2.0, remixed. He gets to throw the audience again, and X-Nauts come to help.<p>Later he's "
     "electrified and his attacks pierce defense. Superguard what you can!<k>"},
    {"Gloomtail", "br2 Gloomtail las",
     "Gloomtail, remixed! She charges her Megabreath early, and her breath burns like Hooktail's.<p>Later Dry "
     "Bones and a Chain Chomp join her. Guard the Megabreath, or eat a mushroom first!<k>"},
    {"Sir Grodus", "br2 Sir Grodus las",
     "Sir Grodus, remixed. A Dark Wizzerd comes to his aid, and his spells stop fizzling.<p>Then he casts two "
     "spells a turn. Clear his Grodus Xs fast!<k>"},
    {"Bowser and Kammy", "br2 Bowser and Kammy las",
     "Bowser and Kammy, remixed! Kammy's magic makes Bowser huge, and his fire comes sooner.<p>Later a Dry "
     "Bones joins them and the crowd gets rowdy. Take Kammy down first!<k>"},
    {"the Shadow Queen", "br2 the Shadow Queen las",
     "The Shadow Queen, remixed. She charges her dark wave early, and a Phantom Ember joins her.<p>Later she "
     "heals herself and her magic confuses. Keep everyone's HP up!<k>"},
};

bool IsFightsKind(const BossPhases& fight, const BTLUNIT* unit) {
    return std::any_of(std::begin(fight.kinds), std::end(fight.kinds),
                       [&](const char* kind) { return kind != nullptr && kit::IsOfKind(unit, kind); });
}

const BossPhases* s_Fight = nullptr;  // the remixed fight that is on
paper_cut::OwnFoes s_Foes(REMIXED, static_cast<int>(std::size(REMIXED)), [](const BTLUNIT* unit) -> const paper_cut::OwnFoe* {
    if (s_Fight == nullptr || !IsFightsKind(*s_Fight, unit)) {
        return nullptr;
    }
    const int boss = static_cast<int>(s_Fight - BOSS_PHASES);
    return &REMIXED[boss == BOSS_FALSE_MARIO ? static_cast<int>(BOSS_DOOPLISS) : boss];
});

}  // namespace

void SetFight(const BossPhases* fight, int tier) {
    s_Fight = fight;
    if (fight == nullptr || tier < 3 || g_BattleWork == nullptr) {
        return;
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {  // (at the highest tier they are reddish)
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || !IsFightsKind(*fight, unit)) {
            continue;
        }
        for (wld::btl::unit::UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
            part->m_BaseRed = 255;
            part->m_BaseGreen = part->m_BaseBlue = 192;
        }
    }
}

namespace {

bool IsSteeredNow(const BossPhases& fight, const BossPhase::Steer& steer, const BTLUNIT* unit) {
    switch (static_cast<int>(&fight - BOSS_PHASES)) {
    case BOSS_DOOPLISS: return GetWord(unit, 0) != 2;  // (not once he is Mario)
    case BOSS_GLOOMTAIL: return steer.value != 4 || GetWord(unit, 0) < 4 || GetWord(unit, 0) == 7;
    case BOSS_SMORG: return GetWord(unit, 2) == 0;  // (the claw not chosen already)
    default: return true;
    }
}

}  // namespace

BossPhase::Status GetStatusAt(const BossPhase::Status& status, int tier) {
    BossPhase::Status given = status;
    if (status.type == STATUS_CHARGE || status.type == STATUS_TUYOTUYO || status.type == STATUS_HARD || status.type == STATUS_REGENERATION_HP) {
        given.power += tier - 1;
    }
    given.turns += tier == 3 ? 1 : 0;
    return given;
}

int GetHitChanceAt(const BossPhase::Hit& hit, int tier) { return std::min(90, hit.chance + 10 * (tier - 1)); }

const char* GetPhaseLine(const BossPhases& fight, int phase) {
    const int boss = static_cast<int>(&fight - BOSS_PHASES);
    return portBossRush2PhaseLine(boss == BOSS_FALSE_MARIO ? BOSS_DOOPLISS : boss, phase + 1);
}

void Steer(const BossPhases& fight, int phase, const std::vector<BTLUNIT*>& bosses) {
    const BossPhase::Steer& steer = fight.phases[phase - 1].steer;
    for (size_t i = 0; i < bosses.size(); i++) {
        BTLUNIT* const unit = bosses[i];
        if (unit == nullptr || unit->m_Hp <= 0) {
            continue;
        }
        if (steer.word >= 0 && (steer.who == ALL || steer.who == static_cast<int>(i)) && IsSteeredNow(fight, steer, unit)) {
            SetWord(unit, steer.word, steer.value);
        }
        // Cortez' rain of bones is charged; only his second form has it, and its stance is one of these.
        const int stance = GetWord(unit, 5);
        if (&fight == &BOSS_PHASES[BOSS_CORTEZ] && phase == 1 && stance >= 1 && stance <= 3) {
            SetWord(unit, 10, 1);
        }
    }
}

void KeepSteered(const BossPhases& fight, int phase, const std::vector<BTLUNIT*>& bosses) {
    const int boss = static_cast<int>(&fight - BOSS_PHASES);
    if (phase >= 1 && (boss == BOSS_MAGNUS || boss == BOSS_SMORG || boss == BOSS_MAGNUS_2)) {
        for (BTLUNIT* unit : bosses) {  // (fists and tentacles are back in one turn)
            if (unit != nullptr && unit->m_Hp > 0 && GetWord(unit, 1) > 1) {
                SetWord(unit, 1, 1);
            }
        }
    }
    if (phase >= 2 && boss == BOSS_CORTEZ && g_BattleWork != nullptr) {
        for (BTLUNIT* unit : g_BattleWork->m_Units) {  // (and each broken blade)
            if (unit != nullptr && unit->m_Kind.compare(0, strlen(BLADES), BLADES) == 0 && GetWord(unit, 1) > 1) {
                SetWord(unit, 1, 1);
            }
        }
    }
}

void StartHazards(const BossPhase& phase, int tier) {
    s_IsRowdy = s_IsRowdy || phase.isRowdy || tier == 3;
    if (g_BattleWork == nullptr || g_BattleWork->m_StageWork == nullptr || pouch::g_PouchData == nullptr || pouch::g_PouchData->batStageSet <= 0) {
        return;
    }
    StageWork* work = g_BattleWork->m_StageWork;
    if (phase.isFalling) {
        work->m_Flags &= ~STAGE_FLAG_FRAME_FALLEN;
        work->objectFallCheck();
    }
    if (phase.hasJets) {
        work->m_NozzleBonusRate = 100;
        work->nozzleWorkCheck(false, static_cast<u32>(stage::NOZZLE_TARGET_PE));
    }
}

}  // namespace runs
}  // namespace pce

bool pce_IsCrowdRowdy() { return pce::runs::s_IsRowdy; }

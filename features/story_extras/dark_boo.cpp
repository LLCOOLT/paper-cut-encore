// The Atomic Dark Boo: a stronger Atomic Boo in the hall of Creepy Steeple, after the story. The battle is the game's own
// against the Atomic Boo, with other numbers.
#include "encore/dark_boo.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "mode_kit/kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "pages/pages.h"
#include "paper_cut/own_foes.h"
#include "people.h"
#include "port/dark_boo.h"
#include "port/discover.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/manager.h"

namespace pce {
namespace {

using pages::GetText;
using wld::btl::unit::BTLUNIT;

const char HALL[] = "jin_00";
const char BATTLE[] = "jin_00_atmic_teresa";
const char FIRST_BEATEN[] = "GSWF_JIN_00_1000TERESA_END";
const char BEATEN[] = "GSWF_PCE_DARK_BOO";  // ours, in the save
const char REWARD[] = "ITEM_BADGE_KEKKOU_LUCKY";  // Lucky Day
const s32 HP = 80;
const s32 DEFENCE = 2;
const s32 MORE_ATTACK = 3;
const u8 BOSS_RED = 135;
const u8 BOSS_GREEN = 75;
const u8 BOSS_BLUE = 215;
const u8 LITTLE_RED = 155;
const u8 LITTLE_GREEN = 95;
const u8 LITTLE_BLUE = 225;

bool s_IsFight = false;
bool s_NameApplied = false;
std::map<std::string, std::u16string> s_SavedTexts;

/** Whether the unit is the big one. */
bool IsBoss(const BTLUNIT* unit) { return unit != nullptr && unit->m_Kind == "UNITKIND_ENEMY_ATMIC_TERESA"; }

/** Whether the unit is a little Boo fighting alongside it. */
bool IsLittleBoo(const BTLUNIT* unit) { return unit != nullptr && unit->m_Kind == "UNITKIND_ENEMY_TERESA"; }

const paper_cut::OwnFoe LOG_ENTRY = {
    "dark atomic boo", "Atomic Dark Boo",
    "That's an Atomic Dark Boo. It's a giant Boo made of nothing but Dark Boos, the kind that haunt the Pit's deep "
    "floors!<p>Max HP is 80, Attack is 7, and Defense is 2.<p>It fights just like the Atomic Boo did, but every "
    "hit packs a lot more punch. And those little Boos still go right through your Defense.<p>It can stop you or "
    "confuse you, so keep a cure handy... and hit it with everything we've got!<k>",
    nullptr};
paper_cut::OwnFoes s_LogEntry(&LOG_ENTRY, 1, [](const BTLUNIT* unit) -> const paper_cut::OwnFoe* {
    return s_IsFight && IsBoss(unit) ? &LOG_ENTRY : nullptr;
});

bool OverrideLabel(const char* label, const std::u16string& text) {
    if (label == nullptr || label[0] == '\0' || text.empty() || msg::g_Manager == nullptr) {
        return false;
    }
    if (s_SavedTexts.count(label) != 0) {
        return true;
    }
    const u16* raw = msg::g_Manager->getText(label);
    const s32 size = msg::g_Manager->getTextSize(label);
    if (raw == nullptr || size <= 0) {
        return false;
    }
    std::u16string original(msg::AsChar16(raw), static_cast<size_t>(size) / sizeof(u16));
    while (!original.empty() && original.back() == u'\0') {
        original.pop_back();
    }
    if (original.empty() || original == u" ") {
        return false;
    }
    s_SavedTexts.emplace(label, std::move(original));
    features::SetText(label, text);
    return true;
}

void ApplyBattleTexts() {
    if (s_NameApplied) {
        return;
    }
    const ui::hud::MonosiriData* data = ui::hud::GetMonosiriData("UNITKIND_ENEMY_ATMIC_TERESA");
    if (data == nullptr || msg::g_Manager == nullptr) {
        return;
    }
    if (!s_NameApplied) {
        s_NameApplied = OverrideLabel(data->name, GetText("STORY_EXTRAS_BOO_NAME"));
    }
}

void RestoreBattleTexts() {
    for (const auto& entry : s_SavedTexts) {
        features::SetText(entry.first, entry.second);
    }
    s_SavedTexts.clear();
    s_NameApplied = false;
}

bool IsStoryDone() { return people::IsStoryAt("STG8_END") && pouch::g_Switch->getGswf(FIRST_BEATEN); }
bool IsWanted() { return pce_GetOption("story_extras.dark_boo") != 0 && IsStoryDone(); }

/** Paper Cut's own words, in the language of the game. */
std::u16string Say(const char* english) { return modes::MakePages(portTr(english)); }

void EndBattle(bool isWon) {
    RestoreBattleTexts();
    s_IsFight = false;
    if (!isWon) {
        pages::OpenText(Say("Heh heh heh! The dark always wins. Come back when you're braver, Mario.<k>"));
        return;
    }
    people::Dismiss();
    if (pouch::g_Switch->getGswf(BEATEN)) {
        pages::OpenText(Say("Gah! Fine, fine! We'll pull ourselves together... eventually.<k>"));
    } else {
        pouch::g_Switch->setGswf(BEATEN, true);
        people::HandOver(REWARD);
        pages::OpenText(Say("Nooo! Scattered... again...<p>Hmph. Take it, then. It fell out of one of us when you hit so hard.<k>"));
    }
}

void Talk() {
    pages::Page page;
    page.text = [] {
        return Say(pouch::g_Switch->getGswf(BEATEN)
                       ? "Back for more? We Dark Boos never stay scattered for long. Heh heh heh...<o>"
                       : "Heh heh heh... So YOU'RE the one who scattered the Atomic Boo.<p>Down in the Pit, we Dark Boos gather too. "
                         "And we don't scatter so easily.<p>Want to see what WE can make?<o>");
    };
    page.rows = [] {
        return std::vector<pages::Row>{{GetText("STORY_EXTRAS_BOO_FIGHT"), [] {
                                            pages::CloseAll();
                                            RestoreBattleTexts();
                                            s_IsFight = true;
                                            people::Fight(BATTLE, EndBattle);
                                            portDiscoverUsed("pg_dark_boo");
                                        }}};
    };
    page.noLabel = "STORY_EXTRAS_STUDY_NO";
    page.no = [] { pages::OpenText(Say("Heh... Run along, then. We'll be right here. We're ALWAYS right here.<k>")); };
    pages::Open(page);
}

// The Atomic Boo itself, dark, in the middle of the hall where it came together, as in Paper Cut. It looks to the door that Mario comes
// in by. (-130 of the GameCube version: a tenth of it, and this hall begins 53.5 further to the right.)
const people::Register s_Boo({"people_dark_boo", "アトミックテレサ", HALL, 40.5f, 0.0f, -2.0f, 270.0f, IsWanted, Talk, 1.0f, true});

/** Gives the big one its numbers, tints the Boos dark purple, and sets the battle name. */
void Update() {
    if (!s_IsFight) {
        return;
    }
    if (!features::IsInGame()) {
        RestoreBattleTexts();
        s_IsFight = false;  // back to the title in the middle of it
        return;
    }
    if (!wld::fld::g_Manager->isBattle() || wld::btl::g_BattleWork == nullptr) {
        return;
    }
    ApplyBattleTexts();
    for (BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (IsBoss(unit) && unit->m_MaxHp > 0) {
            if (unit->m_MaxHp != HP) {
                unit->m_MaxHp = HP;
                unit->m_Hp = HP;
            }
            for (wld::btl::unit::UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
                for (s32& defence : part->m_Defence) {
                    defence = DEFENCE;
                }
                part->m_BaseRed = BOSS_RED;
                part->m_BaseGreen = BOSS_GREEN;
                part->m_BaseBlue = BOSS_BLUE;
            }
        } else if (IsLittleBoo(unit)) {
            for (wld::btl::unit::UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
                part->m_BaseRed = LITTLE_RED;
                part->m_BaseGreen = LITTLE_GREEN;
                part->m_BaseBlue = LITTLE_BLUE;
            }
        }
    }
}
features::EachFrame s_Frame(Update);

/** The trip begins once the window is closed and Mario can walk again. */
bool s_IsTripWanted = false;
features::EachFrame s_TripFrame([] {
    if (s_IsTripWanted && (!features::IsInGame() || people::GoTo(HALL, "w_bero"))) {
        s_IsTripWanted = false;
    }
});

}  // namespace
}  // namespace pce

s32 pce_ChangeDarkBooDamage(const wld::btl::unit::BTLUNIT* attacker, s32 damage) {
    return pce::s_IsFight && damage > 0 && pce::IsBoss(attacker) ? damage + pce::MORE_ATTACK : damage;
}

void pce_ChangeDarkBooNotes(const char* kind, s32* hp, s32* attack, s32* defense) {
    if (!pce::s_IsFight || std::string(kind) != "UNITKIND_ENEMY_ATMIC_TERESA") {
        return;
    }
    *hp = pce::HP;
    *attack += pce::MORE_ATTACK;
    *defense = pce::DEFENCE;
}

// Paper Cut's row and page of the trip (port/dark_boo.h).
extern "C" {

int portDarkBooBeaten(void) { return pce::features::IsInGame() && pouch::g_Switch->getGswf(pce::BEATEN) ? 1 : 0; }

int portDarkBooTripReady(void) {
    return pce::features::IsInGame() && !pce::features::IsModeOn() && pce::IsWanted() ? 1 : 0;
}

int portDarkBooTripGo(const char** why) {
    if (!portDarkBooTripReady()) {
        if (why != nullptr) {
            *why = pce_GetOption("story_extras.dark_boo") == 0 ? "Turn on Atomic Dark Boo first."
                                                                : "After the story, once the Atomic Boo is beaten.";
        }
        return 0;
    }
    pce::s_IsTripWanted = true;
    return 1;
}

}  // extern "C"

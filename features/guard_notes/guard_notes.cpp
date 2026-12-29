// Paper Cut's guard notes ("guard_notes", extern/paper_cut/include/port/guard_notes.h) from this game's battles: one entry for
// each attack of each foe, in a file of the save folder that all saves share. They are read beside a foe's page in the Tattle
// Log, and Paper Cut's dojo page lists a boss's attacks from them. The attacks are told apart by the names this game has.
#include "encore/guard_notes.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pages/pages.h"
#include "paper_cut/comfort_prompts.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/fights_numbers.h"
#include "paper_cut/text_tags.h"
#include "port/discover.h"
#include "port/guard_notes.h"
#include "paper_cut/dojo_boss.h"
#include "port/tr.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "ui/hud/hud.h"
#include "ui/hud/monosiri.h"
#include "ui/hud/win_root.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/fld/manager.h"

namespace pce {
namespace {

using pages::GetText;
using wld::btl::data::WEAPON;

const char FILE_NAME[] = "paper_cut/guard_notes.txt";
const s32 NOT_GUARDABLE = -1;

struct Note {
    s32 damage = 0;   // the most seen, counted as without a guard
    s32 superguard;   // NOT_GUARDABLE, or the weapon's WEAPON_SUPERGUARD_*
    s32 element = 0;  // WEAPON_ELEMENT_*
    u32 effects = 0;  // a bit for each GUARD_NOTES_STATUS_*
    s32 hits = 0, guarded = 0;
};
const paper_cut::Setting s_IsOn("guard_notes");

// By the foe's kind in the Tattle Log ("KURIBOO") and the attack's name.
typedef std::map<std::pair<std::string, std::string>, Note> Notes;

bool s_IsChanged = false;

Notes& GetNotes() {
    static Notes s_Notes;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : features::ReadLines(FILE_NAME)) {
            char foe[128], attack[128];
            Note note;
            if (sscanf(line.c_str(), "%127s %127s %d %d %d %u %d %d", foe, attack, &note.damage, &note.superguard, &note.element, &note.effects,
                       &note.hits, &note.guarded) == 8) {
                s_Notes[{foe, attack}] = note;
            }
        }
    }
    return s_Notes;
}

void WriteNotes() {
    std::vector<std::string> lines;
    for (const auto& entry : GetNotes()) {
        const Note& note = entry.second;
        char line[400];
        snprintf(line, sizeof(line), "%s %s %d %d %d %u %d %d", entry.first.first.c_str(), entry.first.second.c_str(), note.damage, note.superguard,
                 note.element, note.effects, note.hits, note.guarded);
        lines.push_back(line);
    }
    features::WriteLines(FILE_NAME, lines);
}

/** What an attack leaves its target with, a bit for each PORT_GUARD_NOTE_ST_*. */
u32 GetEffects(const WEAPON& weapon) {
    const struct {
        int status;
        bool isLeft;
    } effects[] = {{PORT_GUARD_NOTE_ST_SLEEP, weapon.m_SleepRate > 0},
                   {PORT_GUARD_NOTE_ST_STOP, weapon.m_StopRate > 0},
                   {PORT_GUARD_NOTE_ST_DIZZY, weapon.m_GuruguruRate > 0},
                   {PORT_GUARD_NOTE_ST_POISON, weapon.m_PoisonRate > 0},
                   {PORT_GUARD_NOTE_ST_CONFUSE, weapon.m_KonranRate > 0},
                   {PORT_GUARD_NOTE_ST_BURN, weapon.m_FireRate > 0},
                   {PORT_GUARD_NOTE_ST_FREEZE, weapon.m_FreezeRate > 0},
                   {PORT_GUARD_NOTE_ST_TINY, weapon.m_SizeChangeRate > 0 && weapon.m_SizeChangeStrength < 0},
                   {PORT_GUARD_NOTE_ST_ATK_DOWN, weapon.m_AttackChangeRate > 0 && weapon.m_AttackChangeStrength < 0},
                   {PORT_GUARD_NOTE_ST_DEF_DOWN, weapon.m_DefenceChangeRate > 0 && weapon.m_DefenceChangeStrength < 0},
                   {PORT_GUARD_NOTE_ST_ALLERGIC, weapon.m_AllergyRate > 0},
                   {PORT_GUARD_NOTE_ST_SLOW, weapon.m_SlowRate > 0}};
    u32 bits = 0;
    for (const auto& effect : effects) {
        bits |= effect.isLeft ? 1u << effect.status : 0;
    }
    return bits;
}

/** The kind whose page in the log is also that of this one: an arm's is the Blooper's, a double's that of who made it. */
std::string GetLeader(std::string kind) {
    static const struct {
        const char* start;
        const char* leader;
    } GROUPS[] = {{"GESSO", "GESSO"},
                  {"RAMPELL", "RAMPELL"},
                  {"MAJOLYNE", "MAJOLYNE"},
                  {"MARILYN", "MARILYN"},
                  {"VIVIAN", "VIVIAN"},
                  {"BLACK_PEACH", "SHADOW_QUEEN"},
                  {"SHADOW_", "SHADOW_QUEEN"},
                  {"CORTEZ", "CORTEZ"},
                  {"HONEDUKA", "CORTEZ"},
                  {"MAGNUM_BATTENDER_MKII", "MAGNUM_BATTENDER_MKII"},
                  {"ROCKET_PUNCH_MKII", "MAGNUM_BATTENDER_MKII"},
                  {"ROCKET_PUNCH", "MAGNUM_BATTENDER"},
                  {"MOAMOA", "MOAMOA"},
                  {"GUNDAN_ZAKO_GROUP", "GUNDAN_ZAKO"},
                  {"CHOROBON_GUNDAN", "CHOROBON"},
                  {"IRON_SINEMON", "IRON_SINEMON"},
                  {"KURIKURI", "KURIBOO"}};
    for (const auto& group : GROUPS) {
        if (kind.compare(0, strlen(group.start), group.start) == 0) {
            return group.leader;
        }
    }
    const std::string doubles = "_BUNSIN";
    if (kind.size() > doubles.size() && kind.compare(kind.size() - doubles.size(), doubles.size(), doubles) == 0) {
        kind.resize(kind.size() - doubles.size());
    }
    return kind;
}

const char KIND_START[] = "UNITKIND_ENEMY_";
const size_t KIND_START_LENGTH = sizeof(KIND_START) - 1;

/** Writes the file after the battle, not in it. */
features::EachFrame s_Frame([] {
    if (s_IsChanged && (!features::IsInGame() || !wld::fld::g_Manager->isBattle())) {
        s_IsChanged = false;
        WriteNotes();
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// Reading them
// ---------------------------------------------------------------------------------------------------------------------

std::u16string Translate(const std::string& english) { return paper_cut::ToGameText(portTr(english.c_str())); }

/** What an attack is called: this list's name for a foe's own, the game's for an item or a move of Mario's side. Empty: none. */
std::u16string FindAttackName(const std::string& attack) {
    const std::string start = "ENEMY_WEAPON_";
    if (attack.compare(0, start.size(), start) == 0) {
        const std::u16string* const name = features::FindText(("GUARD_NOTES_MOVE_" + attack.substr(start.size())).c_str());
        if (name != nullptr) {
            return *name;
        }
    }
    const WEAPON* const weapon = wld::btl::data::g_WeaponTable.Find(attack.c_str());
    return weapon != nullptr ? hud::GetGameText(weapon->m_MsgName) : std::u16string();
}

std::u16string GetAttackName(const std::string& attack, const Note& note) {
    const std::u16string name = FindAttackName(attack);
    if (!name.empty()) {
        return name;
    }
    switch (note.element) {
    case wld::btl::data::WEAPON_ELEMENT_FIRE:
        return Translate("A fire attack");
    case wld::btl::data::WEAPON_ELEMENT_COLD:
        return Translate("An ice attack");
    case wld::btl::data::WEAPON_ELEMENT_EXPLOSION:
        return Translate("An explosion");
    case wld::btl::data::WEAPON_ELEMENT_THUNDER:
        return Translate("An electric attack");
    }
    return Translate(note.damage == 0 && note.effects != 0 ? "A spell" : "An attack");
}

std::string GetGuardWord(const Note& note) {
    return note.superguard == NOT_GUARDABLE                                  ? "Can't be guarded"
           : note.superguard == 0                                            ? "Guard only: no Superguard"
           : note.superguard == wld::btl::data::WEAPON_SUPERGUARD_DAMAGE     ? "Superguard: hits it back"
                                                                             : "Superguard: blocks it";
}

/** Its element and what it leaves one with, three at most and none said twice, and how the guards went. */
std::u16string GetLastLine(const Note& note) {
    static const struct {
        s32 element;
        const char* name;
        int same;  // the status that says the same
    } ELEMENTS[] = {{wld::btl::data::WEAPON_ELEMENT_FIRE, "Fire", PORT_GUARD_NOTE_ST_BURN},
                    {wld::btl::data::WEAPON_ELEMENT_COLD, "Ice", PORT_GUARD_NOTE_ST_FREEZE},
                    {wld::btl::data::WEAPON_ELEMENT_EXPLOSION, "Explosion", 0},
                    {wld::btl::data::WEAPON_ELEMENT_THUNDER, "Electric", PORT_GUARD_NOTE_ST_ELECTRIC}};
    std::u16string text;
    int words = 0, same = 0;
    for (const auto& element : ELEMENTS) {
        if (note.element == element.element) {
            text = Translate(element.name);
            same = element.same;
            words = 1;
        }
    }
    for (int status = 1; status < PORT_GUARD_NOTE_ST_COUNT && words < 3; status++) {
        if (status != same && (note.effects & (1u << status)) != 0) {
            text += (text.empty() ? u"" : u", ") + Translate(portGuardNoteStatusName(status));
            words++;
        }
    }
    return text + (text.empty() ? u"" : u" - ") + paper_cut::ToGameText(portTrf("Guarded %d of %d", note.guarded, note.hits));
}

// The list over the foe's page: the right stick, pressed, opens it, and closes it again.
const ui::hud::MonosiriData* GetShownFoe() {
    ui::hud::WinWork& win = ui::hud::g_WinWork;
    if (!s_IsOn.IsOn() || !features::IsInGame() || wld::fld::g_Manager->isBattle() ||
        win.sheets[0].state != ui::hud::WIN_SHEET_STATE_SHOWN || win.logState != ui::hud::WIN_LOG_STATE_ENEMY || win.logEnemyCursor < 0 ||
        static_cast<size_t>(win.logEnemyCursor) >= win.logEnemies.size()) {
        return nullptr;
    }
    const ui::hud::MonosiriData* const foe = win.logEnemies[static_cast<size_t>(win.logEnemyCursor)];
    // Only what Goombella has tattled.
    return pouch::g_Switch->getGswf((std::string("GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_") + foe->kind).c_str()) ? foe : nullptr;
}

/** All that a page of the log is about, with its arms, doubles and other forms; the same attack of two of them stands there once. */
std::vector<std::pair<std::string, Note>> GetNotesOf(const std::string& kind) {
    std::vector<std::pair<std::string, Note>> notes;
    for (const auto& entry : GetNotes()) {
        if (GetLeader(entry.first.first) != GetLeader(kind)) {
            continue;
        }
        const Note& note = entry.second;
        const std::u16string name = FindAttackName(entry.first.second);
        const auto same = std::find_if(notes.begin(), notes.end(), [&](const std::pair<std::string, Note>& other) {
            return other.first == entry.first.second || (!name.empty() && FindAttackName(other.first) == name && other.second.superguard == note.superguard);
        });
        if (same == notes.end()) {
            notes.push_back({entry.first.second, note});
            continue;
        }
        same->second.damage = std::max(same->second.damage, note.damage);
        same->second.effects |= note.effects;
        same->second.hits += note.hits;
        same->second.guarded += note.guarded;
    }
    return notes;
}

void OpenNotes(const std::string& kind) {
    portDiscoverUsed("guard_notes");
    std::vector<game_ui::ListRow> rows;
    for (const auto& entry : GetNotesOf(kind)) {
        const Note& note = entry.second;
        game_ui::ListRow row = {GetAttackName(entry.first, note)};
        if (note.damage > 0) {
            row.value = paper_cut::ToGameText(portTrf("Damage %d", note.damage));
        }
        row.help = Translate(GetGuardWord(note)) + u"\n" + GetLastLine(note);
        rows.push_back(row);
    }
    if (rows.empty()) {
        game_ui::ListRow row = {Translate("No moves seen yet. Guard its attacks in battle to fill this in.")};
        row.isDim = true;
        rows.push_back(row);
    }
    game_ui::ListPage page;
    page.title = [] { return Translate("Guard notes"); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

keys::Presses s_Presses;
keys::Filter s_Filter([] { return GetShownFoe() != nullptr && !game_ui::IsListOpen(); }, [](input::PlayerState& pad) {
    if ((s_Presses.update(pad.buttons) & input::Button_StickR) != 0) {
        OpenNotes(GetShownFoe()->kind);
    }
});

/** The key for it, in the game's own line for keys. */
features::EachFrame s_KeyFrame([] {
    static game_ui::Plate* const s_Key = new game_ui::Plate(game_ui::PLATE_KEYS);
    const ui::hud::MonosiriData* const foe = GetShownFoe();
    if (foe != nullptr && !game_ui::IsListOpen()) {
        const std::u16string count = u" (" + hud::ToText(static_cast<s32>(GetNotesOf(foe->kind).size())) + u")";
        // The letter with the right stick's picture, where there is one; a keyboard's key has a name.
        const char16_t RIGHT_STICK = 0xe102;
        GlyphStyle style;
        const bool isKeyboard = paper_cut::GetPromptStyle(&style) && style == GlyphStyle::Keyboard;
        const std::u16string key = !isKeyboard && portGameFontHas(RIGHT_STICK) ? std::u16string(1, RIGHT_STICK) + u" " : paper_cut::ToGameText("{CSTICK} ");
        s_Key->set(key + Translate("Guard notes") + count);
    }
});

}  // namespace
}  // namespace pce

std::u16string pce_GetAttackName(const wld::btl::data::WEAPON* weapon) {
    return weapon != nullptr && weapon->m_Name != nullptr ? pce::FindAttackName(weapon->m_Name) : std::u16string();
}

void pce_GuardNotesAttack(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, const wld::btl::data::WEAPON* weapon, s32 damage,
                    s32 how) {
    using namespace pce;
    if (!s_IsOn.IsOn() || features::IsModeOn() || attacker == nullptr || target == nullptr || weapon == nullptr ||
        weapon->m_Name == nullptr || target->m_Belong != wld::btl::unit::BTL_BELONG_PLAYER || attacker->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER) {
        return;
    }
    const std::string kind = attacker->m_Kind.compare(0, KIND_START_LENGTH, KIND_START) == 0 ? attacker->m_Kind.c_str() + KIND_START_LENGTH : "";
    // (one without a page of its own, like an arm, stands on its owner's)
    if (kind.empty() || (ui::hud::GetMonosiriData(attacker->m_Kind.c_str()) == nullptr && GetLeader(kind) == kind) || strchr(weapon->m_Name, ' ') != nullptr) {
        return;
    }
    Note& note = GetNotes()[{kind, weapon->m_Name}];
    // An item in a foe's hands hurts as much as the item does, so nothing here depends on the foe but the most damage.
    if (how != PCE_ATTACK_SUPERGUARDED) {
        // A guard takes one off, as long as something is left.
        note.damage = std::max(note.damage, damage + (how == PCE_ATTACK_GUARDED && damage > 0));
    }
    note.superguard = (weapon->m_SpecialFlags & wld::btl::data::WEAPON_SPECIAL_FLAG_UNGUARDABLE) != 0 ? NOT_GUARDABLE : weapon->m_CounterAllowed;
    note.element = static_cast<s32>(weapon->m_Element);
    note.effects = GetEffects(*weapon);
    note.hits++;
    note.guarded += how != PCE_ATTACK_HIT;
    s_IsChanged = true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The same for Paper Cut's pages
// ---------------------------------------------------------------------------------------------------------------------

const char* pce_GetNotedWeapon(unsigned place) {
    return place < pce::GetNotes().size() ? std::next(pce::GetNotes().begin(), place)->first.second.c_str() : "";
}

extern "C" {

int portGuardNotesOn(void) { return pce::s_IsOn.IsOn() ? 1 : 0; }
int portGuardNotesAll(void) { return static_cast<int>(pce::GetNotes().size()); }

int portGuardNotesAt(int i, PortGuardNote* out) {
    if (i < 0 || i >= portGuardNotesAll()) {
        return 0;
    }
    const auto entry = std::next(pce::GetNotes().begin(), i);
    std::string tag = entry->first.first;
    std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    const pce::Note& note = entry->second;
    *out = PortGuardNote();
    out->kind = pce::fights::GetKindNumber(tag);
    out->signature = static_cast<unsigned>(i);  // (its place: what portGuardNoteTitleUtf8 finds it by)
    out->damage = note.damage > 0 ? note.damage : -1;
    out->superguard = note.superguard;
    out->element = note.element;
    out->status = static_cast<int>(note.effects);
    out->hits = note.hits;
    out->guarded = note.guarded;  // (both kinds of guard)
    return 1;
}

const char* portGuardNoteTitleUtf8(const PortGuardNote* note) {
    static std::string s_Title;
    s_Title.clear();
    if (note->signature < pce::GetNotes().size()) {
        const auto entry = std::next(pce::GetNotes().begin(), note->signature);
        s_Title = pce::shared::ToUtf8(pce::GetAttackName(entry->first.second, entry->second));
    }
    return s_Title.c_str();
}

const char* portGuardNoteStatusName(int status) {
    static const char* const s_Names[PORT_GUARD_NOTE_ST_COUNT] = {"",       "Sleep",  "Stopped",     "Dizzy",        "Poison", "Confused",
                                                                   "Electrified", "Burn", "Freeze", "Tiny", "Attack down", "Defense down",
                                                                   "Allergic", "Slow", "Fright", "KO"};
    return status > 0 && status < PORT_GUARD_NOTE_ST_COUNT ? s_Names[status] : "";
}

}  // extern "C"

// Dungeon master: another player picks what the enemies do, from what each enemy's own script could do now
// (look_ahead.h), and on whom.
#include "encore/dungeon_master.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "coop/coop.h"
#include "encore/features.h"
#include "encore/guard_notes.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "battle_ui/battle_ui.h"
#include "hud/hud.h"
#include "look_ahead.h"
#include "online/mode_battle.h"
#include "online/online.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/text_tags.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace dungeon_master {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;
using data::WEAPON;
using look_ahead::Move;
using look_ahead::Target;
using pce::hud::GetText;
using pce::hud::ToText;

// All of these are counted once a picture, of which this game shows 30 in a second.
const int AWAY_FRAMES = 15 * 30;  // without a press while a move waits
const int HOLD_FRAMES = 22;       // the longest wind-up: three quarters of a second
const int NOTICE_FRAMES = 75;
const int REST_FRAMES = 4;  // the press that ended the last choice doesn't count for the next

const u32 UP = hid::PAD_UP | hid::PAD_LS_UP, DOWN = hid::PAD_DOWN | hid::PAD_LS_DOWN;
const u32 LEFT = hid::PAD_LEFT | hid::PAD_LS_LEFT | hid::PAD_L, RIGHT = hid::PAD_RIGHT | hid::PAD_LS_RIGHT | hid::PAD_R;

struct Choice {
    BTLUNIT* unit = nullptr;
    bool isOpen = false;
    std::vector<Move> moves;
    std::vector<std::u16string> names;
    std::u16string about;  // why there is nothing to choose
    size_t row = 0;        // moves.size(): the enemy's own choice
    bool isTarget = false;
    size_t target = 0;
    int frames = 0, idleFrames = 0;
};
Choice s_Choice;
bool s_IsAway = false;
const BattleWork* s_Battle = nullptr;  // the one in which the missing controller was told
std::u16string s_Notice;
int s_NoticeFrames = 0;
int s_HeldFrames = 0;
bool s_CanHold = false;

/** In a room the enemies are one seat's: that game has the menu, on its own controller, and the others wait for his word. */
bool IsRooms() { return pce::online::GetEnemiesSeat() >= 0; }
bool IsRoomsHere() { return IsRooms() && pce::online::GetEnemiesSeat() == pce::online::GetRoom().getSeat(); }
int GetPlayer() { return IsRooms() ? 0 : pce::coop::GetEnemiesPlayer(); }
/** Whether anybody has them, and whether he is there. */
bool HasMaster() { return IsRooms() || GetPlayer() != 0; }
bool IsMasterHere() { return IsRooms() ? IsRoomsHere() : pce::coop::IsPlaying(GetPlayer()); }
int GetShownPlayer() { return (IsRooms() ? pce::online::GetEnemiesSeat() : GetPlayer()) + 1; }

void Tell(const std::u16string& text) {
    s_Notice = text;
    s_NoticeFrames = NOTICE_FRAMES;
}

std::u16string GetUnitName(BTLUNIT* unit) {
    unit::UNITPARTS* part = unit->findBodyParts();
    return part != nullptr ? pce::hud::GetGameText(part->m_Name) : std::u16string();
}

bool IsOnOwnSide(const WEAPON* weapon) {
    return (weapon->m_TargetFlags & (data::WEAPON_TARGET_FLAG_SIDE_OWN | data::WEAPON_TARGET_FLAG_ONLY_SELF)) != 0;
}

/** What the move does names it: enemies' moves have no names of their own in the game. */
const char* GetKindLabel(const WEAPON* weapon) {
    const struct {
        bool is;
        const char* label;
    } HARMS[] = {
        {weapon->m_KillRate > 0, "KILL"},
        {weapon->m_SleepRate > 0 && weapon->m_SleepTurn != 0, "SLEEP"},
        {weapon->m_StopRate > 0 && weapon->m_StopTurn != 0, "STOP"},
        {weapon->m_GuruguruRate > 0 && weapon->m_GuruguruTurn != 0, "DIZZY"},
        {weapon->m_PoisonRate > 0 && weapon->m_PoisonTurn != 0, "POISON"},
        {weapon->m_KonranRate > 0 && weapon->m_KonranTurn != 0, "CONFUSE"},
        {weapon->m_FreezeRate > 0 && weapon->m_FreezeTurn != 0, "FREEZE"},
        {weapon->m_SizeChangeRate > 0 && weapon->m_SizeChangeStrength < 0, "SHRINK"},
        {weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength < 0, "WEAKEN"},
        {weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength < 0, "SOFTEN"},
        {weapon->m_SlowRate > 0 && weapon->m_SlowTurn != 0, "SLOW"},
        {weapon->m_Element == data::WEAPON_ELEMENT_FIRE, "FIRE"},
        {weapon->m_Element == data::WEAPON_ELEMENT_COLD, "ICE"},
        {weapon->m_Element == data::WEAPON_ELEMENT_EXPLOSION, "BLAST"},
        {weapon->m_Element == data::WEAPON_ELEMENT_THUNDER, "THUNDER"},
    };
    const struct {
        bool is;
        const char* label;
    } HELPS[] = {
        {weapon->m_ChargeTurn != 0, "CHARGE"},
        {weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength > 0, "STRONGER"},
        {weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength > 0, "HARDER"},
        {weapon->m_SizeChangeRate > 0 && weapon->m_SizeChangeStrength > 0, "GROW"},
        {weapon->m_YokeyokeRate > 0 && weapon->m_YokeyokeTurn != 0, "DODGY"},
        {weapon->m_TransRate > 0 && weapon->m_TransTurn != 0, "HIDE"},
        {weapon->m_BiribiriRate > 0 && weapon->m_BiribiriTurn != 0, "ELECTRIC"},
        {weapon->m_QuickRate > 0 && weapon->m_QuickTurn != 0, "FAST"},
        {weapon->m_RegenerationHpTurn > 0, "HEAL"},
        {weapon->m_CounterTurn != 0 || weapon->m_BombCounterTurn != 0, "COUNTER"},
    };
    for (const auto& kind : HELPS) {
        if (kind.is) {
            return kind.label;
        }
    }
    if (weapon->m_RawPower[0] < 0) {
        return "HEAL";
    }
    for (const auto& kind : HARMS) {
        if (kind.is) {
            return kind.label;
        }
    }
    if (weapon->m_DamageFunction == nullptr) {
        return "OTHER";
    }
    return (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) == 0 ? "ALL" : "BASIC";
}

std::u16string GetMoveName(const Move& move) {
    const WEAPON* weapon = move.weapon;
    if (weapon == nullptr) {
        return GetText("DUNGEON_MASTER_MOVE_CALL");
    }
    if (weapon->m_ItemId != nullptr && strcmp(weapon->m_ItemId, "ITEM_NULL") != 0 && *weapon->m_ItemId != '\0') {
        const wld::fld::item::ItemData* item = wld::fld::data::GetItemData(weapon->m_ItemId);
        const std::u16string name = item != nullptr ? pce::hud::GetGameText(item->labelName) : std::u16string();
        if (!name.empty()) {
            return name;
        }
    }
    // The copy of Mario has Mario's moves, and those have names.
    const char COPY[] = "ENEMY_WEAPON_MASAO_";
    if (weapon->m_Name != nullptr && strncmp(weapon->m_Name, COPY, sizeof(COPY) - 1) == 0) {
        for (const char* const own : {"MARIO_WEAPON_NORMAL_", "MARIO_WEAPON_"}) {
            const WEAPON* mario = data::GetWeapon((own + std::string(weapon->m_Name + sizeof(COPY) - 1)).c_str());
            if (mario != nullptr && mario->m_MsgName != nullptr) {
                return pce::hud::GetGameText(mario->m_MsgName);
            }
        }
    }
    const std::u16string name = pce_GetAttackName(weapon);  // the names that the notes about guards have
    return !name.empty() ? name : GetText((std::string("DUNGEON_MASTER_MOVE_") + GetKindLabel(weapon)).c_str());
}

/** The moves' names, with numbers where two are of the same kind. */
std::vector<std::u16string> GetMoveNames(const std::vector<Move>& moves) {
    std::vector<std::u16string> names, plain;
    for (const Move& move : moves) {
        plain.push_back(GetMoveName(move));
    }
    for (size_t i = 0; i < plain.size(); i++) {
        const s32 all = static_cast<s32>(std::count(plain.begin(), plain.end(), plain[i]));
        const s32 number = static_cast<s32>(std::count(plain.begin(), plain.begin() + i + 1, plain[i]));
        names.push_back(all > 1 ? GetText("DUNGEON_MASTER_NUMBERED", {plain[i], ToText(number)}) : plain[i]);
    }
    return names;
}

/** The move's power with what raises and lowers the enemy's attack, or 0 for a move without damage. */
s32 GetPower(BTLUNIT* unit, const WEAPON* weapon) {
    if (weapon == nullptr || weapon->m_DamageFunction == nullptr || weapon->m_RawPower[0] <= 0) {
        return 0;
    }
    s32 power = static_cast<s32>(weapon->m_RawPower[0]);
    for (const s32 status : {STATUS_TUYOTUYO, STATUS_YOWAYOWA, STATUS_CHARGE}) {
        s32 turn = 0, strength = 0;
        unit->getStatus(status, &turn, &strength);
        power += turn != 0 ? strength : 0;  // a weakened attack is taken to have a strength below 0
    }
    return std::max(power, 0);
}

bool HasTargets(const Move& move) {
    return move.weapon != nullptr && (move.weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0 && move.targets.size() > 1;
}

/** Asked while the enemy stands ready to strike. */
bool Holds() {
    if (IsRooms()) {
        return false;  // (the blow has to come in the same frame everywhere)
    }
    const int player = GetPlayer();
    const bool holds = s_HeldFrames < HOLD_FRAMES && pce::coop::IsPlaying(player) &&
                       (pce::coop::GetPlayerPad(player).m_Hold & hid::PAD_A) != 0;
    s_HeldFrames += holds;
    s_CanHold = holds;
    return holds;
}

/** For the other games of a room: which of the moves that they find as well, and on whom. */
void TellRoom(const Move* move, const Target* target) {
    pce::online::Writer writer;
    writer.put<u8>(move != nullptr ? 1 : 0);
    if (move != nullptr) {
        writer.text(move->weapon != nullptr ? move->weapon->m_Name : "").put<u32>(move->dice);
        writer.put<s32>(target != nullptr ? target->unit : -1).put<s32>(target != nullptr ? target->parts : 0);
    }
    pce::online::TellEnemyChoice(writer.bytes);
}

void Decide(BTLUNIT* unit, const Move* move, const Target* target) {
    if (IsRoomsHere()) {
        TellRoom(move, target);
    }
    if (move != nullptr) {
        const bool isBlow = move->weapon != nullptr && !IsOnOwnSide(move->weapon) && GetPower(unit, move->weapon) > 0;
        s_CanHold = isBlow;
        s_HeldFrames = 0;
        look_ahead::Steer(unit, *move, target, isBlow ? Holds : nullptr);
        fprintf(stderr, "[dm] picks %s, target %d\n", move->weapon != nullptr ? move->weapon->m_Name : "a call for help",
                target != nullptr ? target->unit : -1);
    } else {
        fprintf(stderr, "[dm] leaves it to the enemy\n");
    }
    s_Choice = Choice();
}

void Open(BTLUNIT* unit) {
    s_Choice = Choice();
    s_Choice.unit = unit;
    s_Choice.isOpen = true;
    s32 turn = 0, power = 0;
    unit->getStatus(STATUS_CONFUSION, &turn, &power);
    if (turn != 0) {
        s_Choice.about = GetText("DUNGEON_MASTER_CONFUSED");
        return;
    }
    bool hasChance = false;
    s_Choice.moves = look_ahead::Find(unit, &hasChance);
    s_Choice.names = GetMoveNames(s_Choice.moves);
    if (s_Choice.moves.empty()) {
        s_Choice.about = GetText("DUNGEON_MASTER_SCRIPT");
    } else if (!hasChance) {
        s_Choice.about = GetText("DUNGEON_MASTER_SET");
    }
    for (const Move& move : s_Choice.moves) {
        fprintf(stderr, "[dm] unit %d may use %s: %d in 100, %d targets\n", unit->m_Id,
                move.weapon != nullptr ? move.weapon->m_Name : "a call for help", move.percent, static_cast<int>(move.targets.size()));
    }
}

/** One frame of waiting for the master of a room. True as long as it goes on. */
bool WaitForRoom(BTLUNIT* unit) {
    pce::online::Bytes bytes;
    const pce::online::EnemyChoice answer = pce::online::TakeEnemyChoice(&bytes);
    if (answer != pce::online::ENEMY_CHOSEN) {
        return answer == pce::online::ENEMY_WAIT;
    }
    pce::online::Reader reader(bytes);
    if (reader.get<u8>() == 0) {
        return false;  // left to the enemy
    }
    const std::string weapon = reader.text();
    const u32 dice = reader.get<u32>();
    const s32 targetUnit = reader.get<s32>(), targetParts = reader.get<s32>();
    bool hasChance = false;
    const std::vector<Move> moves = reader.isGood ? look_ahead::Find(unit, &hasChance) : std::vector<Move>();
    const Move* found = nullptr;
    for (const Move& move : moves) {
        const bool isSame = weapon == (move.weapon != nullptr ? move.weapon->m_Name : "");
        found = isSame && (found == nullptr || move.dice == dice) ? &move : found;
    }
    if (found == nullptr) {
        fprintf(stderr, "[dm] %s isn't there for this game's enemy\n", weapon.c_str());
        return false;  // (the state before the next act puts it right)
    }
    const auto target = std::find_if(found->targets.begin(), found->targets.end(),
                                     [&](const Target& one) { return one.unit == targetUnit && one.parts == targetParts; });
    const Move move = *found;
    const Target chosen = target != found->targets.end() ? *target : Target();
    Decide(unit, &move, target != found->targets.end() ? &chosen : nullptr);
    return false;
}

/** One frame of the choice. True as long as it goes on. */
bool UpdateChoice() {
    Choice& choice = s_Choice;
    BTLUNIT* unit = choice.unit;
    const hid::BasePad& pad = pce::coop::GetPlayerPad(GetPlayer());
    if (choice.frames++ < REST_FRAMES) {
        return true;
    }
    const u32 pressed = pad.m_Trigger;
    choice.idleFrames = pressed != 0 ? 0 : choice.idleFrames + 1;
    if (choice.idleFrames > AWAY_FRAMES) {
        s_IsAway = true;
        Tell(GetText("DUNGEON_MASTER_AWAY"));
        Decide(unit, nullptr, nullptr);
        return false;
    }
    if (choice.moves.empty()) {
        // Nothing to choose: it says so for a moment.
        if (choice.frames < NOTICE_FRAMES / 2 && (pressed & hid::PAD_A) == 0) {
            return true;
        }
        Decide(unit, nullptr, nullptr);
        return false;
    }
    if ((pressed & hid::PAD_Y) != 0) {
        Decide(unit, nullptr, nullptr);
        return false;
    }
    if (choice.isTarget) {
        const size_t count = choice.moves[choice.row].targets.size();
        if ((pressed & (RIGHT | DOWN)) != 0) {
            choice.target = (choice.target + 1) % count;
        } else if ((pressed & (LEFT | UP)) != 0) {
            choice.target = (choice.target + count - 1) % count;
        } else if ((pressed & hid::PAD_B) != 0) {
            choice.isTarget = false;
        } else if ((pressed & hid::PAD_A) != 0) {
            const Move move = choice.moves[choice.row];
            const Target target = move.targets[choice.target];
            Decide(unit, &move, &target);
            return false;
        }
        return true;
    }
    const size_t rows = choice.moves.size() + 1;
    if ((pressed & DOWN) != 0) {
        choice.row = (choice.row + 1) % rows;
    } else if ((pressed & UP) != 0) {
        choice.row = (choice.row + rows - 1) % rows;
    } else if ((pressed & hid::PAD_A) != 0) {
        if (choice.row == choice.moves.size()) {
            Decide(unit, nullptr, nullptr);
            return false;
        }
        if (HasTargets(choice.moves[choice.row])) {
            choice.isTarget = true;
            choice.target = 0;
            const std::vector<Target>& targets = choice.moves[choice.row].targets;
            for (size_t i = 0; i < targets.size(); i++) {
                choice.target = targets[i].unit == choice.moves[choice.row].chosen.unit ? i : choice.target;
            }
            return true;
        }
        const Move move = choice.moves[choice.row];
        Decide(unit, &move, nullptr);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// What is seen: all of it parts of the game's own menus
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetHelp() {
    const Choice& choice = s_Choice;
    if (!choice.about.empty() && choice.moves.empty()) {
        return choice.about;
    }
    if (choice.isTarget) {
        return GetText("DUNGEON_MASTER_CHOOSE_TARGET");
    }
    if (choice.row == choice.moves.size()) {
        return GetText("DUNGEON_MASTER_HELP_OWN");
    }
    const Move& move = choice.moves[choice.row];
    std::u16string what = choice.names[choice.row];
    if (const s32 power = GetPower(choice.unit, move.weapon)) {
        const bool isSingle = (move.weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
        what = GetText(isSingle ? "DUNGEON_MASTER_POWER" : "DUNGEON_MASTER_ALL", {ToText(power)});
    } else {
        what = GetText("DUNGEON_MASTER_NO_DAMAGE");
    }
    return choice.about.empty() ? GetText("DUNGEON_MASTER_HELP", {what, ToText(move.percent)}) : what + u"\n" + choice.about;
}

/** The rows of the choice: the game's wide buttons, with the power at their right, and its hand. */
class Menu {
public:
    void show(const Choice& choice);
    void hide() {
        if (m_IsShown) {
            m_IsShown = false;
            for (const auto& button : m_Buttons) {
                button->hide();
            }
            m_Hand.hide();
            m_IdleFrames = 0;
        }
    }
    /** Once a frame, after show or hide. */
    void draw();

private:
    void load(size_t rows);
    pce::game_ui::Layouts m_Layouts;
    std::vector<std::unique_ptr<pce::game_ui::Button>> m_Buttons;
    pce::game_ui::Hand m_Hand;
    bool m_IsShown = false;
    int m_IdleFrames = 0;
};

const f32 ROW_SCALE = 0.56f, ROW_STEP = 58.0f, MENU_X = 140.0f, MENU_TOP = 262.0f, MENU_Z = 60.0f;  // (from the picture's middle)
const size_t MENU_ROWS = 9;

void Menu::load(size_t rows) {
    if (!m_Buttons.empty() && m_Layouts.isEmpty()) {
        m_Buttons.clear();  // the scene went, and the layouts with it
    }
    if (m_Buttons.empty()) {
        m_Hand.load(&m_Layouts);
    }
    while (m_Buttons.size() < rows) {
        m_Buttons.push_back(std::make_unique<pce::game_ui::Button>(pce::game_ui::ROW));
        m_Buttons.back()->load(&m_Layouts);
    }
}

void Menu::show(const Choice& choice) {
    // The enemy's own choice is the last row; a script with more moves than there is room for shows those round the chosen one.
    const size_t count = choice.moves.empty() ? 0 : choice.moves.size() + 1;
    const size_t seen = std::min(count, MENU_ROWS);
    const size_t top = choice.row >= seen ? choice.row - seen + 1 : 0;
    load(seen);
    m_IsShown = true;
    bool isPointing = false;
    for (size_t i = 0; i < m_Buttons.size(); i++) {
        pce::game_ui::Button& button = *m_Buttons[i];
        if (i >= seen) {
            button.hide();
            continue;
        }
        const size_t row = top + i;
        const bool isOwn = row == choice.moves.size();
        const s32 power = isOwn ? 0 : GetPower(choice.unit, choice.moves[row].weapon);
        button.setDepth(MENU_Z);
        button.set(isOwn ? GetText("DUNGEON_MASTER_OWN") : choice.names[row], power > 0 ? ToText(power) : std::u16string(), MENU_X,
                   MENU_TOP - ROW_STEP * static_cast<f32>(i), ROW_SCALE, ROW_SCALE, row == choice.row, choice.isTarget && row != choice.row);
        f32 x = 0.0f, y = 0.0f;
        if (row == choice.row && !choice.isTarget && button.getHandPlace(&x, &y)) {
            m_Hand.pointAt(x, y, MENU_Z + 20.0f);
            isPointing = true;
        }
    }
    if (!isPointing) {
        m_Hand.hide();
    }
}

void Menu::draw() {
    if (m_Buttons.empty()) {
        return;
    }
    if (m_Layouts.isEmpty()) {
        m_Buttons.clear();
        m_IsShown = false;
        return;
    }
    if (!m_IsShown && m_IdleFrames++ > 2 && !pce::hud::IsInBattle()) {
        m_Layouts.release();  // the battle is over
        m_Buttons.clear();
        return;
    }
    if (!m_Layouts.isBuilt()) {
        return;
    }
    for (const auto& button : m_Buttons) {
        button->draw();
    }
    m_Hand.draw();
}

/** Never destroyed: at the end of the game its layouts would ask for managers that are gone. */
Menu& GetMenu() {
    static Menu* const s_Menu = new Menu();
    return *s_Menu;
}

/** What the game's help window says for us; it is closed when that ends, and never one of the game's own. */
void Explain(const std::u16string& text) {
    static bool s_IsOurs = false;
    if (!text.empty()) {
        pce::game_ui::ShowHelp(text);
        s_IsOurs = true;
    } else if (s_IsOurs) {
        pce::game_ui::HideHelp();
        s_IsOurs = false;
    }
}

void ShowMenu() {
    const Choice& choice = s_Choice;
    GetMenu().show(choice);
    static pce::battle_ui::Mark s_Head("Battle_TargetName");
    const std::u16string head = GetText("DUNGEON_MASTER_HEAD", {GetUnitName(choice.unit), ToText(GetShownPlayer())});
    pce::battle_ui::SetStrip(s_Head, {pce::hud::WIDTH * 0.5f + MENU_X, 218.0f}, pce::battle_ui::MeasureStrip(head, 0.9f), 0.9f, head, false);
    if (choice.isTarget) {
        pce::hud::Point place;
        if (pce::hud::ProjectBattle(choice.moves[choice.row].targets[choice.target].place, &place)) {
            // The game's hand, which points down at a target as in its own choice of one.
            static pce::battle_ui::Mark s_Hand("Cursor_Finger");
            s_Hand.turned(-90.0f).set({place.x, place.y - 24.0f}, 1.0f, {{"Cursor_Finger1_Loop"}});
        }
    }
}

/** The enemies and their HP, at the right under the status bar: the dungeon master's own side. */
void ShowSide() {
    static pce::battle_ui::Marks s_Strips("Battle_TargetName");
    const f32 SCALE = 0.75f, STEP = 52.0f, RIGHT_EDGE = 1890.0f;
    size_t count = 0;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_KindId != UNITKIND_ENEMY || unit->m_Belong != unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0 ||
            unit->m_MaxHp <= 0 || (unit->m_Attribute & (unit::UNITATTR_Corpse | unit::UNITATTR_Noncombatant))) {
            continue;
        }
        const std::u16string text = GetText("DUNGEON_MASTER_HP", {GetUnitName(unit), ToText(unit->m_Hp), ToText(unit->m_MaxHp)});
        const f32 width = pce::battle_ui::MeasureStrip(text, SCALE);
        const f32 y = 240.0f + STEP * static_cast<f32>(count);  // (below the Star Points of the battle)
        // The one that acts stands out to the left.
        const f32 out = unit->m_Id == g_BattleWork->m_AttackUnitId ? 24.0f : 0.0f;
        pce::battle_ui::SetStrip(s_Strips.get(count++), {RIGHT_EDGE - out - width * 0.5f, y}, width, SCALE, text, false);
    }
}

/** Who plays the enemies is a row of Paper Cut's page (Modes > Dungeon master); features/coop asks our own option. */
pce::features::EachFrame s_FollowRow([] {
    static const pce::paper_cut::Setting s_Row("dungeon_master");
    static const char OPTION[] = "dungeon_master.player";
    const int player = s_Row.Get();
    if (pce_GetOption(OPTION) != player) {
        pce::features::SetSetting(OPTION, player);
    }
});

/** What is shown in this frame; returns what the help window says. */
std::u16string Show() {
    if (!pce::hud::IsInBattle()) {
        look_ahead::Stop();
        s_Battle = nullptr;
    }
    if (!HasMaster() || !pce::hud::IsInBattle()) {
        s_Choice = Choice();  // the battle ended, or the option was turned off, in the middle of a choice
        s_NoticeFrames = 0;
        return {};
    }
    const std::u16string notice = s_NoticeFrames > 0 ? s_Notice : std::u16string();
    s_NoticeFrames -= s_NoticeFrames > 0;
    if (!IsMasterHere() || !pce::coop::IsInTurn()) {
        return notice;
    }
    if (g_BattleWork->m_Phase != seq::BTLSEQ_PHASE_PLAYER) {  // (in Mario's turn the list of who acts next is there)
        ShowSide();
    }
    if (s_Choice.isOpen) {
        ShowMenu();
        return GetHelp();
    }
    if (s_CanHold && g_BattleWork->m_SeqAct == BTLSEQ_ACT_ATTACK_WAIT) {
        static pce::game_ui::Plate* const s_Keys = new pce::game_ui::Plate(pce::game_ui::PLATE_KEYS);  // (as long as the program runs)
        s_Keys->set(GetText("DUNGEON_MASTER_HOLD", {pce::paper_cut::ToGameText("{A}")}));
    }
    return notice;
}

pce::hud::Updater s_Shows([] {
    const std::u16string help = Show();
    if (!s_Choice.isOpen) {
        GetMenu().hide();
    }
    Explain(help);
    GetMenu().draw();
});

}  // namespace
}  // namespace dungeon_master

bool pce_DungeonMasterChooses(wld::btl::unit::BTLUNIT* unit) {
    using namespace dungeon_master;
    const int player = GetPlayer();
    if (s_Choice.isOpen && s_Choice.unit == unit && HasMaster() && IsMasterHere()) {
        return UpdateChoice();
    }
    look_ahead::Stop();
    s_Choice = Choice();
    s_CanHold = false;
    if (!HasMaster() || unit->m_KindId != UNITKIND_ENEMY || unit->m_Belong != unit::BTL_BELONG_MONSTER || !unit->canAct() ||
        (unit->m_AttackEventMode & (ATTACK_EVENT_MODE_CERTAIN | ATTACK_EVENT_MODE_HIDE)) != 0) {
        return false;
    }
    if (IsRooms() && !IsRoomsHere()) {
        return WaitForRoom(unit);
    }
    if (!IsRooms() && !pce::coop::IsPlaying(player)) {
        if (s_Battle != g_BattleWork) {
            s_Battle = g_BattleWork;
            Tell(GetText("DUNGEON_MASTER_MISSING", {ToText(player + 1)}));
        }
        return false;
    }
    if (s_IsAway && pce::coop::GetPlayerPad(player).m_Hold == 0) {
        if (IsRoomsHere()) {
            TellRoom(nullptr, nullptr);
        }
        return false;
    }
    s_IsAway = false;
    Open(unit);
    return true;
}

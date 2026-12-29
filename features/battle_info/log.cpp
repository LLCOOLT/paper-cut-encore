// Tells Paper Cut's Battle log (port/battle_log.h) what happens. Hits come from the game (BattleDamageDirect); commands,
// statuses and what is got back are read off the battle's work in every frame, so that nothing of the game has to say them.
#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "encore/guard_notes.h"
#include "encore/feature_events.h"
#include "hud/hud.h"
#include "names.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/fights_recap.h"
#include "port/battle_log.h"
#include "port/turn_replay.h"
#include "reader.h"
#include "shared/shared.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/work.h"

using namespace wld::btl;
using pce::shared::ToUtf8;
using unit::BTLUNIT;

namespace battle_info {
namespace {

const s32 HIT_MAX = 99;
enum { END_LOST, END_WON, END_FLED };  // portBattleLogAddEnd's

const pce::paper_cut::Setting s_IsOn("battle_log");
bool s_IsAsked = false;  // the reader's entry for it was chosen

/** What a unit had in the last frame. */
struct Seen {
    const BTLUNIT* unit = nullptr;
    s32 hp = 0, fp = 0;
    s32 turns[STATUS_DEAD] = {};
};

/** Its name, with a letter when its kind is there more than once ("Goomba B"). */
std::string GetName(BTLUNIT* unit) {
    std::string name = ToUtf8(GetUnitName(unit));
    if (unit->m_Belong != unit::BTL_BELONG_MONSTER) {
        return name;
    }
    s32 same = 0, before = 0;
    for (const BTLUNIT* other : g_BattleWork->m_Units) {
        if (other != nullptr && other->m_Belong == unit->m_Belong && other->m_Kind == unit->m_Kind) {
            same++;
            before += other->m_Id < unit->m_Id;
        }
    }
    if (same > 1 && before < 26) {
        name += std::string(" ") + static_cast<char>('A' + before);
    }
    return name;
}

class Log {
public:
    void update() {
        if (!s_IsOn.IsOn() || !pce::hud::IsInBattle() || portTurnReplayPlaying()) {
            m_IsNew = true;  // (the last battle's stays to be read)
            return;
        }
        if (m_IsNew) {
            *this = Log();
            m_IsNew = false;
            portBattleLogClear();
        }
        portBattleLogTurn(g_BattleWork->m_Turn);
        if (g_BattleWork->m_AttackUnitId != m_AttackUnitId) {
            m_AttackUnitId = g_BattleWork->m_AttackUnitId;
            m_Actor = -1;
        }
        readCommand();
        for (s32 id = 0; id < UNIT_MAX; id++) {
            readUnit(id);
        }
        readEnd();
    }

    void hit(BTLUNIT* attacker, BTLUNIT* target, s32 damage, s32 fpDamage, u32 result) {
        if (m_IsNew || target == nullptr || !s_IsOn.IsOn()) {
            return;
        }
        if (attacker != nullptr && attacker->m_Kind == "UNITKIND_NPC_SYSTEM") {
            // (a thing that falls on several is one line)
            if (attacker->m_Id != m_Actor) {
                m_Actor = attacker->m_Id;
                const bool isThrown = strncmp(attacker->m_AttackWeaponId.c_str(), "OTHER_WEAPON_AUDIENCE", 21) == 0;
                portBattleLogAddStage(isThrown ? PORT_BATTLE_LOG_THROWN : PORT_BATTLE_LOG_STAGE);
            }
        } else if (attacker != nullptr && attacker->m_Belong == unit::BTL_BELONG_MONSTER && attacker->m_Id != m_Actor) {
            m_Actor = attacker->m_Id;
            const std::string weaponName = attacker->m_AttackWeaponId;
            const data::WEAPON* weapon = weaponName.empty() ? nullptr : data::GetWeapon(weaponName.c_str());
            // (the game has no names for the enemies' attacks)
            const std::u16string move = weapon != nullptr ? pce_GetAttackName(weapon) : std::u16string();
            portBattleLogAddAttack(GetName(attacker).c_str(), ToUtf8(move).c_str());
        }
        damage = std::min(damage, HIT_MAX);
        const bool isLast = damage > 0 && target->m_Hp <= damage;
        portBattleLogAddHit(target, GetName(target).c_str(), damage, std::max(fpDamage, 0),
                            ((result & 0xff) == BTL_CODE_AVOID_COUNTER_AC ? PORT_BATTLE_LOG_SUPERGUARDED : 0) |
                                ((result & BTL_CODE_FLAG_DEFENCE_AC_SUCCESS) != 0 ? PORT_BATTLE_LOG_GUARDED : 0) |
                                (isLast ? PORT_BATTLE_LOG_DEFEATED : 0));
    }

    void resist(BTLUNIT* unit, s32 status) {
        if (!m_IsNew && s_IsOn.IsOn() && status < STATUS_DEAD) {
            portBattleLogAddStatus(unit, GetName(unit).c_str(), status, 0, 0);
        }
    }

private:
    /** Mario's side: the entry the cursor was on last is the command once the choice is over. */
    void readCommand() {
        const CommandWork* command = g_BattleWork->m_Command;
        BTLUNIT* unit = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
        if (command == nullptr || unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER) {
            m_Pointed.clear();
            return;
        }
        const bool isMario = unit->m_KindId == UNITKIND_MARIO;
        switch (command->m_State) {
        case COMMAND_STATE_RING: m_Pointed.clear(); break;
        case COMMAND_STATE_TARGET:  // (a list of one attack isn't shown)
            if (!m_Pointed.empty()) {
                break;
            }
            [[fallthrough]];
        case COMMAND_STATE_WEAPON: {
            const CommandCursor* cursor = getWeaponCursor(command);
            if (cursor != nullptr && cursor->m_Index >= 0 && cursor->m_Index < cursor->m_Num) {
                m_Pointed = getName(command->m_Weapons[cursor->m_Index].m_Name);
                m_How = PORT_BATTLE_LOG_USES;
            }
            break;
        }
        case COMMAND_STATE_OPERATION: {
            const CommandCursor& cursor = isMario ? command->m_MarioOperation : command->m_PartyOperation;
            if (cursor.m_Index >= 0 && cursor.m_Index < cursor.m_Num) {
                m_Pointed = getName(command->m_Operations[cursor.m_Index].m_Name);
                m_How = getHow(command->m_Operations[cursor.m_Index].m_Kind);
            }
            break;
        }
        case COMMAND_STATE_DECIDED:
            if (!m_Pointed.empty()) {
                portBattleLogAddCommand(GetName(unit).c_str(), m_How, m_Pointed.c_str());
                m_Pointed.clear();
            }
            break;
        }
    }

    static s32 getHow(s32 operation) {
        switch (operation) {
        case seq::ACT_OPERATION_DEFEND: return PORT_BATTLE_LOG_DEFENDS;
        case seq::ACT_OPERATION_APPEAL: return PORT_BATTLE_LOG_APPEALS;
        case seq::ACT_OPERATION_ESCAPE: return PORT_BATTLE_LOG_RUNS;
        case seq::ACT_OPERATION_CHANGE: return PORT_BATTLE_LOG_CHANGES;
        case seq::ACT_OPERATION_NO_ACT: return PORT_BATTLE_LOG_WAITS;
        default: return PORT_BATTLE_LOG_USES;  // Charge and the like, by their names
        }
    }

    template <typename Text>
    static std::string getName(const Text& label) {
        return ToUtf8(pce::hud::GetGameText(reinterpret_cast<const char*>(&label)));
    }

    static const CommandCursor* getWeaponCursor(const CommandWork* command) {
        switch (command->m_ActKind) {
        case seq::ACTCLASS_JUMP: return &command->m_JumpCursor;
        case seq::ACTCLASS_HAMMER: return &command->m_HammerCursor;
        case seq::ACTCLASS_PARTY_TECH: return &command->m_PartyTechCursor;
        case seq::ACTCLASS_SUPER_ACTION: return &command->m_SuperActionCursor;
        case seq::ACTCLASS_ITEM: return &command->m_ItemCursor;
        default: return nullptr;
        }
    }

    void readUnit(s32 id) {
        BTLUNIT* unit = g_BattleWork->m_Units[id];
        if (unit == nullptr || (unit->m_Attribute & unit::UNITATTR_Corpse)) {
            m_Seen.erase(id);
            return;
        }
        Seen now;
        now.unit = unit;
        now.hp = unit->m_Hp;
        now.fp = unit->m_Fp;
        for (s32 status = 0; status < STATUS_DEAD; status++) {
            s32 power = 0;
            unit->getStatus(status, &now.turns[status], &power);
        }
        const Seen before = m_Seen[id];
        m_Seen[id] = now;
        if (before.unit != unit || unit->m_KindId == UNITKIND_MAPOBJ) {
            return;  // it has just come
        }
        const s32 hp = before.hp > 0 ? std::max(now.hp - before.hp, 0) : 0, fp = std::max(now.fp - before.fp, 0);
        if (hp > 0 || fp > 0) {
            portBattleLogAddRecover(unit, GetName(unit).c_str(), hp, fp);
        }
        // (the numbers of the statuses are the GameCube version's; one that is shrugged off comes from the game: resist)
        for (s32 status = 0; status < STATUS_DEAD && now.hp > 0; status++) {
            if (now.turns[status] != 0 && before.turns[status] == 0) {
                portBattleLogAddStatus(unit, GetName(unit).c_str(), status, status != STATUS_CHARGE ? now.turns[status] : 0, 1);
            }
        }
    }

    void readEnd() {
        const s32 step = BattleGetSeq(g_BattleWork, wld::btl::SEQ_END);
        if (m_IsOver || step < BTLSEQ_END_LOSE_FADE || step > BTLSEQ_END_CLEANUP) {
            return;
        }
        m_IsOver = true;
        portBattleLogAddEnd(step <= BTLSEQ_END_TIME_UP_FADE_WAIT                              ? END_LOST
                            : step >= BTLSEQ_END_WIN_START && step <= BTLSEQ_END_VICTORY_POSE_WAIT ? END_WON
                                                                                              : END_FLED);
    }

    bool m_IsNew = true, m_IsOver = false;
    s32 m_AttackUnitId = -1;
    s32 m_Actor = -1;  // the enemy whose attack was noted last
    std::string m_Pointed;
    s32 m_How = PORT_BATTLE_LOG_USES;
    std::map<s32, Seen> m_Seen;
};

Log s_Log;
pce::hud::Updater s_Updater([] { s_Log.update(); });
PageEntry s_Page({[] { return s_IsOn.IsOn(); }, 1, "BATTLE_INFO_LOG_HEAD", [] { return "BATTLE_INFO_LOG_HELP"; },
                  [] { return "ICON_ID_BATTLE_MONOSIRI_OPEN"; }, [] { s_IsAsked = true; }});

}  // namespace

void NoteResisted(BTLUNIT* unit, s32 status) { s_Log.resist(unit, status); }

}  // namespace battle_info

void pce_BattleHit(BTLUNIT* attacker, BTLUNIT* target, s32 damage, s32 fpDamage, u32 result) {
    pce::fights::NoteHit(attacker, target, std::min(damage, battle_info::HIT_MAX));
    battle_info::s_Log.hit(attacker, target, damage, fpDamage, result);
}

extern "C" {

int gPortBattleLogReader = 0;

int portBattleLogOpenAsked(void) {
    const int isAsked = battle_info::s_IsAsked ? 1 : 0;
    battle_info::s_IsAsked = false;
    return isAsked;
}

}  // extern "C"

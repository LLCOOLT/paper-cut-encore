// This game's half of features/gc_scripts/pm64_host.h: what the battle moves of Paper Mario 64's partners ask of a battle here.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "../gc_scripts/pm64_host.h"
#include "../gc_scripts/team_host.h"
#include "eft/manager.h"
#include "encore/feature_events.h"
#include "encore/linked_fights.h"
#include "framework/kit.h"
#include "gc_scripts.h"
#include "linked_members.h"
#include "linked_record.h"
#include "port/pm64_sfx.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/effect.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"

using namespace wld::btl;
using math::Vec3;
using wld::btl::unit::BTLUNIT;

namespace {

bool IsInBattle() { return g_BattleWork != nullptr && g_BattleWork->m_Active; }
BTLUNIT* FindUnit(int index) { return IsInBattle() ? g_BattleWork->getUnit(index) : nullptr; }

std::map<int, effect::EffectHandle>& GetEffects() {
    static auto& s_Effects = *new std::map<int, effect::EffectHandle>();
    return s_Effects;
}

// The mash meter of Paper Mario 64: how much a frame takes away depends on how full it is.
bool s_HasMeter = false;
bool s_IsStylish = false;  // the press of a move of theirs is counted here

void StepMeter() {
    ACWork* const ac = IsInBattle() ? g_BattleWork->m_AC : nullptr;
    if (ac == nullptr || ac->m_MainFunc == nullptr) {
        s_HasMeter = false;
    }
    if (s_HasMeter) {
        static const f32 DRAIN[5] = {0.0f, 0.125f, 0.25f, 0.375f, 0.375f};
        ac->m_RepeatLvDecay = DRAIN[std::clamp(static_cast<int>(ac->m_RepeatLvGauge / 20.0f), 0, 4)];
    }
}

/** Counts the frames of the Stylish press; nobody waits for it in this game's own way. */
void StepStylish() {
    ACWork* const ac = IsInBattle() ? g_BattleWork->m_AC : nullptr;
    if (s_IsStylish && ac != nullptr && ac->m_AcrobatActive) {
        BattleAcrobatMain();
    } else {
        s_IsStylish = false;
    }
}

bool IsLinkedPartner(const BTLUNIT* unit) {
    return unit->m_KindId == UNITKIND_PARTY && linked::GetWornPm64(g_BattleWork->getPartyId(unit->m_Kind)) != 0;
}

/**
 * The game chooses between see-through and solid only when a pose changes. A partner whose last pose began within a fade
 * would stay at half strength after it.
 */
void EndFades() {
    for (int i = 0; i < UNIT_MAX; ++i) {
        BTLUNIT* const unit = FindUnit(i);
        s32 turn = 0, power = 0;
        if (unit == nullptr || !IsLinkedPartner(unit)) {
            continue;
        }
        unit->getStatus(STATUS_TRANS, &turn, &power);
        for (wld::btl::unit::UNITPARTS* parts = turn == 0 ? unit->m_Parts : nullptr; parts != nullptr; parts = parts->m_Next) {
            if (parts->m_DispMode == wld::btl::unit::PARTS_DISP_MODE_TRANS && parts->m_Alpha == 0xff) {
                parts->m_DispMode = wld::btl::unit::PARTS_DISP_MODE_NORMAL;
            }
        }
    }
}

pce::features::EachFrame s_Frame([] {
    static bool s_WasBattle = false;
    const bool isBattle = IsInBattle();
    if (s_WasBattle != isBattle) {
        GetEffects().clear();
        s_WasBattle = isBattle;
    }
    if (isBattle) {
        StepMeter();
        StepStylish();
        EndFades();
    }
    pm64MovesStep();
});

// The GameCube game's sounds of the partners whose places they take, by what they are here.
const char* const SOUNDS[][2] = {
    {"SFX_ENM_HANNYA_CHARGE1", "SE_BTL_HANN_Charge"},
    {"SFX_ENM_HANNYA_MOVE1", "SE_BTL_HANN_Attack"},
    {"SFX_ENM_HANNYA_MOVE2", "SE_BTL_HANN_Move"},
    {"SFX_ENM_HANNYA_MOVE3", "SE_BTL_HANN_Stop"},
    {"SFX_AUDIENCE_TELESA_INVISIBLE1", "SE_TRS_Move"},
    {"SFX_AUDIENCE_THROW_OBJECT1", "SE_YOSB_MiniEgg_Throw"},
    {"SFX_BTL_CHUCHURINA_ATTACK1", "SE_TYUR_BTL_Slap_Success_Lv1"},
    {"SFX_BTL_CHUCHURINA_ATTACK2", "SE_TYUR_BTL_Slap_Success_Lv2"},
    {"SFX_BTL_CLAUD_BREATH1", "SE_CLDA_BTL_Blow_Success_1"},
    {"SFX_BTL_CLAUD_HIDE2", "SE_CLDA_BTL_Yoke_Smoke"},
    {"SFX_BTL_DAMAGE_BIRIBIRI1", "SE_EFF_Electric"},
    {"SFX_BTL_KURI_ATTACK2", "SE_KURS_BTL_JumpAttack"},
    {"SFX_BTL_NOKO_ATTACK1", "SE_NOKT_Shell_In_Roll"},
    {"SFX_BTL_NOKO_ATTACK2", "SE_NOKT_Shell_Attack"},
    {"SFX_BTL_NOKO_IPPATSU1", "SE_NOKT_Shell_In_Roll"},
    {"SFX_BTL_NOKO_IPPATSU2", "SE_NOKT_BTL_TsuranukiShell_Attack"},
    {"SFX_BTL_NOKO_SHUBIBIN2", "SE_NOKT_ShubibinShell_Attack"},
    {"SFX_BTL_THUNDERS_ATTACK1", "SE_BOMB_Fuse3"},
    {"SFX_BTL_THUNDERS_ATTACK2", "SE_BOMB_BTL_Baku_Success"},
    {"SFX_BTL_THUNDERS_ATTACK3", "SE_BOMB_BTL_Sugo_Success"},
    {"SFX_BTL_VIVIAN_ATTACK1", "SE_VVA_BTL_Kage_Ground_In"},
    {"SFX_BTL_VIVIAN_ATTACK2", "SE_VVA_BTL_Kage_Move"},
    {"SFX_BTL_VIVIAN_ATTACK3", "SE_VVA_BTL_AttackC1"},
    {"SFX_BTL_VIVIAN_ATTACK4", "SE_VVA_BTL_Attack_Punch"},
    {"SFX_BTL_VIVIAN_MAGIC1", "SE_VVA_BTL_Fire_Magic"},
    {"SFX_BTL_YOSHI_ATTACK1", "SE_YOSB_HipDrop_Rolling"},
    {"SFX_BTL_CHURINA_CONFUSE1", "SE_TYUR_BTL_Confuse_Attack"},
    {"SFX_BTL_CHURINA_CONFUSE1_2", "SE_TYUR_BTL_Confuse_Alter"},
    {"SFX_BTL_CHURINA_CONFUSE_JUMP1", "SE_TYUR_BTL_Somersault"},
    {"SFX_BTL_VIVIAN_SHADOW1_2", "SE_VVA_BTL_Kage_Move"},
    {"SFX_BTL_ACROBAT_MISS1", "SE_BTL_CMN_Miss"},
    {"SFX_BTL_ATTACK_MISS3", "SE_BTL_CMN_Miss"},
    {"SFX_BTL_CLAUD_ATTACK1", "SE_CLDA_BTL_Press_Jump"},
    {"SFX_BTL_CLAUD_ATTACK2", "SE_CLDA_BTL_Press_Success_Attack"},
    {"SFX_BTL_CLAUD_BREATH3", "SE_CLDA_BTL_Blow_Success_2"},
    {"SFX_BTL_JUMP_KURURIN1", "SE_BTL_CMN_Badge_Tatsumaki_Jump"},
    {"SFX_BTL_KURI_ATTACK1", "SE_KURS_BTL_JumpAttack"},
    {"SFX_BTL_MARIO_HAMMER_FIRE4", "SE_BTL_CMN_Badge_FireNaguri_Hit"},
    {"SFX_BTL_THUNDERS_ATTACK4", "SE_BOMB_BTL_Sugo_Success"},
    {"SFX_BTL_THUNDERS_DOWN1", "SE_BOMB_BTL_Jige_Landing"},
    {"SFX_CONDITION_CHARGE1", "SE_EFF_Charge"},
    {"SFX_ITEM_FIRE_FLOWER1", "SE_BTL_CMN_Item_Fireflower"},
    {"SFX_MARIO_APPEAL1", "V_BTL_MAR_Pause1"},
    {"SFX_MARIO_HAMMER_HIT_GROUND1", "SE_BTL_CMN_Badge_Jishin_Quake_Miss"},
    {"SFX_MARIO_HAMMER_SWING1", "SE_BTL_CMN_Badge_Jishin_Swing"},
    {"SFX_MARIO_HAMMER_ULTRAQUAKE1", "SE_BTL_CMN_Badge_Jishin_Quake_Success"},
    {"SFX_PARTY_BATTLE_LANDING1", "SE_CLDA_BTL_Press_Success_Landing"},
    {"SFX_VOICE_MARIO_BATTLE_JUMP1", "V_BTL_MAR_Jump"},
    {"SFX_VOICE_MARIO_LAND_DAMAGE1", "SE_MAR_Damage_Normal"},
    {"SFX_VOICE_MARIO_POWER2", "V_BTL_MAR_Hammer_Charge"},
    {"SFX_ITEM_HORROR1", "SE_TRSAT_Scare_Surprise"},
    {"SFX_MARIO_FALL_WATER1", "SE_EFF_CMN_WaterSplash_S_In_1"},
    {"SFX_PARTY_BATTLE_JUMP1", "SE_KURS_Jump"},
    {"SFX_STG4_TELESA_APPEAR1", "SE_TRS_Appear"},
};

}  // namespace

// The game sends only Mario, and Vivian with him, to the event of the hidden. Bow is hidden alone by then, and Vivian's
// event isn't hers. The move waits for this count and brings her back (pm64BowRestWait).
bool pce_LosesTurnHidden(BTLUNIT* unit) {
    const s32 VEIL_TURNS = 4;
    if (!IsLinkedPartner(unit) || !(unit->m_Attribute & unit::UNITATTR_Hide)) {
        return false;
    }
    const s32 turns = unit->m_UnitWork[VEIL_TURNS].getInt();
    if (turns > 0) {
        unit->m_UnitWork[VEIL_TURNS] = unit::UnitWork(turns - 1);
    }
    return true;
}

extern "C" {

int pm64HostRank(int place) {
    return place >= 1 && place <= 7 && pouch::g_PouchData != nullptr ? std::clamp<int>(pouch::g_PouchData->party[place].lv, 0, 2) : 0;
}

int pm64HostGetWeapon(const char* name, GcWeapon* out) { return gcHostGetWeapon((std::string("PARTY_WEAPON_") + name).c_str(), out); }
int gcHostGetWeapon(const char* name, GcWeapon* out) {
    const data::WEAPON* w = data::GetWeapon(name);
    // A badge's attack, by the badge's name.
    for (u32 i = 0; w == nullptr && strncmp(name, "ITEM_BADGE_", 11) == 0 && i < data::g_WeaponTable.m_Count; i++) {
        const data::WEAPON* const other = data::g_WeaponTable.m_Sorted[i]->m_Data;
        w = other != nullptr && other->m_ItemId != nullptr && strcmp(other->m_ItemId, name) == 0 ? other : nullptr;
    }
    if (w == nullptr) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->name = w->m_MsgName, out->description = w->m_MsgExplain, out->help = w->m_MsgAc;
    out->accuracy = w->m_Accuracy, out->fp = w->m_ItemValue, out->sp = w->m_SpCost, out->bingo = w->m_BingoRate;
    out->superguards = w->m_CounterAllowed, out->element = static_cast<int>(w->m_Element), out->pattern = w->m_DamagePattern;
    out->level = w->m_ActionLv;
    out->hasPower = w->m_DamageFunction != nullptr, out->hasFpPower = w->m_FPDamageFunction != nullptr;
    out->isPartyPower = out->hasPower && strcmp(w->m_DamageFunction, "weaponGetPowerFromPartyAttackLv") == 0;
    for (int i = 0; i < 8; i++) {
        out->power[i] = static_cast<int>(w->m_RawPower[i]);
    }
    out->fpPower[0] = static_cast<int>(w->m_FPRawPower);
    out->targets = w->m_TargetFlags, out->reach = w->m_AttackFlags, out->special = w->m_SpecialFlags;
    out->resists = w->m_CounterResistFlags, out->choice = w->m_ChoiceFlags;
    for (int i = 0; i < 4; i++) {
        out->stage[i] = w->m_StageEffectRates[i];
    }
    out->stage[7] = w->m_FallFrameRate, out->stage[8] = w->m_ObjectFallRate;
    // Of the statuses the scripts keep only these two.
    out->dizzy[0] = w->m_GuruguruRate, out->dizzy[1] = w->m_GuruguruTurn;
    out->gale = w->m_BlowRate;
    return 1;
}

int pm64HostEffect(const char* name, float x, float y, float z, float scale) {
    if (!IsInBattle()) {
        return 0;
    }
    static int s_Next = 0;
    const effect::EffectHandle handle =
        effect::Entry(g_BattleWork->m_EffectManager, "", name, Vec3(x, y, z) * wld::btl::ui::g_DispScale, scale, Vec3(0.0f, 0.0f, 0.0f));
    if (handle.get() == nullptr) {
        return 0;
    }
    auto& effects = GetEffects();
    for (auto it = effects.begin(); it != effects.end();) {
        it = it->second.get() == nullptr ? effects.erase(it) : std::next(it);
    }
    s_Next = s_Next % 1000000 + 1;
    effects[s_Next] = handle;
    return s_Next;
}
void pm64HostEffectMove(int id, float x, float y, float z) {
    const auto found = GetEffects().find(id);
    effect::Effect* const effect = found != GetEffects().end() ? found->second.get() : nullptr;
    if (effect != nullptr) {
        effect->m_Position = Vec3(x, y, z) * wld::btl::ui::g_DispScale;
    }
}
void pm64HostEffectStop(int id) {
    const auto found = GetEffects().find(id);
    if (found == GetEffects().end()) {
        return;
    }
    effect::Effect* const effect = found->second.get();
    if (effect != nullptr && effect->m_Handle.isValid()) {
        eft::g_Manager->fadeEffect(effect->m_Handle.m_Effect);
        effect->m_Handle.m_Effect = nullptr;
    }
    GetEffects().erase(found);
}

void pm64HostSound(const char* name) {
    if (name == nullptr || !IsInBattle()) {
        return;
    }
    const char* const bar = strchr(name, '|');
    if (bar != nullptr && portPm64SfxReady() && portPm64SfxPlayName(std::string(name, bar).c_str(), 100) != 0) {
        linked::NoteRecorded(std::string(name, bar).c_str());
        return;
    }
    const char* const own = bar != nullptr ? bar + 1 : name;
    if (const unsigned id = portPm64SfxReady() ? portPm64SfxNow(own) : 0) {
        portPm64SfxPlay(id, 100);
        linked::NoteRecorded((std::string(own) + " " + std::to_string(id)).c_str());
        return;
    }
    BTLUNIT* const party = g_BattleWork->getParty();
    BTLUNIT* const unit = party != nullptr ? party : g_BattleWork->getMario();  // (Luigi may have the partner's place)
    for (const auto& sound : SOUNDS) {
        if (unit != nullptr && strcmp(sound[0], own) == 0) {
            unit->playSe(sound[1], 0.0f, 1.0f, 1.0f);
            return;
        }
    }
}

int pm64HostIsHeld(unsigned buttons) { return (g_BtlPads[0].m_Hold[0] & buttons) != 0; }
int pm64HostGetDifficulty(void) { return IsInBattle() ? g_BattleWork->m_AC->m_Difficulty : 3; }
void pm64HostSetMeter(int frames, float press) {
    if (IsInBattle()) {
        ACWork* const ac = g_BattleWork->m_AC;
        ac->m_RepeatLvTimeLeft = static_cast<f32>(frames);
        ac->m_RepeatLvFillBase = std::max(1, static_cast<int>(lroundf(press / 0.4f)));  // (the game counts 0.4 of it)
        s_HasMeter = true;
        StepMeter();
    }
}
int pm64HostGetTurn(void) { return IsInBattle() ? static_cast<int>(g_BattleWork->m_TurnCount) : 0; }

void pm64HostStylishStart(int unit, int start, int end, int frames, int early) {
    if (!IsInBattle()) {
        return;
    }
    ACWork* const ac = g_BattleWork->m_AC;
    pce_WidenStylishMove(unit, &start, &end, frames);
    ac->m_AcrobatFrame = 0.0f;
    ac->m_AcrobatStart = start;
    ac->m_AcrobatEnd = end;
    ac->m_AcrobatFrameMax = frames;
    ac->m_AcrobatUnit = unit;
    ac->m_AcrobatResult = 0;
    ac->m_AcrobatNgFrame = early;
    ac->m_AcrobatActive = true;
    s_IsStylish = true;
}
int pm64HostIsStylishDecided(void) { return !IsInBattle() || !g_BattleWork->m_AC->m_AcrobatActive; }

void pm64HostGetHitPosition(int index, int part, float* place) {
    BTLUNIT* const unit = FindUnit(index);
    unit::UNITPARTS* const parts = unit != nullptr ? part >= 0 ? unit->getParts(part) : unit->findBodyParts() : nullptr;
    const Vec3 at = parts != nullptr ? unit->getHitPos(parts) : Vec3(0.0f, 0.0f, 0.0f);
    place[0] = at.get_x(), place[1] = at.get_y(), place[2] = at.get_z();
}
void pm64HostSetStatuses(int attacker, int target, int part, const void* weapon) {
    BTLUNIT* const from = FindUnit(attacker);
    BTLUNIT* const unit = FindUnit(target);
    const data::WEAPON* const own = gc_scripts::GetWeapon(weapon);
    unit::UNITPARTS* const parts = unit != nullptr ? unit->getParts(part) : nullptr;
    if (from != nullptr && parts != nullptr && own != nullptr) {
        BattleSetStatusDamageFromWeapon(from, unit, parts, const_cast<data::WEAPON*>(own), 0x100);
    }
}
}

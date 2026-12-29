// Enemies of the linked games in this game's battles. In a fight that the settings pick, every enemy with a cousin in the other
// game is that cousin: one of the enemy maker's versions of the game's enemy, drawn from the linked ROM or disc and called by its
// name there. It moves and fights as this game's does.
// Paper Mario 64's (port/pm64_enemy.h, pm64_foes.h) have that game's HP and attack, made to fit the chapter, and come to the
// story and to the modes; on the field the enemy that brings such a fight looks like its first cousin already. Super Paper
// Mario's (port/spm_foes.h) keep this game's numbers and come to half of the modes' fights.
// Its newcomers (port/pm64_enemy.h: a Groove Guy, a Clubba..) have no cousin here. In the modes, as deep as their page in the Tattle
// Log says, they take the place of an enemy that gets about as they do; those that were never met come first, so that all can be.
// Sticker Star's looks (port/ss_looks.h) are looks only: every other enemy that has a cousin there is drawn as it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "battle_kit/battle_kit.h"
#include "coop/coop.h"
#include "encore/linked.h"
#include "enemy_maker/enemy_maker.h"
#include "fights_numbers.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "linked_enemies.h"
#include "linked_face_icon.h"
#include "linked_figure.h"
#include "linked_members.h"
#include "linked_sprite.h"
#include "pm64_guests/pm64_guests.h"
#include "port/enemy_variant.h"
#include "port/gc_numbers.h"
#include "port/labs.h"
#include "port/lua_mods.h"
#include "port/modes.h"
#include "port/pit1000.h"
#include "port/pm64_enemy.h"
#include "port/pm64_music.h"
#include "port/pm64_enemy_list.h"
#include "port/pm64_enemy_rows.h"
#include "port/pm64_foes.h"
#include "port/postgame.h"
#include "port/raid.h"
#include "port/spm_foes.h"
#include "port/spm_stage.h"
#include "port/ss_looks.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "remix/remix.h"
#include "text_tags.h"
#include "ui/hud/monosiri.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/battle_set_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace linked {
namespace {

using namespace pce;
using wld::btl::g_BattleWork;
using wld::fld::npc::Npc;

const u32 ARRANGED = wld::btl::BATTLESET_FLAG_NO_ESCAPE | wld::btl::BATTLESET_FLAG_LOSS_ALLOWED | wld::btl::BATTLESET_FLAG_PLAYER_NO_ENTRY |
                     wld::btl::BATTLESET_FLAG_NO_JUMP | wld::btl::BATTLESET_FLAG_NO_HAMMER | wld::btl::BATTLESET_FLAG_NO_CHANGE_PARTY |
                     wld::btl::BATTLESET_FLAG_BOSS;

/** One that came as a cousin: its place in Paper Mario 64's list or in Super Paper Mario's, the other -1. The newcomers come after the list. */
struct Cousin {
    int pm64 = -1, spm = -1;
    int scale = 100;  // of a newcomer's power
};

/** In the place of which enemies a newcomer comes: those that walk, for the Medi Guy those that fly. */
const int WALKERS[] = {GC_UNIT_GOOMBA, GC_UNIT_SPIKY_GOOMBA, GC_UNIT_HYPER_GOOMBA, GC_UNIT_HYPER_SPIKY_GOOMBA, GC_UNIT_GLOOMBA, GC_UNIT_SPIKY_GLOOMBA,
                       GC_UNIT_KOOPA_TROOPA, GC_UNIT_KP_KOOPA, GC_UNIT_DARK_KOOPA, GC_UNIT_DULL_BONES, GC_UNIT_RED_BONES, GC_UNIT_DRY_BONES, GC_UNIT_DARK_BONES,
                       GC_UNIT_BANDIT, GC_UNIT_BIG_BANDIT, GC_UNIT_BADGE_BANDIT, GC_UNIT_KOOPATROL, GC_UNIT_DARK_KOOPATROL};
/** Of those, the ones that hurt whoever jumps on them, as only the Pyro Guy does. */
const int SPIKED[] = {GC_UNIT_SPIKY_GOOMBA, GC_UNIT_HYPER_SPIKY_GOOMBA, GC_UNIT_SPIKY_GLOOMBA, GC_UNIT_KOOPATROL, GC_UNIT_DARK_KOOPATROL};
const int FLYERS[] = {GC_UNIT_PARAGOOMBA, GC_UNIT_HYPER_PARAGOOMBA, GC_UNIT_PARAGLOOMBA, GC_UNIT_PARATROOPA, GC_UNIT_KP_PARATROOPA, GC_UNIT_DARK_PARATROOPA,
                      GC_UNIT_SWOOPER, GC_UNIT_SWAMPIRE};
template <size_t N> bool Has(const int (&numbers)[N], int number) {
    for (const int one : numbers) {
        if (one == number) {
            return true;
        }
    }
    return false;
}
/** Those of this battle, by the game's number of their kind. */
std::map<int, Cousin> s_Here;
bool s_IsPrepared = false;  // for the battle that is on
bool s_IsArmed = false;     // these versions are of this file, not of a mode or of the player's

unsigned Hash(unsigned hash, const char* text) {
    for (; *text != '\0'; text++) {
        hash = (hash ^ static_cast<unsigned char>(*text)) * 16777619u;
    }
    return hash;
}

const char* GetMap() { return pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : ""; }

bool IsPit() { return strncmp(GetMap(), "jon", 3) == 0; }
/** Master Quest's fights are a mode's, unless the story's setting is on: then they go by that. */
bool IsMasterQuest() { return remix::IsMasterQuest() && GetSetting("pm64_story_enemies", 0, 0, 2) == 0 && portPm64FoesChapter(GetMap()) >= 0; }
/** A mode's battle: one of the framework's, or the Pit's. */
bool IsMode() { return features::IsModeOn() || IsPit() || IsMasterQuest(); }

/** The chapter that a fight of the mode which is on is as hard as, by how far one is in it; -1: it goes by something else. */
int GetModeDepth() {
    const int LAST = 8;
    if (portRaidActive()) {
        return LAST;  // a boss from after the story for a full party
    }
    if (portTowerActive()) {
        return 1 + std::clamp(portTowerFloor(), 1, 30) * 7 / 30;
    }
    if (portPit1000Active()) {
        return portPit1000Floor() > 100 ? LAST : 1 + std::max(portPit1000Floor(), 1) * 7 / 100;
    }
    const PortModeStatus* const status = portModeStatus();
    if (status->mode == PORT_MODE_ENDLESS_PIT && !status->finished) {
        return std::min(3 + status->step / 3, LAST);  // the Glitz Pit's rounds, from the third chapter's league up
    }
    if (status->mode == PORT_MODE_BOSS_RUSH && !status->finished && status->steps > 0) {
        return 1 + 7 * status->step / status->steps;  // in the story's order
    }
    return -1;
}

/** The chapter that a fight here is as hard as. */
int GetDepth() {
    if (pm64_guests::IsRoguelikeFloorActive()) {
        return pm64_guests::GetRoguelikeFloorChapter();
    }
    if (const int depth = GetModeDepth(); depth >= 0) {
        return depth;
    }
    if (IsPit() && pouch::g_Switch != nullptr) {
        return 1 + (pouch::g_Switch->getGsw("GSW_JON_FLOOR") + 1) * 7 / 100;  // (the game counts from 0)
    }
    return !IsMode() || (IsMasterQuest() && !features::IsModeOn()) ? portPm64FoesChapter(GetMap()) : portPm64DepthOfLevel(pouch::g_PouchData->level);
}

/**
 * The fight was put together by the battle kit, whose modes may bring changed enemies of their own: the player's choice in the
 * battle maker, say. Those stay as they are.
 */
bool IsArranged(const wld::btl::BattleSetData& set) {
    const auto* const group = reinterpret_cast<const wld::btl::data::BattleGroupData*>(set.m_Group);
    const std::string name = group->name != nullptr ? group->name : "";
    return name.size() > 4 && name.compare(name.size() - 4, 4, "_own") == 0;
}

/** A Lua mod asks for them itself: how many of a hundred fights are theirs; 0: none does. */
int GetModsShare() {
    int quarters = 0;
    return portLuaRule("pm64_enemies", &quarters) != 0 ? 25 * std::clamp(quarters, 0, 4) : 0;
}

/** The modes' settings give this fight to them. */
bool IsModesShare(unsigned hash) {
    unsigned mixed = hash ^ hash >> 16;
    mixed *= 0x7feb352du;
    mixed ^= mixed >> 15;
    if (const int share = GetModsShare(); share > 0) {
        return static_cast<int>(mixed % 100u) < share;
    }
    return GetSetting("pm64_enemies", 0, 0, 1) != 0 && static_cast<int>(mixed % 100u) < 25 * (GetSetting("pm64_enemies_mix", 1, 0, 3) + 1);
}

/** The battle is one for the cousins. `seed` is the same for the enemy on the field and for its battle. */
bool IsPicked(const wld::btl::BattleSetData& set, unsigned* seed) {
    if (set.m_Group == nullptr || portPm64Linked() == PM64_NONE) {
        return false;
    }
    const char* const map = GetMap();
    const unsigned hash = Hash(Hash(2166136261u, map), set.m_Name);
    *seed = hash;
    if (pm64_guests::IsRoguelikeFloorActive()) {  // (that floor is theirs, whoever put the fight together)
        return true;
    }
    if (IsArranged(set)) {
        return false;
    }
    if (IsMode()) {
        if (IsMasterQuest() && !features::IsModeOn() && (set.m_Flags & ARRANGED) != 0) {
            return false;
        }
        return IsModesShare(hash);
    }
    const int story = GetSetting("pm64_story_enemies", 0, 0, 2);
    if ((set.m_Flags & ARRANGED) != 0 || portPm64FoesChapter(map) < 0) {
        return false;
    }
    if (GetModsShare() > 0) {
        return IsModesShare(hash);
    }
    if (story == 0) {
        // Somebody plays the enemies: that is a mode too, with as many of theirs as the modes have.
        return coop::GetDungeonMaster() > 0 && IsModesShare(hash);
    }
    const bool isBowsers = strncmp(map, "las", 3) == 0 || strncmp(map, "kpa", 3) == 0;
    if (portLabOn("pm64_integration") && GetSetting("pm64_foes_fit", 1, 0, 1) != 0 && !isBowsers) {
        return false;
    }
    return story == 2 || hash % 5u < 2u;
}

/** The newcomer that takes the place of the enemy with this number, -1: none. */
int PickNewcomer(int number, unsigned seed) {
    seed = (seed ^ static_cast<unsigned>(number)) * 2654435761u;
    seed ^= seed >> 15;
    const bool isWalker = Has(WALKERS, number);
    if (!isWalker && !Has(FLYERS, number)) {
        return -1;
    }
    std::vector<int> here, isNew;
    for (int i = 0; i < portPm64NewcomerCount(); i++) {
        const char* const name = portPm64NewcomerEnglish(i);
        if (Has(SPIKED, number) && strcmp(name, "Pyro Guy") != 0) {
            continue;
        }
        if ((strcmp(name, "Medi Guy") != 0) == isWalker && portPm64NewcomerHome(i) - 2 <= GetDepth()) {
            (portPm64NewcomerSeen(i) ? here : isNew).push_back(PORT_PM64_ENEMIES + i);
        }
    }
    if (isNew.empty() && seed % 2 != 0) {
        return -1;  // (half of the places are left to the cousins)
    }
    const std::vector<int>& from = isNew.empty() ? here : isNew;
    return from.empty() ? -1 : from[(seed >> 8) % from.size()];
}

/** The cousin of the enemy of this kind ("UNITKIND_.."), -1: none. */
int GetCousin(const char* kind, bool isMode, unsigned seed, int* number) {
    *number = kind != nullptr ? pce::fights::GetKindNumber(kit::GetKindLabel(kind)) : 0;
    if (*number <= 0) {
        return -1;
    }
    const int newcomer = isMode ? PickNewcomer(*number, seed) : -1;
    const int cousin = newcomer >= 0 ? newcomer : portPm64CousinOf(*number, isMode, seed >> 16);
    int isOnly = 0;
    if (cousin >= 0 || GetModsShare() == 0 || portLuaRule("pm64_only", &isOnly) == 0 || isOnly == 0) {
        return cousin;
    }
    // The mod wants nobody else in these fights: one without a cousin gives its place to a newcomer, who has moves of its own.
    std::vector<int> near;
    int lowest = -1;
    for (int i = 0; i < portPm64NewcomerCount(); i++) {
        if (strcmp(portPm64NewcomerEnglish(i), "Medi Guy") == 0) {
            continue;  // (it flies)
        }
        lowest = lowest < 0 || portPm64NewcomerHome(i) < portPm64NewcomerHome(lowest) ? i : lowest;
        if (portPm64NewcomerHome(i) - 2 <= GetDepth()) {
            near.push_back(i);
        }
    }
    return near.empty() ? (lowest < 0 ? -1 : PORT_PM64_ENEMIES + lowest)
                        : PORT_PM64_ENEMIES + near[((seed ^ static_cast<unsigned>(*number)) >> 8) % near.size()];
}

/** A newcomer with the HP and the attack that suit the chapter, for the enemy with this number. */
bool SetNewcomer(int index, int number, int chapter, PortEnemyVariant* foe, int* scale, char* tattle, int size) {
    Newcomer newcomer;
    if (!GetNewcomer(portPm64NewcomerEnglish(index - PORT_PM64_ENEMIES), &newcomer)) {
        return false;
    }
    // It has moves of its own (linked_fights.cpp), whose power is that game's: nothing is added to the hits of the enemy here.
    *scale = newcomer.attack > 0 ? portPm64FoeScale(newcomer.attack, newcomer.home, chapter, 1) * 100 / newcomer.attack : 100;
    portEnemyVariantInit(foe, number);
    foe->hpPercent = 0;
    foe->hpAdd = portPm64FoeScale(newcomer.hp, newcomer.home, chapter, 0);
    portPm64NewcomerName(index - PORT_PM64_ENEMIES, foe->name, sizeof(foe->name));
    portPm64NewcomerTattle(index - PORT_PM64_ENEMIES, 1, tattle, size);
    return true;
}

/** Three lines to a page of the message window. */
std::string GetPages(const char* text) {
    std::string pages;
    int lines = 0;
    for (; *text != '\0'; text++) {
        if (*text == '\n' && ++lines % 3 == 0) {
            pages += "\n<k>\n<p>\n";
        } else {
            pages += *text;
        }
    }
    return pages;
}

/** The enemy `label`'s name and Tattle in this battle. */
void SetTexts(int number, const char* kind, const char* name, const char* tattle) {
    ReplaceText(std::string("btl_un_") + enemy_maker::GetKindTag(number), paper_cut::ToGameText(name));
    // (the group names him in Japanese; the Tattles have the name between "ENEMY_" and "_BASIC_PARAM")
    const auto* const fixed = wld::btl::data::g_UnitFixDataTable.Find(kind);
    std::string id = fixed != nullptr && fixed->m_BasicParam != nullptr ? fixed->m_BasicParam : "";
    id = "UNITKIND_" + id.substr(0, id.find("_BASIC_PARAM"));
    const auto* const data = ui::hud::GetMonosiriData(id.c_str());
    if (tattle[0] != '\0' && data != nullptr && data->tattle != nullptr) {
        ReplaceText(data->tattle, paper_cut::ToGameText(GetPages(tattle).c_str()));
    }
}

/** The kinds of a fight, and those that one of them calls into it later: a Lakitu throws Spinies. */
std::vector<const char*> GetKinds(const wld::btl::BattleSetData& set) {
    static const struct {
        int caller;
        const char* called;
    } CALLS[] = {{GC_UNIT_LAKITU, "トゲゾー"}, {GC_UNIT_DARK_LAKITU, "ハイパートゲゾー"}, {GC_UNIT_BILL_BLASTER, "キラー"}, {GC_UNIT_BOMBSHELL_BILL_BLASTER, "スーパーキラー"}};
    std::vector<const char*> kinds;
    const auto* const group = reinterpret_cast<const wld::btl::data::BattleGroupData*>(set.m_Group);
    for (s32 i = 0; group != nullptr && i < group->unitNum; i++) {
        if (group->units[i].kindName != nullptr) {
            kinds.push_back(group->units[i].kindName);
        }
    }
    for (size_t i = 0, own = kinds.size(); i < own; i++) {
        const int number = pce::fights::GetKindNumber(kit::GetKindLabel(kinds[i]));
        for (const auto& call : CALLS) {
            if (call.caller == number) {
                kinds.push_back(call.called);
            }
        }
    }
    return kinds;
}

/** An enemy of the fight is changed already: by the mode, by the player or as one of the other game's. */
bool IsChanged(const std::vector<PortEnemyVariant>& foes, int number) {
    return s_Here.count(number) != 0 || std::any_of(foes.begin(), foes.end(), [number](const PortEnemyVariant& foe) { return foe.baseKind == number; });
}

/** Super Paper Mario's for a fight of a mode, beside Paper Mario 64's where those have no cousin. */
void AddSpmFoes(const wld::btl::BattleSetData& set, std::vector<PortEnemyVariant>* foes) {
    static unsigned s_Fights = 0;
    if (set.m_Group == nullptr || !portSpmFoesOn() || !IsMode() || IsArranged(set)) {
        return;
    }
    unsigned seed = Hash(Hash(2166136261u, GetMap()), set.m_Name) + ++s_Fights * 2654435761u;
    seed ^= seed >> 15;
    if (!portSpmFoesPick(seed)) {
        return;
    }
    for (const char* const name : GetKinds(set)) {
        seed = seed * 1103515245u + 12345u;
        const int number = pce::fights::GetKindNumber(kit::GetKindLabel(name));
        const int cousin = number > 0 && !IsChanged(*foes, number) ? portSpmFoeFor(number, seed >> 16) : -1;
        if (cousin < 0) {
            continue;
        }
        PortEnemyVariant foe;
        portEnemyVariantInit(&foe, number);
        portSpmFoeTwist(cousin, &foe.attack, &foe.defense);
        foe.spm = cousin + 1;
        foe.move = portSpmFoeMove(cousin);
        portSpmFoeName(cousin, foe.name, sizeof(foe.name));
        const auto* const kind = wld::btl::data::g_UnitFixDataTable.Find(name);
        const auto* const data = kind != nullptr ? wld::btl::data::g_UnitDataTable.Find(kind->m_BasicParam) : nullptr;
        portSpmFoeTattle(cousin, data != nullptr ? data->m_MaxHp : -1, portSpmFoeAttack(cousin) + foe.attack, foe.tattle, sizeof(foe.tattle));
        foes->push_back(foe);
        s_Here[number].spm = cousin;
        SetTexts(number, name, foe.name, foe.tattle);
    }
}

/** The enemies of a mode or of the player's own making that are one of a linked game's. */
void AddMade(const wld::btl::BattleSetData& set) {
    const auto* const group = reinterpret_cast<const wld::btl::data::BattleGroupData*>(set.m_Group);
    for (const PortEnemyVariant& foe : enemy_maker::GetCounted()) {
        const bool isPm64 = foe.pm64 > 0 && portPm64Linked() != PM64_NONE;
        if ((!isPm64 && foe.spm <= 0) || s_Here.count(foe.baseKind) != 0) {
            continue;
        }
        s_Here[foe.baseKind].pm64 = isPm64 ? foe.pm64 - 1 : -1;
        s_Here[foe.baseKind].spm = isPm64 ? -1 : foe.spm - 1;
        for (s32 i = 0; isPm64 && group != nullptr && i < group->unitNum; i++) {
            if (pce::fights::GetKindNumber(kit::GetKindLabel(group->units[i].kindName)) == foe.baseKind) {
                int hp, attack;
                portPm64VariantNumbers(&foe, &hp, &attack);
                char plain[PORT_PM64_TATTLE_MAX], text[PORT_PM64_TATTLE_MAX], name[PORT_VARIANT_NAME_MAX * 3];
                portPm64VariantName(&foe, plain, sizeof(plain));
                portPm64VariantTexts(&foe, hp, attack, name, sizeof(name), text, sizeof(text));
                SetTexts(foe.baseKind, group->units[i].kindName, plain, text);
                break;
            }
        }
    }
}

std::vector<PortEnemyVariant> s_Modes;  // the versions that the mode itself has asked for, for after this battle

void Disarm() {
    if (s_IsArmed) {
        enemy_maker::Arm(s_Modes.data(), static_cast<int>(s_Modes.size()));
    }
    s_Modes.clear();
    s_IsArmed = false;
}

void Prepare(const wld::btl::BattleSetData& set) {
    Disarm();  // (of a battle that was prepared before)
    s_Here.clear();
    RestoreTexts();
    AddMade(set);
    // What the mode has changed itself stays, and they come beside it.
    std::vector<PortEnemyVariant> foes;
    if (enemy_maker::HasArmed()) {
        foes = enemy_maker::GetCounted();
        s_Modes = foes;
    }
    const size_t modes = foes.size();
    unsigned seed = 0;
    const bool isPicked = IsPicked(set, &seed);
    if (getenv("TTYD_PM64_LOG") != nullptr) {
        printf("[pm64] fight %s in %s: flags %x, setting %d, %s\n", set.m_Name, GetMap(), set.m_Flags, GetSetting("pm64_story_enemies", 0, 0, 2),
               isPicked ? "its enemies" : "the game's");
        fflush(stdout);
    }
    if (isPicked) {
        const bool isMode = IsMode() || pm64_guests::IsRoguelikeFloorActive();
        const int chapter = GetDepth();
        for (const char* const kind : GetKinds(set)) {
            int number;
            const int cousin = GetCousin(kind, isMode, seed, &number);
            PortEnemyVariant foe;
            char own[1024];
            int scale;
            if (cousin < 0 || IsChanged(foes, number)) {
                continue;
            }
            if (cousin >= PORT_PM64_ENEMIES && SetNewcomer(cousin, number, chapter, &foe, &scale, own, sizeof(own))) {
                foes.push_back(foe);
                s_Here[number].pm64 = cousin;
                s_Here[number].scale = scale;
                SetTexts(number, kind, foe.name, own);
                continue;
            }
            if (!portPm64EnemyVariantAt(cousin, number, chapter, &foe)) {
                continue;
            }
            // The maker counts from the game's own HP, and that game's is wanted.
            int hp, attack;
            portPm64VariantNumbers(&foe, &hp, &attack);
            foe.hpPercent = 0;
            foe.hpAdd = hp;
            foes.push_back(foe);
            s_Here[number].pm64 = cousin;
            char plain[PORT_PM64_TATTLE_MAX], text[PORT_PM64_TATTLE_MAX], name[PORT_VARIANT_NAME_MAX * 3];
            portPm64VariantName(&foe, plain, sizeof(plain));
            portPm64VariantTexts(&foe, hp, attack, name, sizeof(name), text, sizeof(text));
            SetTexts(number, kind, plain, text);
        }
    }
    AddSpmFoes(set, &foes);
    if (foes.size() == modes) {
        s_Modes.clear();
    } else {
        s_IsArmed = true;
        enemy_maker::Arm(foes.data(), static_cast<int>(foes.size()));
    }
}

/** The state of Paper Mario 64's battles that the enemy is in. `unit` null: on the field. */
int GetState(const wld::btl::unit::BTLUNIT* unit, Doing doing) {
    const wld::btl::unit::UnitStatus* const status = unit != nullptr ? &unit->m_Status : nullptr;
    const bool isFlipped = status != nullptr && status->m_OverTurnCount > 0, isBurning = status != nullptr && status->m_FireTurn > 0;
    const bool isHurt = doing == DOING_HURT || doing == DOING_BURN;
    if (doing == DOING_DEAD) {
        return ST_DEAD;
    }
    if (isFlipped && isHurt) {
        return ST_FLIP_HURT;
    }
    if (doing == DOING_BURN || (isBurning && isHurt)) {
        return ST_BURN_HURT;
    }
    if (isHurt) {
        return ST_HURT;
    }
    if (status != nullptr && (status->m_StopTurn > 0 || status->m_FreezeTurn > 0)) {
        return isFlipped ? ST_FLIP_STILL : ST_STILL;
    }
    if (status != nullptr && status->m_SleepTurn > 0) {
        return isFlipped ? ST_FLIP_SLEEP : ST_SLEEP;
    }
    const bool isStanding = doing != DOING_WALK && doing != DOING_RUN && doing != DOING_JUMP && doing != DOING_FALL && doing != DOING_ACT;
    if (status != nullptr && isStanding && (status->m_GuruguruTurn > 0 || status->m_ConfusionTurn > 0)) {
        return isFlipped ? ST_FLIP_DIZZY : ST_DIZZY;
    }
    if (isFlipped) {
        return isStanding ? ST_FLIP : ST_FLIP_STRUGGLE;
    }
    switch (doing) {
        case DOING_WALK: return ST_WALK;
        case DOING_RUN: return ST_RUN;
        case DOING_JUMP: case DOING_FALL: return ST_JUMP;
        case DOING_ACT: return ST_ATTACK;
        case DOING_TALK: return ST_TALK;
        case DOING_SLEEP: return ST_SLEEP;
        case DOING_STILL: return ST_STILL;
        case DOING_DIZZY: return ST_DIZZY;
        default: return isBurning ? ST_BURNT : ST_IDLE;
    }
}

/** Which row of the enemy's sprite. */
int GetRow(const Pm64EnemyInfo& enemy, Doing doing, const wld::btl::unit::BTLUNIT* unit) {
    static const bool s_IsLogged = getenv("TTYD_PM64_LOG") != nullptr;
    const int state = GetState(unit, doing), row = portPm64EnemyRow(&enemy, state);
    static auto& s_Last = *new std::map<const void*, int>;
    if (s_IsLogged && unit != nullptr && s_Last[unit] != state) {
        s_Last[unit] = state;
        printf("[pm64] anim: %s state %d: row %d\n", enemy.english, state, row);
        fflush(stdout);
    }
    return row;
}

/** The same for a newcomer, of whom only these are known. */
int GetNewcomerRow(const Newcomer& newcomer, Doing doing) {
    switch (doing) {
        case DOING_WALK: case DOING_RUN: return newcomer.walk;
        case DOING_ACT: case DOING_JUMP: case DOING_FALL: return newcomer.act;
        case DOING_HURT: case DOING_BURN: case DOING_DEAD: return newcomer.hurt;
        default: return newcomer.idle;
    }
}

/** The animation of a model of Super Paper Mario's for what this game's enemy does. */
int GetAnim(Figure* figure, int cousin, Doing doing) {
    static const char* const NAMES[] = {"S_1", "W_1", "R_1", "J_1", "J_1", "T_1", "D_1", "Y_1", "A_1", "Q_1", "K_1", "S_1", "N_1", "D_1", "S_1", "Y_1", "I_1", "D_1"};
    static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == DOING_BURN + 1, "one for each");
    static auto& s_Known = *new std::map<std::pair<int, int>, int>;
    const auto known = s_Known.find({cousin, doing});
    if (known != s_Known.end()) {
        return known->second;
    }
    const int count = figure->GetAnimCount();
    const auto names = std::make_unique<char[][PORT_SPM_ANIM_NAME]>(count);
    for (int i = 0; i < count; i++) {
        snprintf(names[i], PORT_SPM_ANIM_NAME, "%s", figure->GetAnimName(i));
    }
    const char* const name = portSpmFoeAnim(cousin, names.get(), count, NAMES[doing]);
    return s_Known[{cousin, doing}] = name != nullptr ? figure->FindAnim(name) : -1;
}

/** Sticker Star's look for the enemy with this number, null: none. */
const PortSsLook* FindLook(int number) {
    for (const PortSsLook& look : gPortSsLooks) {
        if (look.kind == number) {
            return &look;
        }
    }
    return nullptr;
}

/** For what the enemy does, -1: that game has nothing for it, and the enemy is himself for so long. */
int GetLookAnim(Figure* figure, const PortSsLook& look, Doing doing) {
    static const char* const NAMES[] = {"S_1", "W_1", "R_1", "J_1", "J_1", "T_1", "D_1", "Y_1", "A_1", "Q_1", "K_1", "S_1", "N_1", "D_1", "S_1", "Y_1", "I_1", "D_1"};
    static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == DOING_BURN + 1, "one for each");
    static auto& s_Known = *new std::map<std::pair<int, int>, int>;
    const std::pair<int, int> key(look.kind, doing);
    const auto known = s_Known.find(key);
    if (known != s_Known.end()) {
        return known->second;
    }
    std::vector<PortSsAnimInfo> infos(figure->GetAnimCount());
    for (size_t i = 0; i < infos.size(); i++) {
        snprintf(infos[i].name, sizeof(infos[i].name), "%s", figure->GetAnimName(static_cast<int>(i)));
    }
    const std::string own = std::string(look.prefix) + (look.prefix[0] != '\0' ? "_" : "") + NAMES[doing];
    const char* const name = portSsLookAnim(&look, infos.data(), static_cast<int>(infos.size()), own.c_str());
    return s_Known[key] = name != nullptr ? figure->FindAnim(name) : -1;
}

struct Shown {
    explicit Shown(bool isBattle) : sprite(isBattle), actor(isBattle) {}
    Sprite sprite;  // one of the two is in use
    Actor actor;
    bool isUsed = true;

    void ShowPm64(wld::base::Model* model, int index, const wld::btl::unit::BTLUNIT* unit) {
        if (const Pm64EnemyInfo* const enemy = portPm64EnemyInfo(index)) {
            sprite.Update(model, enemy->sprite, GetRow(*enemy, GetDoing(model), unit), enemy->palette);
            return;
        }
        Newcomer newcomer;
        if (GetNewcomer(portPm64NewcomerEnglish(index - PORT_PM64_ENEMIES), &newcomer)) {
            sprite.Update(model, newcomer.sprite, GetNewcomerRow(newcomer, GetDoing(model)), newcomer.palette);
        }
    }

    void ShowLook(wld::base::Model* model, const PortSsLook& look) {
        Figure& figure = Figure::GetStickerStar(look.file);
        View view;
        int anim = -1;
        if (model != nullptr && figure.IsReady()) {
            anim = GetLookAnim(&figure, look, GetDoing(model));
            // As high as the enemy is. What the model's file says of its size is far too little for some of them.
            static auto& s_Heights = *new std::map<int, float>;
            if (s_Heights.count(look.kind) == 0) {
                float low, high;
                figure.GetHeights(GetLookAnim(&figure, look, DOING_IDLE), &low, &high);
                s_Heights[look.kind] = high - low;
            }
            // (the table has heights on the GameCube game's stage, two of whose lengths are one here)
            const float own = s_Heights[look.kind];
            view.size = own > 1.0f ? look.height * 0.5f / own : 1.0f;
        }
        actor.Update(model, &figure, anim, 1.0f, view);
    }
};

void ShowInBattle() {
    static auto& s_Shown = *new std::map<const void*, std::unique_ptr<Shown>>;  // by the unit
    static bool s_WasOn = false;
    const bool isOn = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (s_WasOn && !isOn) {
        s_Shown.clear();
        s_IsPrepared = false;
        if (!s_Here.empty()) {
            s_Here.clear();
            RestoreTexts();
            Disarm();
        }
    }
    s_WasOn = isOn;
    if (!isOn || (s_Here.empty() && portSsLooksOn() == 0)) {
        s_Shown.clear();
        return;
    }
    for (auto& entry : s_Shown) {
        entry.second->isUsed = false;
    }
    for (wld::btl::unit::BTLUNIT* const unit : g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER) {
            continue;
        }
        const int number = pce::fights::GetKindNumber(kit::GetLabel(unit));
        const auto cousin = s_Here.find(number);
        if (cousin == s_Here.end()) {
            if (const PortSsLook* const look = portSsLooksOn() != 0 ? FindLook(number) : nullptr) {
                std::unique_ptr<Shown>& shown = s_Shown[unit];
                if (shown == nullptr) {
                    shown = std::make_unique<Shown>(true);
                }
                shown->isUsed = true;
                shown->ShowLook(GetBody(unit), *look);
            }
            continue;
        }
        const int pm64 = cousin->second.pm64;
        const int foe = cousin->second.spm;
        std::unique_ptr<Shown>& shown = s_Shown[unit];
        if (shown == nullptr) {
            shown = std::make_unique<Shown>(true);
            if (pm64 >= 0) {
                const Pm64EnemyInfo* const enemy = portPm64EnemyInfo(pm64);
                portPm64EnemyMetNamed(enemy != nullptr ? enemy->english : portPm64NewcomerEnglish(pm64 - PORT_PM64_ENEMIES));
            } else {
                portSpmFoeMarkSeen(foe);
            }
        }
        shown->isUsed = true;
        if (linked::fights::IsGuest(unit)) {
            continue;  // drawn there, with the rows of its moves
        }
        wld::base::Model* const model = GetBody(unit);
        if (pm64 >= 0) {
            shown->ShowPm64(model, pm64, unit);
            continue;
        }
        Figure& figure = Figure::GetSpm(portSpmFoeFile(foe));
        const bool isReady = model != nullptr && figure.IsReady();
        shown->actor.Update(model, &figure, isReady ? GetAnim(&figure, foe, GetDoing(model)) : -1, 1.0f, View());
    }
    for (auto it = s_Shown.begin(); it != s_Shown.end();) {
        it = it->second->isUsed ? std::next(it) : s_Shown.erase(it);
    }
}
AfterWorld s_Battle(ShowInBattle);

void ShowOnField() {
    static auto& s_Shown = *new std::map<const Npc*, std::unique_ptr<Shown>>;
    for (auto& entry : s_Shown) {
        entry.second->isUsed = false;
    }
    const bool hasLooks = portSsLooksOn() != 0;
    const bool isOff = portPm64Linked() == PM64_NONE || (GetSetting("pm64_story_enemies", 0, 0, 2) == 0 && GetSetting("pm64_enemies", 0, 0, 1) == 0 && GetModsShare() == 0);
    if ((!isOff || hasLooks) && features::IsInGame() && features::GetPlayer() != nullptr && wld::fld::npc::g_Manager != nullptr) {
        for (Npc* const npc : wld::fld::npc::g_Manager->getNpcList()) {
            const wld::btl::BattleSetData& set = npc->m_BattleSetData;
            const auto* const group = reinterpret_cast<const wld::btl::data::BattleGroupData*>(set.m_Group);
            if (!npc->m_IsEnemy || group == nullptr || group->unitNum <= 0) {
                continue;
            }
            unsigned seed;
            int number = 0;
            const int cousin = !isOff && IsPicked(set, &seed) ? GetCousin(group->units[0].kindName, IsMode(), seed, &number) : -1;
            const PortSsLook* const look =
                cousin < 0 && hasLooks ? FindLook(pce::fights::GetKindNumber(kit::GetKindLabel(group->units[0].kindName))) : nullptr;
            if (cousin < 0 && look == nullptr) {
                continue;
            }
            std::unique_ptr<Shown>& shown = s_Shown[npc];
            if (shown == nullptr) {
                shown = std::make_unique<Shown>(false);
            }
            shown->isUsed = true;
            wld::base::Model* const model = npc->m_ModelLoads.m_Model.get();
            if (look != nullptr) {
                shown->sprite.Update(nullptr, -1, 0);
                shown->ShowLook(model, *look);
                continue;
            }
            shown->actor.Update(nullptr, nullptr, -1, 0.0f, View());
            shown->ShowPm64(model, cousin, nullptr);
        }
    }
    for (auto it = s_Shown.begin(); it != s_Shown.end();) {
        it = it->second->isUsed ? std::next(it) : s_Shown.erase(it);
    }
}
AfterWorld s_Field(ShowOnField);

}  // namespace

bool PutSpmFoeOnIcon(::gfx::models::DefaultObj* icon, int foe) {
    Figure& figure = Figure::GetSpm(portSpmFoeFile(foe));
    return figure.IsReady() && PutFigureOnIcon(icon, figure, GetAnim(&figure, foe, DOING_IDLE));
}

bool IsCousin(const wld::btl::unit::BTLUNIT* unit) {
    return !s_Here.empty() && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && s_Here.count(pce::fights::GetKindNumber(kit::GetLabel(unit))) != 0;
}

std::string GetPageOf(const wld::btl::unit::BTLUNIT* unit) {
    if (!IsCousin(unit)) {
        return linked::fights::GetPageOf(unit);
    }
    const Cousin& one = s_Here[pce::fights::GetKindNumber(kit::GetLabel(unit))];
    // (several of Super Paper Mario's have one name and one page)
    return one.pm64 >= 0 ? "PM64_" + std::to_string(one.pm64) : "SPM_" + std::to_string(portSpmFoeOfCard(PORT_CARDS_SPM + one.spm));
}

const char* GetNewcomerOf(const wld::btl::unit::BTLUNIT* unit, int* scale) {
    if (!IsCousin(unit)) {
        return nullptr;
    }
    const Cousin& one = s_Here[pce::fights::GetKindNumber(kit::GetLabel(unit))];
    *scale = std::max(one.scale, 1);
    return one.pm64 >= PORT_PM64_ENEMIES ? portPm64NewcomerEnglish(one.pm64 - PORT_PM64_ENEMIES) : nullptr;
}

bool HasPm64Foe(int number) {
    const auto found = s_Here.find(number);
    return found != s_Here.end() && found->second.pm64 >= 0;
}

}  // namespace linked

void pce_LinkedUnitEnters() {
    const wld::btl::FieldBattleInfo* const info = wld::btl::g_BattleWork != nullptr ? wld::btl::g_BattleWork->m_FieldBattleInfo : nullptr;
    if (!linked::s_IsPrepared && info != nullptr && info->m_SetData != nullptr && pouch::g_PouchData != nullptr) {
        linked::s_IsPrepared = true;
        linked::Prepare(*info->m_SetData);
    }
}

/** On a floor of theirs in the roguelike, that game's song for every piece of music. */
extern "C" int portPm64MusicForced(const char* track) {
    return track != nullptr && pce::pm64_guests::IsRoguelikeFloorActive() ? portPm64SongForTrack(track) : -1;
}

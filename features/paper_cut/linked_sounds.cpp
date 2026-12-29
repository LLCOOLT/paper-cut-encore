// The sounds of the linked Paper Mario 64 ROM in the place of this game's (port/pm64_sfx.h): its partners', its enemies', and,
// where the player wants them, Mario's jump and hammer, the pick-ups and the menus.
// Paper Cut's table names the GameCube game's sounds. What each is called here says its table of the two games' pairs
// (port/remake_sfx.h), read the other way round. This game's sound goes on unheard: the ROM's begins, is as loud, stands to the
// same side and ends with it.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "encore/linked.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "linked_spin.h"
#include "linked_enemies.h"
#include "linked_items.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "linked_record.h"
#include "pce/audio.h"
#include "port/audio_mix.h"
#include "port/gc_numbers.h"
#include "port/pixl.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/pm64_sfx.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/sound_shuffle.h"
#include "port/spm_sound.h"
#include "pouch/pouch.h"
#include "snd/actor.h"
#include "snd/snd.h"
#include "snd/target/base_nx.h"
#include "snd/voice.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

using wld::btl::g_BattleWork;

namespace linked {
namespace {

const int SLOTS = 40;  // as many as the player of the ROM's sounds has
struct Slot {
    snd::Handle voice;
    unsigned serial = 0;
    float gain = 1.0f;
    bool isBeside = false;  // this game's sound is heard too
};
Slot s_Slots[SLOTS];
unsigned s_Serial = 0;
int s_JumpsOn = 0;    // how many jumps on enemies Mario's attack has had
int s_Attacker = -1;  // Mario, while he attacks
// (sounds may begin on another thread; a sound that begins may begin others)
std::recursive_mutex& s_Mutex = *new std::recursive_mutex;

bool IsTraced() {
    static const bool s_IsTraced = getenv("PCE_SOUND_TRACE") != nullptr;
    return s_IsTraced;
}

/** The GameCube game's names of this game's sound. */
const std::vector<const char*>& FindNames(const char* name) {
    static const std::vector<const char*> NONE;
    static const auto& s_Names = *[] {
        auto* const names = new std::unordered_map<uint64_t, std::vector<const char*>>;
        for (int i = 0; i < kPortRemakeSfxPairCount; i++) {
            const PortRemakeSfxPairRow& row = kPortRemakeSfxPairs[i];
            const uint64_t key = strncmp(row.remake, "#h", 2) == 0 ? strtoull(row.remake + 2, nullptr, 16) : rtNameHash(row.remake, strlen(row.remake));
            (*names)[key].push_back(row.gc);
        }
        return names;
    }();
    const auto found = s_Names.find(rtNameHash(name, strlen(name)));
    return found != s_Names.end() ? found->second : NONE;
}

f32 GetDistance(const math::Vec3& a, const snd::fnd::Vec3& b) {
    const f32 x = a.get_x() - b.x, y = a.get_y() - b.y, z = a.get_z() - b.z;
    return sqrtf(x * x + y * y + z * z);
}

/** The sound is the partner's, not Mario's: whose turn it is in a battle, who is nearer on the field. */
bool IsPartners(const snd::Voice& voice) {
    if (g_BattleWork != nullptr && g_BattleWork->m_Active) {
        const wld::btl::unit::BTLUNIT* const party = g_BattleWork->getParty();
        return party != nullptr && party->m_Id == g_BattleWork->m_AttackUnitId;
    }
    const wld::fld::player::Player* const player = pce::features::GetPlayer();
    const snd::Actor* const actor = const_cast<snd::Voice&>(voice).m_Actor.Get<snd::Actor>();
    if (player == nullptr || player->m_Party == nullptr || actor == nullptr) {
        return false;
    }
    const snd::fnd::Vec3 place = actor->GetPos();
    return GetDistance(player->m_Party->m_Position, place) < GetDistance(player->m_Position, place);
}

/** The names of an enemy's two steps in the GameCube game, null: none that the table knows. */
const char* GetEnemyStep(int number, bool isLeft) {
    switch (number) {
        case GC_UNIT_GOOMBA:
        case GC_UNIT_HYPER_GOOMBA:
        case GC_UNIT_GLOOMBA:
        case GC_UNIT_SPIKY_GOOMBA:
        case GC_UNIT_GOOMBA_GLITZVILLE:
            return isLeft ? "SFX_ENM_KURI_MOVE1" : "SFX_ENM_KURI_MOVE2";
        case GC_UNIT_PARAGOOMBA:
            return isLeft ? "SFX_ENM_PATAKURI_MOVE1" : "SFX_ENM_PATAKURI_MOVE2";
        case GC_UNIT_KOOPA_TROOPA:
            return isLeft ? "SFX_ENM_NOKO_MOVE1" : "SFX_ENM_NOKO_MOVE2";
        case GC_UNIT_POKEY:
        case GC_UNIT_POISON_POKEY:
            return isLeft ? "SFX_ENM_SAMBO_MOVE1" : "SFX_ENM_SAMBO_MOVE2";
        case GC_UNIT_FUZZY:
        case GC_UNIT_GREEN_FUZZY:
        case GC_UNIT_FLOWER_FUZZY:
            return isLeft ? "SFX_ENM_CHORO1_MOVE1" : "SFX_ENM_CHORO1_LANDING1";
        default:
            return nullptr;
    }
}

/** Whose step this is, and that step in the GameCube game: this game's steps are those of the ground, not of who walks. */
const char* FindStep(const snd::Voice& voice) {
    static bool s_IsLeft = false;
    const snd::Actor* const actor = const_cast<snd::Voice&>(voice).m_Actor.Get<snd::Actor>();
    if (actor == nullptr) {
        return nullptr;
    }
    const snd::fnd::Vec3 place = actor->GetPos();
    const char* name = nullptr;
    if (g_BattleWork != nullptr && g_BattleWork->m_Active) {
        // Whose turn it is walks; as a battle opens all come in at once, and who stands nearest it is.
        const wld::btl::unit::BTLUNIT* walker = nullptr;
        f32 nearest = 3.0f;
        for (const wld::btl::unit::BTLUNIT* const unit : g_BattleWork->m_Units) {
            const f32 away = unit == nullptr ? nearest : unit->m_Id == g_BattleWork->m_AttackUnitId ? -1.0f : GetDistance(unit->m_Position, place);
            if (away < nearest) {
                nearest = away;
                walker = unit;
            }
        }
        if (walker == nullptr) {
            return nullptr;
        }
        name = walker == g_BattleWork->getParty() ? (s_IsLeft ? "SFX_PARTY_BATTLE_MOVE1L" : "SFX_PARTY_BATTLE_MOVE1R")
                                                  : GetEnemyStep(pce::field::GetEnemyNumber(walker->m_Kind.c_str()), s_IsLeft);
    } else {
        const wld::fld::player::Player* const player = pce::features::GetPlayer();
        if (player == nullptr || player->m_Party == nullptr || GetDistance(player->m_Party->m_Position, place) > 1.0f ||
            !IsPartners(voice)) {
            return nullptr;
        }
        name = s_IsLeft ? "SFX_PARTY_MOVE1L" : "SFX_PARTY_MOVE1R";
    }
    s_IsLeft = !s_IsLeft;
    return name;
}

/** Mario's jumps on enemies one after the other, 1 to 8: each has its own sound in the ROM. */
const char* FindJumpOn() {
    static const char* const NAMES[] = {"SFX_BTL_JUMP_CONTINUE1", "SFX_BTL_JUMP_CONTINUE2", "SFX_BTL_JUMP_CONTINUE3",
                                        "SFX_BTL_JUMP_CONTINUE4", "SFX_BTL_JUMP_CONTINUE5", "SFX_BTL_JUMP_CONTINUE6",
                                        "SFX_BTL_JUMP_CONTINUE7", "SFX_BTL_JUMP_CONTINUE8"};
    return NAMES[s_JumpsOn < 7 ? s_JumpsOn++ : 7];
}

bool HasStart(const char* name, const char* start) { return strncmp(name, start, strlen(start)) == 0; }
bool HasEnd(const char* name, const char* end) {
    const size_t length = strlen(name), wanted = strlen(end);
    return length >= wanted && strcmp(name + length - wanted, end) == 0;
}

/** The sounds that the two games' pairs don't have, by how this game builds their names. */
const char* FindOther(const snd::Voice& voice, const char* name, bool* isBeside) {
    if (HasStart(name, "SE_CMN_Small_FS") || HasStart(name, "SE_CMN_Mid_FS") || HasEnd(name, "_FSL") || HasEnd(name, "_FSR") ||
        HasEnd(name, "_FSWL") || HasEnd(name, "_FSWR")) {
        return FindStep(voice);
    }
    if (HasStart(name, "SE_MAR_Hammer_Hit_")) {  // (one for each ground, and of each a few)
        return "SFX_MARIO_HAMMER_DON1";
    }
    if (HasStart(name, "SE_VOICE_MARIO_FLD_JUMP") || HasStart(name, "SE_VOICE_MARIO_BATTLE_JUMP")) {
        *isBeside = true;  // (his voice is not the jump's sound, which this game doesn't have)
        return "SFX_MARIO_JUMP1";
    }
    const bool isBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (isBattle && HasStart(name, "SE_CMN_Enemy_Damage_Jump_Lv") && !IsPartners(voice) && g_BattleWork->m_AttackUnitId >= 0 &&
        g_BattleWork->m_AttackUnitId == s_Attacker) {
        *isBeside = true;
        return FindJumpOn();
    }
    if (HasEnd(name, "_Jump") && IsPartners(voice)) {
        return isBattle ? "SFX_PARTY_BATTLE_JUMP1" : "SFX_PARTY_JUMP1";
    }
    if (HasStart(name, "SE_BOMB_Fuse")) {
        return "SFX_PARTY_PBM_FUSE1";
    }
    if (strcmp(name, "SE_BOMB_Explosion") == 0) {
        return "SFX_PARTY_PBM_BOMB1";
    }
    if (strcmp(name, "SE_VVA_BTL_Kage_Ground_In") == 0) {
        return "SFX_BTL_VIVIAN_SHADOW1_1";
    }
    if (strcmp(name, "SE_KURPT_Attack") == 0 || strcmp(name, "SE_KURPT_RushAttack") == 0) {
        return "SFX_ENM_KURI_ATTACK1";
    }
    return nullptr;
}

/** The ROM's sound for this one now: the GameCube game's name that it has in the table, null: none. */
const char* FindSound(const snd::Voice& voice, bool* isBeside) {
    const char* const names[] = {voice.m_Label, voice.m_Data != nullptr ? voice.m_Data->m_SoundLabel : nullptr};
    int partners = -1;
    for (const char* const name : names) {
        if (name == nullptr || !HasStart(name, "SE_")) {
            continue;
        }
        for (const char* const own : FindNames(name)) {
            if (portPm64SfxNow(own) == 0) {
                continue;
            }
            const bool isMarios = HasStart(own, "SFX_MARIO_"), isPartys = HasStart(own, "SFX_PARTY_");
            if (isMarios || isPartys) {
                partners = partners < 0 ? IsPartners(voice) : partners;
                if (isMarios == (partners != 0)) {
                    continue;
                }
            }
            return own;
        }
        const char* const other = FindOther(voice, name, isBeside);
        if (other != nullptr && portPm64SfxNow(other) != 0) {
            return other;
        }
        *isBeside = false;
    }
    return nullptr;
}

// What a Pixl's move and its hit sound like in Super Paper Mario, as Paper Cut's moves of theirs have it.
const struct {
    int pixl;
    const char *move, *hit;
} PIXL_SOUNDS[] = {
    {PIXL_TIPPI, "SFX_F_SEARCH_DESIDE1", nullptr},
    {PIXL_THOREAU, "SFX_P_MARIO_THROW_NPC1", "SFX_F_NAGE_FIRLING1"},
    {PIXL_BOOMER, "SFX_F_BOMB_SET1", "SFX_F_BOMB_FIRE1"},
    {PIXL_SLIM, "SFX_F_SLIT_TURN1", "SFX_F_SLIT_RETURN1"},
    {PIXL_THUDLEY, "SE4_P_MARIO_HIPDROP_ROLL1", "SE4_P_MARIO_HIPDROP1"},
    {PIXL_CARRIE, "SFX_F_NORIMONO_JUMP1", nullptr},
    {PIXL_FLEEP, "SFX_F_MEKURI_DRAW1", "SFX_F_MEKURI_TURN1"},
    {PIXL_CUDGE, "SFX_F_HAMMER_SWING1", "SFX_F_HAMMER_HIT1"},
    {PIXL_DOTTIE, "SFX_F_MINI_SYUKUSYO1", "SFX_F_MINI_KAKUDAI1"},
    {PIXL_BARRY, "SFX_F_COUNTER_TURN1", "SFX_F_COUNTER_REBOUND1"},
    {PIXL_DASHELL, "SFX_F_SPIN_DASH1", nullptr},
    {PIXL_PICCOLO, "SFX_F_PIKKYORON_SHINE1", nullptr},
    {PIXL_TIPTRON, "SFX_F_SEARCH_DESIDE1", nullptr},
};
const char* s_PixlDue = nullptr;  // the sound a Pixl's move has now: played by the frame, which is where they may begin
bool s_HasPixlMoved = false;      // in the turn that is on, or since his ability on the field began

/** A partner whose place a Pixl has taken makes the Pixl's sounds. False: the sound is none of his. */
bool BeginPixl(snd::Voice* voice) {
    const char* const name = voice->m_Label != nullptr ? voice->m_Label : "";
    const bool isBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    const bool isMove = isBattle ? strstr(name, "_BTL_") != nullptr && strncmp(name, "SE_BTL_", 7) != 0
                                 : strstr(name, "_Field_") != nullptr;
    const bool isHit = isBattle && strncmp(name, "SE_CMN_Enemy_Damage_", 20) == 0;
    if ((!isMove && !isHit) || !IsPartners(*voice)) {
        return false;
    }
    int place = 0;
    if (isBattle) {
        const wld::btl::unit::BTLUNIT* const party = g_BattleWork->getParty();
        place = party != nullptr ? g_BattleWork->getPartyId(party->m_Kind) : 0;
    } else {
        const wld::fld::player::Player* const player = pce::features::GetPlayer();
        place = player != nullptr && player->m_Party != nullptr ? player->m_Party->m_PartyMemberType : 0;
    }
    const int pixl = place != 0 ? GetWornPixl(place) : 0;
    for (const auto& sounds : PIXL_SOUNDS) {
        if (pixl == 0 || sounds.pixl != pixl || portSpmSfxPlayable(sounds.move) == 0) {
            continue;
        }
        if (isHit) {
            s_PixlDue = sounds.hit;
            s_HasPixlMoved = false;
            return false;  // (the hit itself is heard as ever)
        }
        if (!s_HasPixlMoved) {
            s_PixlDue = sounds.move;
            s_HasPixlMoved = true;
        }
        voice->Mute(0.0f, false);
        return true;
    }
    return false;
}

/** The sound of an Attack FX badge of Paper Mario 64's in the place of the hit's of the badge it counts as; null: not this one. */
const char* FindAttackFx(const snd::Voice& voice) {
    // (the Spin Dash begins with a sound of this game's that Mario otherwise only makes in a jump)
    if (voice.m_Label != nullptr && strcmp(voice.m_Label, "SE_MAR_KururinJump") == 0 && GetSetting("pm64_sfx", 1, 0, 1) != 0) {
        const wld::fld::player::Player* const player = pce::features::IsInGame() ? pce::features::GetPlayer() : nullptr;
        if (GetSetting("pm64_spin", 0, 0, 1) != 0 && player != nullptr && player->m_UsePushAnime && portPm64SfxReady() && portPm64SfxHas(GetSpinSound())) {
            return GetSpinSound();
        }
    }
    static const char* const NAMES[PORT_PM64_ATTACK_FX] = {"SFX_MARIO_HAMMER_PIKKYO_R1", "SFX_MARIO_HAMMER_PIKKYO_G1", "SFX_MARIO_HAMMER_PIKKYO_B1",
                                                          "SFX_MARIO_HAMMER_PIKKYO_Y1", "SFX_MARIO_HAMMER_PIKKYO_P1"};
    for (const char* const own : FindNames(voice.m_Label != nullptr ? voice.m_Label : "")) {
        for (int i = 0; i < PORT_PM64_ATTACK_FX; i++) {
            const Pm64AttackFx* const fx = portPm64AttackFx(i);
            if (strcmp(own, NAMES[i]) == 0 && CountWornBadge(BADGE_ATTACK_FX + i) > 0 && portPm64SfxReady() && portPm64SfxHas(fx->sound)) {
                return fx->sound;
            }
        }
    }
    return nullptr;
}

void Begin(snd::Voice* voice) {
    if (voice->m_Sound == nullptr) {
        return;
    }
    if (IsTraced()) {
        const snd::Actor* const actor = voice->m_Actor.Get<snd::Actor>();
        const snd::fnd::Vec3 place = actor != nullptr ? actor->GetPos() : snd::fnd::Vec3(0.0f, 0.0f, 0.0f);
        const auto& names = FindNames(voice->m_Label != nullptr ? voice->m_Label : "");
        printf("[sound] %s | %s | %s | %d %.1f %.1f %.1f | %s\n", voice->m_Label != nullptr ? voice->m_Label : "-",
               voice->m_Data != nullptr && voice->m_Data->m_SoundLabel != nullptr ? voice->m_Data->m_SoundLabel : "-",
               actor != nullptr ? "placed" : "flat", IsPartners(*voice), place.x, place.y, place.z, names.empty() ? "" : names[0]);
        fflush(stdout);
    }
    if (BeginPixl(voice) || portPm64Linked() == PM64_NONE) {
        return;
    }
    bool isBeside = false;
    const char* const fx = FindAttackFx(*voice);
    const char* const name = fx != nullptr ? fx : FindSound(*voice, &isBeside);
    if (name == nullptr) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(s_Mutex);
    for (int i = 0; i < SLOTS; i++) {
        if (s_Slots[i].voice.isValid()) {
            continue;
        }
        const unsigned serial = ++s_Serial;
        NoteRecorded(name);
        if (fx != nullptr) {  // (heard whatever the player wants of that game's sounds: he wears the badge)
            unsigned sound = 0;
            portPm64SfxOwnNext();
            portPm64SfxSplit((std::string(fx) + "|").c_str(), &sound);
            portPm64SfxNamed(1, sound);
        }
        portPm64SfxArm(i, serial, name, fx != nullptr ? 1 : -1);
        if (portPm64SfxCategory(i, serial, PORT_MIX_SFX) == PORT_MIX_SILENT) {
            s_Slots[i].voice = snd::Handle(static_cast<const snd::HandlePtr*>(voice));
            s_Slots[i].serial = serial;
            s_Slots[i].isBeside = isBeside;
            // (the sound that the Spin Dash begins with is a very quiet one: as loud as his jump instead)
            s_Slots[i].gain = strncmp(name, "SOUND_DASH_TURN", 15) == 0 || strncmp(name, "SOUND_MARIO_TURN", 16) == 0 ? 6.0f : 1.0f;
            if (!isBeside) {
                voice->Mute(0.0f, false);
            }
        }
        return;
    }
}

/** Every frame: the ROM's sounds are as loud as this game's would be, and to the same side. */
void Follow() {
    static bool s_WasBattle = false;
    const bool isBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (s_WasBattle && !isBattle) {
        portPm64SfxBattleEnd();
        portSpmSfxStopLoops();
    }
    s_WasBattle = isBattle;
    const wld::btl::unit::BTLUNIT* const mario = isBattle ? g_BattleWork->getMario() : nullptr;
    const int attacker = mario != nullptr && mario->m_Id == g_BattleWork->m_AttackUnitId ? mario->m_Id : -1;
    if (s_PixlDue != nullptr) {
        const int handle = portSpmSfxPlay(s_PixlDue, 127, 64, 1.0f);
        NoteRecorded(s_PixlDue);
        if (IsTraced()) {
            printf("[spmsfx] %s: %d\n", s_PixlDue, handle);
            fflush(stdout);
        }
        s_PixlDue = nullptr;
    }
    static int s_Turn = -1;
    const int turn = isBattle ? g_BattleWork->m_AttackUnitId : -1;
    if (turn != s_Turn || (!isBattle && pce::features::IsFieldFree())) {
        s_Turn = turn;
        s_HasPixlMoved = false;
    }
    if (attacker != s_Attacker) {
        s_Attacker = attacker;
        s_JumpsOn = 0;
    }
    if (portPm64SfxActive() || portPm64SfxGeneralActive() || portPm64SfxJumpActive() || portPm64SfxHammerActive()) {
        portPm64SfxReady();  // (read from the disk here, not as the first sound is due)
    }
    std::lock_guard<std::recursive_mutex> lock(s_Mutex);
    for (int i = 0; i < SLOTS; i++) {
        Slot& slot = s_Slots[i];
        snd::Voice* const voice = slot.voice.isValid() ? static_cast<snd::Voice*>(slot.voice.Get<snd::VoiceBase>()) : nullptr;
        if (voice == nullptr || voice->m_Stopped || voice->m_Sound == nullptr) {
            slot.voice = snd::Handle();
            continue;
        }
        if (!slot.isBeside && !voice->m_Muted) {
            voice->Mute(0.0f, false);  // (a scene may let all sounds be heard again)
        }
        float volume = 0.0f, pan = 0.0f;
        if (voice->m_State == snd::VOICE_STATE_PLAYING && !voice->m_Paused && !voice->m_Paused2 &&
            pce::audio::GetHeard(static_cast<snd::target::SoundHandleNX*>(voice->m_Sound)->m_Handle, &volume, &pan)) {
            portPm64SfxSlot(i, slot.serial, static_cast<int>(std::min(volume * slot.gain, 1.0f) * 127.0f + 0.5f), 64 + static_cast<int>(pan * 63.0f));
        }
    }
    portPm64SfxFrame();
}

pce::features::EachFrame s_Frame(Follow);

}  // namespace
}  // namespace linked

void pce_SoundBegins(snd::Voice* voice) { linked::Begin(voice); }

extern "C" {

int portPm64SfxPartnerNow(int acting) {
    if (g_BattleWork != nullptr && g_BattleWork->m_Active) {
        const wld::btl::unit::BTLUNIT* const party = g_BattleWork->getParty();
        if (party == nullptr || (acting != 0 && party->m_Id != g_BattleWork->m_AttackUnitId)) {
            return 0;
        }
        return linked::GetWornPm64(g_BattleWork->getPartyId(party->m_Kind));
    }
    const wld::fld::player::Player* const player = pce::features::GetPlayer();
    return player != nullptr && player->m_Party != nullptr ? linked::GetWornPm64(player->m_Party->m_PartyMemberType) : 0;
}

int portPm64PartnerOn(int host) { return linked::GetWornPm64(host); }

/** (The GameCube game's list of sounds, some of them silent stand-ins, isn't here.) */
int portPsndSfxInfo(int, unsigned*, int*, int*) { return 0; }

int portPm64SfxEnemyHere(int host) { return linked::HasPm64Foe(host); }

}  // extern "C"

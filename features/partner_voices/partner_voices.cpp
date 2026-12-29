#include "partner_voices.h"

#include "paper_cut/linked_members.h"

#include <chrono>
#include <string>

#include "bindings/bindings.h"
#include "explore_aids/ways.h"
#include "list_window/list_window.h"
#include "pce/testing.h"
#include "port/audio_mix.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "snd/snd.h"
#include "wld/btl/battle.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

// Paper Cut's "Partner voices" (Audio > Volume; port/src/common/niceties_pc.c has its game's half).
namespace pce {
namespace partner_voices {
namespace {

const u32 GAP_FRAMES = 300;    // at most one in ten seconds
const u32 LENGTH_FRAMES = 36;  // nothing else would stop one that goes round and round

snd::VoiceHandle s_Voice;
u32 s_VoiceFrame = 0;  // when it began; 0: none plays
s32 s_VoiceParty = 0;  // whose it is
bool s_IsVoiceOfBattle = false;

// Who is out changes with the room and at a battle's start: that is no swap.
const auto ROOM_PAUSE = std::chrono::milliseconds(1000), BATTLE_PAUSE = std::chrono::milliseconds(500);

int GetVolume() {
    static const int* const s_Setting = portSettingsDeclare("volume_partner_voices", 0, 0, 100);
    return *s_Setting;
}

void StopVoice() {
    if (s_VoiceFrame != 0) {
        s_VoiceFrame = 0;
        snd::se::Stop(s_Voice, snd::Fade(50.0f));
    }
}

/** What the pause menu plays when a partner is chosen, by pouch::PARTY_*. That it can be heard outside of the menu too
 *  wasn't tried yet. */
const char* const VOICES[] = {
    nullptr,
    "SE_SYS_Menu_Party_Decide_KURS",
    "SE_SYS_Menu_Party_Decide_NOKT",
    "SE_SYS_Menu_Party_Decide_BOMB",
    "SE_SYS_Menu_Party_Decide_YOSB",
    "SE_SYS_Menu_Party_Decide_CLDA",
    "SE_SYS_Menu_Party_Decide_VVA",
    "SE_SYS_Menu_Party_Decide_TYUR",
};

/** pouch::PARTY_* of a battle's own number of a partner. */
s32 GetPouchParty(s32 party) {
    static const s32 PARTIES[] = {pouch::PARTY_CHRISTINE, pouch::PARTY_NOKOTARO, pouch::PARTY_YOSHI, pouch::PARTY_CLOUD,
                                  pouch::PARTY_VIVIAN, pouch::PARTY_BARREL, pouch::PARTY_CHUCHULINA};
    return party >= 0 && party < wld::btl::PARTY_KEEP_MAX ? PARTIES[party] : 0;
}

void Play(s32 party, s32 volume) {
    static u32 s_LastFrame = 0;
    const u32 frame = bindings::GetFrame();
    if (party <= 0 || party > pouch::PARTY_CHUCHULINA || (s_LastFrame != 0 && frame - s_LastFrame < GAP_FRAMES)) {
        return;
    }
    s_LastFrame = frame;
    StopVoice();
    // A friend from another game who stands in the partner's place has a voice of his own, or none.
    if (linked::GetWorn(party) != party) {
        return;
    }
    testing::Say("voice", std::u16string(1, static_cast<char16_t>(u'0' + party)));
    s_Voice = snd::se::Play("", VOICES[party], snd::Fade(0.0f), 0.0f, static_cast<f32>(volume) / 100.0f);
    s_VoiceFrame = frame | 1;
    s_VoiceParty = party;
    s_IsVoiceOfBattle = pouch::g_PouchData->inBattle;
    portMusicDuckHold(1200);
}

}  // namespace

void Update() {
    static s32 s_FieldParty = 0, s_BattleParty = 0, s_Level = 0;
    static std::string s_Room;
    static bool s_WasInBattle = false;
    static std::chrono::steady_clock::time_point s_Begun;  // of the room or the battle
    const s32 volume = GetVolume();
    if (s_VoiceFrame != 0 && (bindings::GetFrame() - s_VoiceFrame >= LENGTH_FRAMES + 1 || pouch::g_PouchData == nullptr ||
                              pouch::g_PouchData->inBattle != s_IsVoiceOfBattle)) {
        StopVoice();
    }
    if (volume == 0 || pouch::g_PouchData == nullptr) {
        s_FieldParty = s_BattleParty = s_Level = 0;
        return;
    }
    const bool isInBattle = pouch::g_PouchData->inBattle;
    const std::string& room = explore_aids::GetRoom();
    if (isInBattle != s_WasInBattle || room != s_Room) {
        if (room != s_Room) {
            StopVoice();
        }
        s_WasInBattle = isInBattle;
        s_Room = room;
        s_Begun = std::chrono::steady_clock::now();
    }
    s32 now = s_FieldParty;
    if (pouch::g_PouchData->inBattle && wld::btl::g_BattleWork != nullptr) {
        wld::btl::unit::BTLUNIT* unit = wld::btl::g_BattleWork->getParty();
        const s32 party = unit != nullptr ? GetPouchParty(wld::btl::TransPartyId(unit->m_Kind)) : 0;
        if (party != 0) {
            if (s_BattleParty != 0 && party != s_BattleParty && std::chrono::steady_clock::now() - s_Begun > BATTLE_PAUSE) {
                Play(party, volume);
            }
            s_BattleParty = party;
        }
        now = s_BattleParty;
    } else {
        s_BattleParty = 0;
        // Only while Mario is free: a scene puts partners in and out without a change of the partner.
        const wld::fld::player::Player* player = list_window::GetFreePlayer();
        if (player != nullptr && player->m_Party != nullptr) {
            const s32 party = player->m_Party->m_PartyMemberType;
            if (s_FieldParty != 0 && party != s_FieldParty && std::chrono::steady_clock::now() - s_Begun > ROOM_PAUSE) {
                Play(party, volume);
            }
            s_FieldParty = party;
        }
    }
    const s32 level = pouch::g_PouchData->level;
    if (s_Level > 0 && level == s_Level + 1) {
        Play(now, volume);
    }
    s_Level = level;
    if (s_VoiceFrame != 0 && now != s_VoiceParty) {
        StopVoice();
    }
}

void PlayForDuo(s32 battleParty) {
    if (GetVolume() > 0 && pouch::g_PouchData != nullptr) {
        Play(GetPouchParty(battleParty), GetVolume());
    }
}

}  // namespace partner_voices
}  // namespace pce

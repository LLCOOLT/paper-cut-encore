// "Things to try" (port/discover.h): when each feature can be tried in this game, asked about every second. In Paper Cut the
// features' own files say it (portDiscoverReady); here most features are looked at from outside, so all of it stands together.
#include <string.h>

#include <string>

#include "adventure_book/book.h"
#include "brothers/brothers.h"
#include "coop/coop.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "linked_boss.h"
#include "linked_fights.h"
#include "linked_kersti.h"
#include "linked_members.h"
#include "linked_rivals.h"
#include "port/dark_boo.h"
#include "port/discover.h"
#include "port/gameplus.h"
#include "port/labs.h"
#include "port/open_world.h"
#include "port/pixl.h"
#include "port/pm64.h"
#include "port/pm64_foes.h"
#include "port/settings.h"
#include "port/spm_foes.h"
#include "port/ss_looks.h"
#include "port/troubles_more.h"
#include "port/world_now.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "star_haven/haven.h"
#include "wide_picture/wide_picture.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/fld/manager.h"

void PollReady();

namespace {

using namespace pce;

bool IsSet(const char* key) {
    const int* const value = portSettingsFind(key);
    return value != nullptr && *value != 0;
}

void Tell(std::initializer_list<const char*> names) {
    for (const char* name : names) {
        portDiscoverReady(name);
    }
}

bool IsWorn(const char* badge) {
    for (const auto& worn : pouch::g_PouchData->equipBadges) {
        if (strncmp(worn.c_str(), badge, strlen(badge)) == 0) {
            return true;
        }
    }
    return false;
}

void PollBattle() {
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    if (work == nullptr || !work->m_Active) {
        return;
    }
    Tell({"status_odds", "damage_preview", "calm_camera", "audience_requests", "smart_foes", "battle_log", "battle_status"});
    if (!features::IsModeOn()) {
        portDiscoverReady("battle_retry");
    }
    if (IsSet("tactics_extras") && IsSet("battle_badges")) {
        portDiscoverReady("battle_badges");
    }
    if (pouch::g_PouchData->maxAp > 0) {
        portDiscoverReady("stylish_cue");  // (Stylish moves fill Star Power: once there is some)
    }
    if (work->m_Audience != nullptr && work->m_Audience->m_Num > 0) {
        portDiscoverReady("audience_notes");
        if (wide_picture::GetWidth() > 1.02f) {
            portDiscoverReady("wide_audience");
        }
    }
    if (IsWorn("ITEM_BADGE_PINCH")) {
        portDiscoverReady("danger_lines");
    }
}

const int AFTER_THE_STORY = 402;  // an event of the story

/** What the rooms, their people and the partners have to offer. */
void PollPlaces(bool isInTown) {
    const int CHAPTER_1 = 23, CHAPTER_1_OVER = 70, DON_PIANTA = 122;  // events of the story
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    const auto isOffered = [](const char* key) { return portSettingsFind(key) == nullptr || IsSet(key); };
    const auto tellIf = [&isOffered](bool isTime, const char* key) {
        if (isTime && portLabOn(key) && isOffered(key)) {
            portDiscoverReady(key);
        }
    };
    int partners = 0;
    for (const auto& partner : pouch.party) {
        partners += partner.joined ? 1 : 0;
    }
    const auto has = [&pouch](s32 partner) { return pouch.party[partner].joined; };
    // These are offered while they are off, too: the card says where to turn them on.
    if (isInTown) {
        Tell({"corner_map", "landing_marker", "signposts", "quick_moments"});
    }
    if (partners >= 2) {
        portDiscoverReady("wheel_abilities");
    }
    if (has(pouch::PARTY_NOKOTARO) || has(pouch::PARTY_BARREL) || has(pouch::PARTY_YOSHI) || has(pouch::PARTY_CLOUD)) {
        portDiscoverReady("partner_aids");
    }
    tellIf(isInTown, "album");
    tellIf(portStoryReached(CHAPTER_1), "photo_jobs");
    tellIf(portStoryReached(CHAPTER_1), "partner_spots");
    tellIf(portStoryReached(CHAPTER_1_OVER), "wanted_posters");
    tellIf(portStoryReached(CHAPTER_1_OVER), "treasure_maps");
    tellIf(portStoryReached(CHAPTER_1_OVER), "field_trials");
    tellIf(portStoryReached(CHAPTER_1_OVER), "screening_room");
    tellIf(portStoryReached(DON_PIANTA), "parlor_league");
    tellIf(pouch::g_Switch->getGswf("GSWF_GOR_01_NANCY_CONTACT"), "zess_orders");
    tellIf(pce_IsOpenWorld(), "rando_readings");
    tellIf(adventure_book::HasClues(), "clue_notebook");
    tellIf(portStoryReached(AFTER_THE_STORY), "field_study");
    tellIf(portStoryReached(AFTER_THE_STORY), "partners_home");
    tellIf(portDarkBooTripReady() != 0, "pg_dark_boo");
}

void PollField() {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const bool isInTown = strncmp(portWorldRoom(), "gor_", 4) == 0;
    portDiscoverReady("who_speaks");
    if (pouch.hammerLv > 0) {
        portDiscoverReady("easy_first_strike");
    }
    if (pouch.party[pouch::PARTY_CHRISTINE].joined) {
        Tell({"fight_preview", "guard_notes"});  // (her Tattles fill both)
        if (IsSet("missable_headsup")) {
            portDiscoverReady("missable_headsup");
        }
    }
    if (isInTown) {
        Tell({"see_enemy_hp", "longer_timers", "music_carry_on", "music_map", "partner_voices", "auto_pages", "hazard_outline", "nostalgic_tunes"});
        if (portLabOn("luigi_partners")) {
            portDiscoverReady("luigi_friends");  // (offered while they are off, too: the card says how they come)
        }
        if (IsSet("fast_travel")) {
            portDiscoverReady("warp_home");
        }
    }
    if (isInTown || IsSet("tts")) {
        portDiscoverReady("scene_describe");
    }
    if (IsSet("sound_guide")) {
        portDiscoverReady("sound_guide");
    }
    if (portGameplus("walk_boost") != 0) {
        portDiscoverReady("sprint");
    }
    if (pouch.hammerLv >= 2 || pouch.checkItem("ITEM_KEY_ROLL") != 0) {
        portDiscoverReady("stick_spin");
    }
    if (brothers::IsOn()) {
        portDiscoverReady("bros_attacks");
    }
    if (coop::GetPlayerCount() >= 2) {
        Tell({"split_screen", "buddy_mode"});
    }
    if (coop::GetPlayerCount() >= 3) {
        portDiscoverReady("coop_p34");
    }
    if ((pouch.lottery.flag & lottery::LOTTERY_FLAG_Buy) != 0) {
        portDiscoverReady("lottery");
    }
    int held[PORT_TROUBLES_MAX] = {};
    if (portTroublesHeld(held) > 0) {
        Tell({"troubles_more", "trouble_notes"});
    }
    PollPlaces(isInTown);
    if (portStoryReached(AFTER_THE_STORY) && IsSet("chapter_boards")) {
        portDiscoverReady("chapter_boards");
    }
    if (IsSet("pm64_music") || IsSet("spm_music") || IsSet("ss_music") || IsSet("more_music")) {
        portDiscoverReady("place_music");
    }
}

void PollLinked() {
    using namespace linked;
    if (IsKerstiHere()) {
        portDiscoverReady("ss_kersti");
    }
    if (portSsLooksOn() != 0) {
        portDiscoverReady("ss_looks");
    }
    if (portSpmFoesOn() != 0) {
        portDiscoverReady("spm_foes");
    }
    const s32 place = pouch::g_PouchData->followingParty;
    if (GetWornPixl(place) == PIXL_TIPPI) {
        Tell({"flip_3d", "flip_secrets"});
    }
    bool hasFriend = false;
    for (int other = 1; other < pouch::PARTY_COUNT; other++) {
        hasFriend = hasFriend || GetWornPm64(other) != 0;
    }
    if (hasFriend) {
        Tell({"pm64_stylish", "pm64_reunions"});
    }
    if (star_haven::IsHere()) {
        for (int i = 0; i < 9; i++) {
            if (rivals::HasCome(fights::FIGHT_SPM + i)) {
                portDiscoverReady("spm_bosses");
            }
            if (rivals::HasCome(fights::FIGHT_SS + i)) {
                portDiscoverReady("ss_bosses");
            }
        }
        if (portPm64BossesReady() && IsSet("pm64_dojo")) {
            portDiscoverReady("pm64_dojo");
        }
    }
}

}  // namespace

void PollReady() {
    if (features::IsModeOn()) {
        return;
    }
    wld::fld::g_Manager->isBattle() ? PollBattle() : PollField();
    PollLinked();
}

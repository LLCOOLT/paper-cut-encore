// What Paper Cut's own code asks about the characters of linked games (port/pm64.h, spm.h, ss_kersti.h, flip3d.h), answered with
// this game's guests (linked_members.h).
#include <string>

#include "framework/kit.h"
#include "linked_boss.h"
#include "linked_kersti.h"
#include "linked_members.h"
#include "mode_kit/kit.h"
#include "pm64_guests/data.h"
#include "pm64_guests/pm64_guests.h"
#include "port/flip3d.h"
#include "port/members.h"
#include "port/play_as_text.h"
#include "port/pm64.h"
#include "port/pm64_sfx.h"
#include "port/pm64_text.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/ss_kersti.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "pouch/pouch.h"

namespace {

using namespace pce;

// The places of the languages in port/tr.h, as portPlayAsGameTextLang gives them.
enum { PLACE_ENGLISH = 0, PLACE_SPANISH = 3, PLACE_ITALIAN = 4, PLACE_JAPANESE = 5 };

bool HasJoined(int partner) {
    return pouch::g_PouchData != nullptr && partner >= 1 && partner <= 7 && pouch::g_PouchData->party[partner].joined;
}

}  // namespace

extern "C" {

// --- Paper Mario 64 ---

int portPm64TextLanguage(void) {
    static const unsigned SEGMENTS[] = {PM64_SEG_MESSAGES, PM64_SEG_MESSAGES_DE, PM64_SEG_MESSAGES_FR, PM64_SEG_MESSAGES_ES};
    const int place = portPlayAsGameTextLang();
    // (A Japanese ROM's texts are Shift-JIS, which this game's windows can't show.)
    return place >= PLACE_ENGLISH && place <= PLACE_SPANISH && portPm64Segment(SEGMENTS[place], nullptr) != nullptr ? place : -1;
}

int portPm64TextJapanese(void) { return portPlayAsGameTextLang() == PLACE_JAPANESE; }

// This game's text is UTF-8 for Paper Cut's code, so there is no other encoding.
const char* portPm64PartnerGameName(int partner) { return portPm64PartnerName(partner); }

int portPm64PartnersActive(void) { return linked::HasPm64Partners(); }

/** "Kooper joined too!" stands in the game's own window here (linked_joining.cpp), for the Pixls as well. */
int portPm64JoinNotice(void) { return 0; }

// Once in a run: this file has partners or items of Paper Mario 64's, and the ROM that they come from isn't there any more.
int portPm64UnlinkedNotice(void) {
    static bool s_IsTold = false;
    if (s_IsTold || portPm64Linked() != PM64_NONE || !features::IsInGame() || !features::IsFieldFree() || pouch::g_PouchData == nullptr) {
        return 0;
    }
    bool hasAny = false;
    for (int partner = 1; partner < PM64_PARTNER_COUNT && !hasAny; partner++) {
        const int member = PORT_MEMBER_PM64_FIRST + partner - 1;
        hasAny = linked::HasJoined(member) || linked::GetKept("place" + std::to_string(linked::GetPlace(member))) == member;
    }
    const auto isTheirs = [](const std::string& id) { return strncmp(id.c_str(), "PCE_PM64_", 9) == 0; };
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    hasAny = hasAny || std::any_of(std::begin(pouch.haveItems), std::end(pouch.haveItems), isTheirs) ||
             std::any_of(std::begin(pouch.haveBadges), std::end(pouch.haveBadges), isTheirs);
    s_IsTold = hasAny;
    return hasAny ? 1 : 0;
}

int portPm64BossBeaten(int fight) {
    return features::IsInGame() && fight >= 0 && fight < PM64_BOSS_FIGHTS && linked::IsPm64BossBeaten(fight);
}

int portPm64BossBrings(int fight, int out[2]) {
    int all[2];
    int count = 0;
    if (!portPm64PartnersActive() || pm64_guests::GetPartnersMode() != pm64_guests::PARTNERS_BOSS) {
        return 0;
    }
    const int brought = portPm64BossPartners(fight, all);
    for (int i = 0; i < brought; i++) {
        const pm64_guests::PartnerInfo* const info = pm64_guests::GetPartnerInfo(all[i]);
        if (info != nullptr && HasJoined(info->ttydHost) && !pm64_guests::IsPartnerUnlocked(all[i])) {
            out[count++] = all[i];
        }
    }
    return count;
}

// --- Super Paper Mario ---

int portSpmTextLanguage(void) {
    const int place = portPlayAsGameTextLang();
    return place >= PLACE_ENGLISH && place <= PLACE_ITALIAN ? place + 1 : place == PLACE_JAPANESE ? 0 : 1;
}

const char* portSpmPartnerName(int host) {
    static std::string s_Names[8];
    if (host < 1 || host > 7 || pouch::g_PouchData == nullptr) {
        return "";
    }
    // Yoshi has the name that the player gave him.
    s_Names[host] = host == pouch::PARTY_YOSHI && pouch::g_PouchData->yoshiName[0] != '\0' ? std::string(pouch::g_PouchData->yoshiName)
                                                                                          : modes::GetPartnerName(host);
    return s_Names[host].c_str();
}

const char* portSpmPixlHostName(int i) {
    static std::string s_Names[8];
    const int host = portSpmPixlHost(i);
    if (host < 1 || host > 7 || pouch::g_PouchData == nullptr) {
        return "";
    }
    s_Names[host] = modes::GetPartnerName(host);
    return s_Names[host].c_str();
}

int portSpmPixlOnHost(int host) { return linked::GetWornPixl(host); }
int portSpmPixlAvailable(int which) {
    return which >= 1 && which <= PORT_SPM_PIXLS && linked::IsAvailable(PORT_MEMBER_PIXL_FIRST + which - 1);
}

/** `look`: 0 the partner himself, PORT_LOOK_PIXL + n a Pixl, any other number one of Paper Mario 64's partners. */
void portPartnerLookWear(int host, int look) {
    linked::Wear(host, look <= 0                ? host
                       : look >= PORT_LOOK_PIXL ? PORT_MEMBER_PIXL_FIRST + look - PORT_LOOK_PIXL - 1
                                                : PORT_MEMBER_PM64_FIRST + look - 1);
}

// There is no Flip button on the picture in this game: a press on it is never one of Flip's.
int portFlip3dPointerDown(float, float) { return 0; }

// --- Sticker Star: Kersti ---

void portSsKerstiDeclare(void) { portSettingsDeclare("ss_kersti", 1, 0, 1); }

int portSsKerstiOut(void) { return linked::IsKerstiHere(); }

int portSsKerstiAsk(int) {
    if (!portSsKerstiOut() || portStateSyncOn() || portReplayActive()) {
        return 0;
    }
    linked::AskKersti();
    return 1;
}

}  // extern "C"

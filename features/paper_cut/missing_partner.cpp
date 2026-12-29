// Scenes in which nobody stands where the game's scripts take a partner for granted. In an open world Mario can be in any room
// before he has a partner, and he can go alone (package 30). The scripts tell the partner to walk, to turn and to wait all the same,
// and the game's functions for that look into the character without asking whether there is one. Such a call is left out here.
#include "missing_partner.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <string>
#include <vector>

#include "encore/alone.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/constants.h"
#include "wld/chr/chr.h"
#include "wld/chr/chr_handle.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace paper_cut {
namespace {

enum Care : u8 { CARE_UNKNOWN, CARE_NONE, CARE_CHR, CARE_PARTY, CARE_SPEAKER, CARE_PARTY_SPEAKS, CARE_FIGHTER };

/** The numbers of fighters among the parameters of a battle's function, as their places in its arguments; ends with -1. */
const int FIGHTERS = 3;
struct Fighters {
    s8 at[FIGHTERS] = {-1, -1, -1};
};
Fighters FindFighters(const asIScriptFunction* function) {
    static const char* const NAMES[] = {"id", "t_unit", "unit", "party_id", "partyId", "targetId", "srcId", "dstId", "t_id"};
    Fighters fighters;
    int count = 0, place = 0;
    for (asUINT i = 0; i < function->GetParamCount() && count < FIGHTERS; i++) {
        int type = 0;
        asDWORD flags = 0;
        const char* name = nullptr;
        if (function->GetParam(i, &type, &flags, &name) < 0) {
            break;
        }
        if (type == asTYPEID_INT32 && (flags & asTM_INOUTREF) == 0 && name != nullptr &&
            std::any_of(std::begin(NAMES), std::end(NAMES), [name](const char* known) { return strcmp(known, name) == 0; })) {
            fighters.at[count++] = static_cast<s8>(place);
        }
        const bool isNumber = (flags & asTM_INOUTREF) == 0 && (type & asTYPEID_MASK_OBJECT) == 0 && type != asTYPEID_INT64 &&
                              type != asTYPEID_UINT64 && type != asTYPEID_DOUBLE;
        place += isNumber ? 1 : 2;
    }
    return fighters;
}

/** Which handle a function of the game takes first. */
Care FindCare(const asIScriptFunction* function) {
    const char* const space = function->GetNamespace();
    int type = 0;
    if (space != nullptr && strcmp(space, "msg::pm2") == 0 && strstr(function->GetName(), "Battle") != nullptr) {
        return strcmp(function->GetName(), "PrintBattleParty") == 0                                                     ? CARE_PARTY_SPEAKS
               : function->GetParamCount() > 0 && function->GetParam(0, &type) >= 0 && type == asTYPEID_INT32 ? CARE_SPEAKER
                                                                                                                        : CARE_NONE;
    }
    if (function->GetObjectType() == nullptr && space != nullptr && strcmp(space, "btl::unit") == 0) {
        return FindFighters(function).at[0] >= 0 ? CARE_FIGHTER : CARE_NONE;
    }
    if (function->GetObjectType() != nullptr || space == nullptr || (strcmp(space, "chr") != 0 && strcmp(space, "party") != 0) ||
        function->GetParamCount() == 0 || function->GetParam(0, &type) < 0) {
        return CARE_NONE;
    }
    const asITypeInfo* const info = (type & asTYPEID_MASK_OBJECT) != 0 ? function->GetEngine()->GetTypeInfoById(type) : nullptr;
    if (info == nullptr || strcmp(info->GetName(), "Handle") != 0) {
        return CARE_NONE;
    }
    return strcmp(info->GetNamespace(), "chr") == 0 ? CARE_CHR : strcmp(info->GetNamespace(), "party") == 0 ? CARE_PARTY : CARE_NONE;
}

/** A question whether something is over. With nobody there it is, or the script would wait for ever. */
bool IsAboutEnd(const asIScriptFunction* function) {
    const std::string name = function->GetName();
    return function->GetReturnTypeId() == asTYPEID_BOOL &&
           (name.find("End") != std::string::npos || name.find("Stop") != std::string::npos || name.find("Finish") != std::string::npos);
}

std::atomic<bool> s_IsOnlyAway(false);  // and no rule has a hand in it: then the game answers every question itself

}  // namespace

bool IsPartnerMissing() {
    const wld::fld::player::Player* const player = features::GetPlayer();
    const bool isByRule = features::IsInGame() && pouch::g_PouchData != nullptr && pouch::g_PouchData->followingParty <= 0 &&
                          (pce_IsOpenWorld() || pce_IsMarioAlone() || features::IsModeOn());  // (a run begins without one, too)
    // The file names a partner, but nobody came along: the princess or Bowser was still played as one of Mario's scenes began.
    const bool isAway = player != nullptr && player->m_Party == nullptr && pouch::g_PouchData != nullptr && pouch::g_PouchData->followingParty > 0;
    s_IsOnlyAway.store(isAway && !isByRule, std::memory_order_relaxed);
    return isByRule || isAway;
}

pce_CallAnswer AskMissingPartner(asIScriptFunction* function, const u32* args, u64* answer) {
    static thread_local std::vector<Care> s_Cares;
    const size_t id = static_cast<size_t>(function->GetId());
    if (id >= s_Cares.size()) {
        s_Cares.resize(id + 1, CARE_UNKNOWN);
    }
    if (s_Cares[id] == CARE_UNKNOWN) {
        s_Cares[id] = FindCare(function);
    }
    if (s_Cares[id] == CARE_NONE) {
        return PCE_CALL_RUN;
    }
    if (s_IsOnlyAway.load(std::memory_order_relaxed) && s_Cares[id] != CARE_CHR && s_Cares[id] != CARE_PARTY) {
        return PCE_CALL_RUN;
    }
    if (s_Cares[id] == CARE_SPEAKER || s_Cares[id] == CARE_PARTY_SPEAKS) {  // in a battle: the partner's lines aren't said
        const bool isHis = s_Cares[id] == CARE_PARTY_SPEAKS || static_cast<s32>(args[0]) == wld::btl::unit::BTLID_PARTY;
        return isHis && wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->getParty() == nullptr ? PCE_CALL_LEAVE_OUT : PCE_CALL_RUN;
    }
    if (s_Cares[id] == CARE_FIGHTER) {  // nor is the partner looked at or moved there (-1: a script asked before who it is)
        if (wld::btl::g_BattleWork == nullptr || wld::btl::g_BattleWork->getParty() != nullptr) {
            return PCE_CALL_RUN;
        }
        const Fighters fighters = FindFighters(function);
        const bool isAbout = std::any_of(std::begin(fighters.at), std::end(fighters.at), [args](s8 at) {
            return at >= 0 && (static_cast<s32>(args[at]) == wld::btl::unit::BTLID_PARTY || static_cast<s32>(args[at]) == wld::btl::unit::BTLID_INVALID);
        });
        if (!isAbout) {
            return PCE_CALL_RUN;
        }
        // The scripts ask with these whether somebody is there: nobody is, and 0 would be a fighter's number.
        const char* const name = function->GetName();
        if (strcmp(name, "GetUnitId") == 0 || strcmp(name, "GetGuardKouraId") == 0) {
            *answer = static_cast<u32>(wld::btl::unit::BTLID_INVALID);
            return PCE_CALL_ANSWER;
        }
        *answer = 1;
        return IsAboutEnd(function) ? PCE_CALL_ANSWER : PCE_CALL_LEAVE_OUT;
    }
    const void* handle = nullptr;
    memcpy(&handle, args, sizeof(handle));
    const bool isEmpty = handle == nullptr || (s_Cares[id] == CARE_CHR ? static_cast<const wld::chr::ChrHandle*>(handle)->get() == nullptr
                                                                       : static_cast<const wld::fld::party::PartyHandle*>(handle)->get() == nullptr);
    if (!isEmpty) {
        return PCE_CALL_RUN;
    }
    if (s_IsOnlyAway.load(std::memory_order_relaxed)) {
        if (function->GetReturnTypeId() != asTYPEID_VOID) {
            return PCE_CALL_RUN;
        }
        static std::atomic<int> s_Said(0);
        if (s_Said++ < 20) {
            fprintf(stderr, "[missing partner] %s::%s left out\n", function->GetNamespace(), function->GetName());
        }
        return PCE_CALL_LEAVE_OUT;
    }
    if (IsAboutEnd(function)) {
        *answer = 1;
        return PCE_CALL_ANSWER;
    }
    return PCE_CALL_LEAVE_OUT;
}

}  // namespace paper_cut
}  // namespace pce

// The options of an Archipelago slot of the game's own world, as Paper Cut plays them (its ap_native_game_pc.c and
// ap_bribe_pc.c): what the game's rules, costs, ways and marks are like for such a slot, and Grubba's bribe. Each of them holds
// while the client is connected and the file is the slot's; otherwise everything is the game's own.
#include "world_slot.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "../add_on/scriptarray/scriptarray.h"
#include "encore/feature_events.h"
#include "encore/open_world.h"
#include "encore/slot_options.h"
#include "encore/story.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "mode_kit/kit.h"
#include "new_items/items.h"
#include "original_calls.h"
#include "port/ap_native.h"
#include "port/gc_numbers.h"
#include "port/open_world.h"
#include "port/open_world_host.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "script/tou_main.h"
#include "text_tags.h"
#include "tool_kit/world.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "world_numbers.h"
#include "world_open.h"

namespace pce {
namespace paper_cut {

// ---- a script beside the game's ----

void RunOpenWorldScript(const char* name, const char* declaration) {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/open_world.as");
    }
    if (s_Script.get() == nullptr) {
        return;
    }
    const as::ContextHandle context = as::g_Manager->createNamedContext(name, s_Script, declaration, 0, 0, as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        as::g_Manager->executeContext(context);
    }
}

bool RunRoomScript(const char* function) {
    const std::string declaration = std::string("void ") + function + "()";
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (script->m_Built && script->m_Module != nullptr && script->m_Module->GetFunctionByDecl(declaration.c_str()) != nullptr) {
            return as::g_Manager->createNamedContext(function, as::ScriptHandle(script), declaration.c_str(), 0, 0, as::CONTEXT_MAIN_THREAD).get() != nullptr;
        }
    }
    return false;
}

}  // namespace paper_cut
}  // namespace pce

namespace {

using namespace pce;
using original::Call;
using wld::btl::data::WEAPON;
using wld::fld::item::ItemData;

bool IsRoom(const char* map) { return strcmp(portOpenHostMap(), map) == 0; }
bool IsRoomOf(const char* area) { return strncmp(portOpenHostMap(), area, strlen(area)) == 0; }
int GetStepOf(const char* event) { return paper_cut::GetStoryStep(pouch::pce_FindStoryEvent(event)); }

// ---- the options ----

int s_Options[PORT_AP_OPT_COUNT];
bool s_HasOptions = false;
bool s_SkipsInterludes = false, s_SkipsPalace = false, s_HasPacks = false;

/** The game's own way. */
int GetPlain(int option) {
    return option == PORT_AP_OPT_EXP_PERCENT ? 100 : option == PORT_AP_OPT_BLUE_PIPES ? 1 : option == PORT_AP_OPT_BRIBE_DIRECTION ? -1 : 0;
}

bool HasOption(int option) { return portApNativeOption(option) != 0; }

// ---- star points ----

features::OnEvent s_StarPoints("star_points", [](s32 points) {
    const int percent = portApNativeOption(PORT_AP_OPT_EXP_PERCENT);
    return percent >= 0 && percent != 100 ? points * percent / 100 : points;
});

// ---- what badges and moves cost ----

/** A number of the game's tables that is the slot's now. */
struct Held {
    s32 own = 0;   // the game's
    s32 dealt = 0; // the slot's
};
struct HeldBadge : Held {
    ItemData* item = nullptr;
};
struct HeldWeapon : Held {
    WEAPON* weapon = nullptr;
};
std::vector<HeldBadge> s_Badges;
std::vector<HeldWeapon> s_Weapons;
const ItemData* s_ItemTable = nullptr;
struct Costs {
    unsigned seed = 0;
    int badgeBp = 0, badgeFp = 0, partnerFp = 0;
    bool isFirstAttackFree = false;
    bool operator==(const Costs& other) const {
        return seed == other.seed && badgeBp == other.badgeBp && badgeFp == other.badgeFp && partnerFp == other.partnerFp &&
               isFirstAttackFree == other.isFirstAttackFree;
    }
};
Costs s_Costs;           // as the server's client gave them
bool s_HasCosts = false, s_IsDealt = false;

const int FIRST_ATTACK = 0x141, UNUSED_DEFEND = 0x14f, UNUSED_DEFEND_P = 0x150;

// The partners' moves, in the order of Paper Cut's list: the draw goes by it.
const char* const PARTNER_MOVES[] = {
    "PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI", "PARTY_WEAPON_PKR_KISS",    "PARTY_WEAPON_PNK_SYUBIBIN_KOURA", "PARTY_WEAPON_PNK_LV2",
    "PARTY_WEAPON_PNK_LV3_TSURANUKI",   "PARTY_WEAPON_PWD_LV1",     "PARTY_WEAPON_PWD_LV3_KUMO",       "PARTY_WEAPON_PWD_LV2",
    "PARTY_WEAPON_PYS_LV1_SHOT",        "PARTY_WEAPON_PYS_LV2_MINIMINI", "PARTY_WEAPON_PYS_LV3",       "PARTY_WEAPON_PTR_LV1",
    "PARTY_WEAPON_PTR_LV2",             "PARTY_WEAPON_PTR_LV3",     "PARTY_WEAPON_PBM_LV1",            "PARTY_WEAPON_PBM_LV2",
    "PARTY_WEAPON_PBM_LV3",             "PARTY_WEAPON_PCR_KISS",    "PARTY_WEAPON_PCR_MADOWASE",       "PARTY_WEAPON_PCR_STEAL",
};
const int MOVE_COUNT = sizeof(PARTNER_MOVES) / sizeof(PARTNER_MOVES[0]);

unsigned Draw(unsigned* state) {
    *state = *state * 1103515245u + 12345u;
    return (*state >> 16) & 0x7fff;
}

/** Deals out the costs above 0 that take part: 1 among themselves, 2 each 0 to 6. */
void Deal(std::vector<int>* costs, int mode, unsigned seed, const std::vector<bool>& isKept) {
    std::vector<size_t> places;
    for (size_t i = 0; i < costs->size(); i++) {
        if ((*costs)[i] > 0 && (i >= isKept.size() || !isKept[i])) {
            places.push_back(i);
        }
    }
    unsigned state = seed;
    if (mode == 2) {
        for (size_t place : places) {
            (*costs)[place] = static_cast<int>(Draw(&state) % 7);
        }
    } else if (mode == 1) {
        for (int i = static_cast<int>(places.size()) - 1; i > 0; i--) {
            const int other = static_cast<int>(Draw(&state) % static_cast<unsigned>(i + 1));
            std::swap((*costs)[places[i]], (*costs)[places[other]]);
        }
    }
}

/** The game's own costs again, except where somebody else has changed one since. */
void LiftCosts() {
    if (wld::fld::data::GetItemTable() == s_ItemTable) {
        for (const HeldBadge& badge : s_Badges) {
            if (badge.item->needBp == badge.dealt) {
                badge.item->needBp = static_cast<s8>(badge.own);
            }
        }
    }
    for (const HeldWeapon& held : s_Weapons) {
        if (held.weapon->m_ItemValue == held.dealt) {
            held.weapon->m_ItemValue = held.own;
        }
    }
    s_Badges.clear();
    s_Weapons.clear();
    s_ItemTable = nullptr;
    s_IsDealt = false;
}

void DealCosts() {
    auto& weapons = wld::btl::data::g_WeaponTable;
    const ItemData* const table = wld::fld::data::GetItemTable();
    if (weapons.m_Sorted == nullptr || table == nullptr) {
        return;
    }
    std::vector<int> bp, fp, moves;
    std::vector<bool> isKept;
    std::vector<ItemData*> badges;
    for (int number = GC_BADGE_MIN; number < GC_BADGE_MAX; number++) {
        const char* const id = paper_cut::FindItem(number);
        ItemData* const item = id != nullptr ? const_cast<ItemData*>(wld::fld::item::GetData(id)) : nullptr;
        const WEAPON* const weapon = item != nullptr && item->weapon != nullptr ? weapons.Find(item->weapon) : nullptr;
        badges.push_back(item);
        bp.push_back(item != nullptr ? item->needBp : 0);
        fp.push_back(weapon != nullptr ? weapon->m_ItemValue : 0);
        isKept.push_back(number == FIRST_ATTACK || number == GC_ITEM_POWER_BOUNCE || number == UNUSED_DEFEND || number == UNUSED_DEFEND_P);
    }
    std::vector<const WEAPON*> own;
    for (const char* const name : PARTNER_MOVES) {
        const WEAPON* const weapon = weapons.Find(name);
        own.push_back(weapon);
        moves.push_back(weapon != nullptr ? weapon->m_ItemValue : 0);
    }
    const std::vector<int> ownBp = bp, ownFp = fp, ownMoves = moves;
    Deal(&bp, s_Costs.badgeBp, s_Costs.seed ^ 0x42504250u, isKept);
    Deal(&fp, s_Costs.badgeFp, s_Costs.seed ^ 0x46504650u, isKept);
    Deal(&moves, s_Costs.partnerFp, s_Costs.seed ^ 0x50465046u, {});
    if (s_Costs.isFirstAttackFree) {
        bp[FIRST_ATTACK - GC_BADGE_MIN] = 0;
    }
    s_ItemTable = table;
    for (size_t i = 0; i < badges.size(); i++) {
        if (badges[i] != nullptr && bp[i] != ownBp[i]) {
            HeldBadge held;
            held.item = badges[i], held.own = ownBp[i], held.dealt = bp[i];
            s_Badges.push_back(held);
        }
    }
    for (int i = 0; i < weapons.m_Count; i++) {
        WEAPON* const weapon = weapons.m_Sorted[i]->m_Data;
        if (weapon == nullptr || weapon->m_ItemValue <= 0) {
            continue;
        }
        HeldWeapon held;
        held.weapon = weapon, held.own = held.dealt = weapon->m_ItemValue;
        if (weapon->m_ItemId != nullptr && strncmp(weapon->m_ItemId, "ITEM_BADGE_", 11) == 0) {
            for (size_t b = 0; b < badges.size(); b++) {
                if (badges[b] != nullptr && strcmp(badges[b]->id, weapon->m_ItemId) == 0 && ownFp[b] == held.own) {
                    held.dealt = fp[b];
                }
            }
        } else if (weapon->m_MsgName != nullptr) {
            // A move can have several weapons: the lesser ones cost their share.
            for (int m = 0; m < MOVE_COUNT; m++) {
                if (own[m] != nullptr && own[m]->m_MsgName != nullptr && ownMoves[m] > 0 && strcmp(own[m]->m_MsgName, weapon->m_MsgName) == 0) {
                    held.dealt = held.own * moves[m] / ownMoves[m];
                    break;
                }
            }
        }
        if (held.dealt != held.own) {
            s_Weapons.push_back(held);
        }
    }
    s_IsDealt = true;
    fprintf(stderr, "[ap] the seed's costs: badge BP %d, badge FP %d, partner FP %d, First Attack %s: %d badges and %d moves changed\n",
            s_Costs.badgeBp, s_Costs.badgeFp, s_Costs.partnerFp, s_Costs.isFirstAttackFree ? "0 BP" : "as the game",
            static_cast<int>(s_Badges.size()), static_cast<int>(s_Weapons.size()));
}

/** Luigi's challenge holds the badges at 1 BP: theirs come back when it has let them go. */
void HoldCosts() {
    const bool wants = portApNativeOn() != 0 && s_HasCosts && !(s_Costs == Costs{s_Costs.seed, 0, 0, 0, false});
    if (s_IsDealt && (!wants || wld::fld::data::GetItemTable() != s_ItemTable)) {
        LiftCosts();
    }
    if (wants && !s_IsDealt) {
        DealCosts();
    }
    for (const HeldBadge& badge : s_Badges) {
        if (badge.item->needBp == badge.own) {
            badge.item->needBp = static_cast<s8>(badge.dealt);
        }
    }
    for (const HeldWeapon& held : s_Weapons) {
        if (held.weapon->m_ItemValue == held.own) {
            held.weapon->m_ItemValue = held.dealt;
        }
    }
}

// ---- hidden blocks and panels shown ----

bool CanFlip() {
    as::Context::current()->done();
    return pouch::g_PouchData->getBootsLv() >= 2;
}
void SayMark(bool isPanel, s32 count) {
    as::Context::current()->done();
    static s32 s_Last[2] = {-1, -1};
    if (s_Last[isPanel ? 1 : 0] != count) {
        s_Last[isPanel ? 1 : 0] = count;
        fprintf(stderr, "[ap] %s: %d %s shown\n", portOpenHostMap(), static_cast<int>(count), isPanel ? "panels" : "hidden blocks");
    }
}

// ---- the sewers' warp pipes ----

/** The remake has one blue switch for all of them, in the pipes' own room. */
void RemoveSwitch() {
    if (HasOption(PORT_AP_OPT_BLUE_PIPES) || !IsRoom("tik_22")) {
        return;
    }
    for (wld::chr::Chr& chr : wld::fld::g_Manager->m_MobjManager->m_ChrList) {
        auto* const object = static_cast<wld::fld::mobj::Mobj*>(&chr);
        if (object->m_Dispos != nullptr && object->m_Dispos->kind != nullptr && strcmp(object->m_Dispos->kind, "スイッチ青") == 0 &&
            object->m_StateId != wld::fld::mobj::MOBJ_STATE_ZOMBIE) {
            // As a script's mobj::Delete does it.
            object->m_ModelLoads.m_Model->m_Visible = false;
            object->m_StateId = wld::fld::mobj::MOBJ_STATE_ZOMBIE;
            object->m_StateManager->change(wld::fld::mobj::MOBJ_STATE_ZOMBIE);
            fprintf(stderr, "[ap] blue pipe warp off: the switch in %s isn't there\n", portOpenHostMap());
        }
    }
}

// ---- cooking with whatever Mario ever had ----

original::OnCall s_CookList(original::OPEN_WORLD, "pouch::GetHaveItemList", [](const Call& call) {
    if (!call.isFirst() || !HasOption(PORT_AP_OPT_COOKSANITY) || !IsRoom("gor_01") ||
        (!call.isBy("make_item_tbl") && !call.isBy("pouch_get_have_item_kind"))) {
        return PCE_CALL_RUN;
    }
    CScriptArray* const list = call.get<CScriptArray*>(0);
    list->Resize(0);
    std::vector<std::string> held;
    for (const std::string& item : pouch::g_PouchData->haveItems) {
        if (item != pouch::ITEM_NULL && !item.empty()) {
            held.push_back(item);
        }
    }
    const size_t carried = held.size();
    for (const ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        if (strncmp(item->id, "ITEM_USE_", 9) == 0 && std::find(held.begin(), held.begin() + carried, item->id) == held.begin() + carried &&
            wld::fld::item::IsCollected(as::string(item->id))) {
            held.push_back(item->id);
        }
    }
    for (const std::string& item : held) {
        as::string name(item.c_str());
        list->InsertLast(&name);
    }
    list->Release();
    return call.answer(0);
});

// ---- one item for all that a Trouble asks for ----

const char COURAGE_PACK[] = "PCE_COURAGE_SHELL_PACK", TRUNK_PACK[] = "PCE_BATTLE_TRUNK_PACK";
const char SHELL[] = "ITEM_USE_KATIKATI_KOURA", TRUNKS[] = "ITEM_KEY_SENSYU_PANTS";

bool HasPack(const char* pack) { return portApNativeOn() != 0 && s_HasPacks && pouch::g_PouchData->checkItem(pack) != 0; }

// Plenn T. counts the shells handed over, five for his reward: the pack is the batch, so one shell for his list and the count one
// short of five.
original::OnCall s_Shells(original::OPEN_WORLD, "item::CheckPouch", [](const Call& call) {
    if (!call.isFirst() || !IsRoom("gor_01") || !call.isBy("_iri_09_tentyo_talk_02") || strcmp(call.getText(0), SHELL) != 0 ||
        !HasPack(COURAGE_PACK)) {
        return PCE_CALL_RUN;
    }
    pouch::PouchData* const pouch = pouch::g_PouchData;
    if (pouch->checkItem(SHELL) == 0 && (!pouch->canGetItem(SHELL) || !pouch->getItem(SHELL))) {
        fprintf(stderr, "[ap] Courage Shell Pack: no room for the shell that Plenn T. takes; kept\n");
        return PCE_CALL_RUN;
    }
    if (pouch::g_Switch->getGsw("GSW_IRI_09_FLOWER") < 4) {
        pouch::g_Switch->setGsw("GSW_IRI_09_FLOWER", 4);
    }
    pouch->removeItem(COURAGE_PACK);
    fprintf(stderr, "[ap] Courage Shell Pack handed to Plenn T.\n");
    return PCE_CALL_RUN;
});

// Jolene looks whether the storeroom was cleared and Mario has no trunks left.
original::OnCall s_Trunks(original::OPEN_WORLD, "pouch::GetKeyItemList", [](const Call& call) {
    if (call.isFirst() && IsRoom("tou_05") && call.isBy("talk_irai_13") && HasPack(TRUNK_PACK) && pouch::g_PouchData->checkItem(TRUNKS) == 0) {
        pouch::g_Switch->setGswf("GSWF_IRI_13_TALK_KINOSIKOWA", true);
        pouch::g_Switch->setGswf("GSWF_IRI_13_RENRAKU", true);
        pouch::g_PouchData->removeItem(TRUNK_PACK);
        fprintf(stderr, "[ap] Battle Trunk Pack handed to Jolene\n");
    }
    return PCE_CALL_RUN;
});

// ---- Grubba's bribe ----

const int GRUBBA = 0, JOLENE = 1;
const char* const SPEAKERS[] = {"ガンス", "キノシコワ"};
enum DealKind { DEAL_NONE, DEAL_BRIBE, DEAL_WAVE_ON };
const int LAST_PLACE = 20;    // the lowest place offered: the minor league's last
const int FIRST_MINOR = 11;

struct Bribe {
    int who = 0, direction = 0, cost = 0;
    int rank = 0, least = 0, most = 0;
};
Bribe s_Bribe;

/** Mario's place on the board, and how many it has. With a target above -1 he is put there. */
int SetRank(int target, int* places) {
    using namespace tou_main;
    if (!IsRoom("tou_05") || g_Ranking.fighters == nullptr) {
        return -1;
    }
    const auto findMario = [] {
        int place = 0;
        while (place < g_Ranking.count && !g_Ranking.fighters[place].inactive) {
            place++;
        }
        return place;
    };
    const auto getRank = [&] {
        int rank = 0;
        for (int i = 0; i < g_Ranking.count && !g_Ranking.fighters[i].inactive; i++) {
            rank += g_Ranking.fighters[i].excluded ? 0 : 1;
        }
        return rank;
    };
    const int mario = findMario(), rank = getRank();
    if (mario >= g_Ranking.count) {
        return -1;
    }
    *places = 0;
    for (int i = 0; i < g_Ranking.count; i++) {
        *places += g_Ranking.fighters[i].excluded ? 0 : 1;
    }
    if (target < 0 || target >= *places || target == rank) {
        return rank;
    }
    if (target < rank) {
        int above = 0;
        for (int i = 0; i < mario; i++) {
            if (!g_Ranking.fighters[i].excluded && above++ >= target) {
                g_Ranking.fighters[i].won = true;
            }
        }
    } else {
        int left = target - rank;
        for (int i = mario + 1; i < g_Ranking.count && left > 0; i++) {
            if (!g_Ranking.fighters[i].excluded) {
                g_Ranking.fighters[i].won = false;
                left--;
            }
        }
    }
    // The last rule was kept and the last opponent is forgotten: the next one is the one just above.
    pouch::g_Switch->setGswf("GSWF_TOU_CHECK_RULE_OK", true);
    pouch::g_Switch->setGswf("GSWF_TOU_MATCH_RESULT_OK", false);
    UpdateRanking();
    return getRank();
}

int GetPrice(int target) {
    const bool isUp = target < s_Bribe.rank;
    if ((s_Bribe.direction == 0 && !isUp) || (s_Bribe.direction == 1 && isUp)) {
        return 0;
    }
    return std::abs(s_Bribe.rank - target) * s_Bribe.cost;
}

DealKind GetDeal(int who) {
    if (!IsRoom("tou_05") || (!portApNativeOn() && !portOpenApFile())) {
        return DEAL_NONE;
    }
    const int story = portOpenOn() ? portOpenStoryNow(3) : portOpenHostStory();
    const int trouble = pouch::g_Switch->getGsw("GSW_IRI_NUM");
    if (who == GRUBBA) {
        if (story <= GetStepOf("STG3_06") || story >= GetStepOf("STG3_30")) {
            return DEAL_NONE;
        }
        if (story >= GetStepOf("STG3_21")) {
            return DEAL_WAVE_ON;  // the title match is set
        }
    } else if (story < GetStepOf("STG3_34") || !pouch::g_Switch->getGswf("GSWF_TOU_05_RE_REENTRY") || trouble == 13 || trouble == 23) {
        return DEAL_NONE;
    }
    const DealKind without = who == GRUBBA ? DEAL_WAVE_ON : DEAL_NONE;
    int places = 0;
    const int rank = SetRank(-1, &places), direction = portApNativeOption(PORT_AP_OPT_BRIBE_DIRECTION);
    if (direction < 0 || portStateSyncOn() || rank < 0) {
        return without;
    }
    s_Bribe.who = who;
    s_Bribe.direction = direction;
    s_Bribe.cost = portApNativeOption(PORT_AP_OPT_BRIBE_COST);
    s_Bribe.rank = rank;
    s_Bribe.least = (who == GRUBBA ? story >= GetStepOf("STG3_20") : pouch::g_Switch->getGswf("GSWF_TOU_RE_UP_LEAGUE")) ? 1 : FIRST_MINOR;
    s_Bribe.most = std::min(places - 1, LAST_PLACE);
    return rank <= 0 || s_Bribe.most <= s_Bribe.least ? without : DEAL_BRIBE;
}

/** A line of Paper Cut's with its numbers, for the game's windows; the marks that end a page there have no meaning in a page's text. */
std::u16string Say(const char* english, int first = 0, int second = 0) {
    std::string line = portTrMessage(english);
    for (const char* const mark : {"<k>", "<o>"}) {
        for (size_t at; (at = line.find(mark)) != std::string::npos;) {
            line.erase(at, strlen(mark));
        }
    }
    for (size_t at; (at = line.find("<p>")) != std::string::npos;) {
        line.replace(at, 3, "\n");
    }
    char text[1024];
    snprintf(text, sizeof(text), line.c_str(), first, second);
    return paper_cut::ToGameText(text);
}

const char* const HELLO[] = {
    "Gonzales! Looking for a little shortcut, huh? I like it!<p>You're No. %d right now. Grease my palm, and I'll put you wherever you want "
    "on the board.",
    "Mr. Grubba's old arrangement? The office still honors it, I'm afraid.<p>You're No. %d at the moment."};
const char* const ASK[] = {"So, where do you wanna be?<o>", "Which place would you like?<o>"};
const char* const PAID[] = {"Pleasure doing business! You're No. %d now. And hey... this never happened, got it?<k>",
                            "Done. You're No. %d now. Please don't make a habit of this.<k>"};
const char* const SHORT[] = {"Heh, your pockets are a little light, Gonzales. Come back with more coins!<k>", "You don't have enough coins, I'm afraid.<k>"};
const char* const DECLINED[] = {"Suit yourself! My door's always open... for the right price.<k>", "Very well.<k>"};
const char WAVE_ON[] = "Busy, busy! Go out there and win me some matches, Gonzales!<k>";

using features::Page;
typedef std::vector<Page::Row> Rows;

void AddSpeaker(Page* page) { page->speaker = SPEAKERS[s_Bribe.who]; }

void SayOnly(const std::u16string& text) {
    features::CloseAllPages();
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return Rows(); };
    AddSpeaker(&page);
    features::OpenPage(page);
}
void Decline() { SayOnly(Say(DECLINED[s_Bribe.who])); }

void Pay(int target) {
    const int price = GetPrice(target);
    s16* const coins = &pouch::g_PouchData->coin;
    if (*coins < price) {
        SayOnly(Say(SHORT[s_Bribe.who]));
        return;
    }
    *coins = static_cast<s16>(*coins - price);
    int places = 0;
    const int now = SetRank(target, &places);
    fprintf(stderr, "[ap] Grubba's bribe: No. %d -> No. %d for %d coins: now No. %d (%d coins left)\n", s_Bribe.rank, target, price, now, *coins);
    SayOnly(Say(PAID[s_Bribe.who], now));
}

void OpenConfirm(int target) {
    Page page;
    page.text = [target] {
        const int price = GetPrice(target);
        return price > 0 ? Say("No. %d, then. That's %d coins.<o>", target, price) : Say("No. %d, then. That one's free.<o>", target);
    };
    page.rows = [target] {
        const bool isFree = GetPrice(target) == 0;
        return Rows{{Say(isFree ? "Go ahead" : "Pay"), [target] { Pay(target); }}, {Say(isFree ? "Never mind" : "Don't pay"), Decline}};
    };
    AddSpeaker(&page);
    features::OpenPage(page);
}

void OpenPlaces(int first) {
    Page page;
    page.text = [] { return Say(ASK[s_Bribe.who]); };
    page.rows = [first] {
        Rows rows;
        for (int place = std::max(first, s_Bribe.least); place <= std::min((first - 1) / 5 * 5 + 5, s_Bribe.most); place++) {
            if (place != s_Bribe.rank) {
                const int price = GetPrice(place);
                rows.push_back({price > 0 ? Say("No. %d: %d coins", place, price) : Say("No. %d: free", place), [place] { OpenConfirm(place); }});
            }
        }
        rows.push_back({Say("Never mind"), Decline});
        return rows;
    };
    AddSpeaker(&page);
    features::OpenPage(page);
}

void OpenBribe() {
    Page page;
    page.text = [] {
        const char* const price = s_Bribe.cost == 0        ? "Moving up or down is free."
                                  : s_Bribe.direction == 0 ? "Moving up costs %d coins a place. Moving down is free."
                                  : s_Bribe.direction == 1 ? "Moving down costs %d coins a place. Moving up is free."
                                                           : "Moving up or down costs %d coins a place.";
        return Say(HELLO[s_Bribe.who], s_Bribe.rank) + u"\n" + Say(price, s_Bribe.cost) + u"\n" + Say(ASK[s_Bribe.who]);
    };
    page.rows = [] {
        Rows rows;
        for (int block = 0; block < 4; block++) {
            const int first = std::max(block * 5 + 1, s_Bribe.least), last = std::min(block * 5 + 5, s_Bribe.most);
            if (first > last || (first == last && first == s_Bribe.rank)) {
                continue;
            }
            rows.push_back({first == last ? Say("No. %d", first) : Say("No. %d to %d", first, last), [first] { OpenPlaces(first); }});
        }
        rows.push_back({Say("Never mind"), Decline});
        return rows;
    };
    AddSpeaker(&page);
    features::OpenPage(page);
}

/** Mario talks to who is at the desk. False: nothing of this is on, and the game's own talk is to go on. */
bool TalkBribe(s32 who) {
    as::Context::current()->done();
    const DealKind deal = GetDeal(who);
    s_Bribe.who = who;
    if (deal == DEAL_WAVE_ON) {
        SayOnly(Say(WAVE_ON));
    } else if (deal == DEAL_BRIBE) {
        fprintf(stderr, "[ap] Grubba's bribe: offered by %s: Mario No. %d, places %d to %d, %d coins a place\n", who == GRUBBA ? "Grubba" : "Jolene",
                s_Bribe.rank, s_Bribe.least, s_Bribe.most, s_Bribe.cost);
        OpenBribe();
    }
    return deal != DEAL_NONE;
}
math::Vec3 GetDeskPlace() {
    as::Context::current()->done();
    return modes::ToRoom("tou_05", 120.0f, 0.0f, 0.0f);
}

/** Grubba is out of sight between his own scenes: he stands at his desk, and the desk is talked across. */
void PutBribe() {
    static bool s_IsPut = false;
    static int s_Wait = 0;
    if (!IsRoom("tou_05")) {
        s_IsPut = false;
        s_Wait = 0;
        return;
    }
    if (s_IsPut || ++s_Wait < 3 || pouch::g_Switch->getGswf("GSWF_TOU_SYOUKAKU_EVT")) {
        return;
    }
    const int who = GetDeal(GRUBBA) != DEAL_NONE ? GRUBBA : GetDeal(JOLENE) == DEAL_BRIBE ? JOLENE : -1;
    if (who >= 0) {
        s_IsPut = true;
        paper_cut::RunOpenWorldScript("pce_bribe", who == GRUBBA ? "void open_world::PutGrubba()" : "void open_world::PutJolene()");
        fprintf(stderr, "[ap] Grubba's bribe: the desk talks to %s\n", who == GRUBBA ? "Grubba" : "Jolene");
    }
}

as::RegisterNamespace s_Namespace("open_world");
as::RegisterGlobalFunction s_CanFlip("open_world", asFUNCTION(CanFlip), "bool CanFlip()");
as::RegisterGlobalFunction s_SayMark("open_world", asFUNCTION(SayMark), "void SayMark(bool isPanel, int count)");
as::RegisterGlobalFunction s_TalkBribe("open_world", asFUNCTION(TalkBribe), "bool TalkBribe(int who)");
as::RegisterGlobalFunction s_GetDeskPlace("open_world", asFUNCTION(GetDeskPlace), "math::Vec3 GetDeskPlace()");

features::EachFrame s_Frame([] {
    if (!features::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    static bool s_HasTexts = false;
    if (!s_HasTexts) {
        s_HasTexts = true;
        features::SetText(COURAGE_PACK, features::ToWide(portTr("Courage Shell Pack")));
        features::SetText(TRUNK_PACK, features::ToWide(portTr("Battle Trunk Pack")));
    }
    static unsigned s_Count = 0;
    s_Count++;
    if (s_Count % 15 == 0) {
        HoldCosts();
    }
    if (portOpenHostInRoom() == 0 || pouch::g_PouchData->inBattle || (!portApNativeOn() && !portOpenApFile())) {
        return;
    }
    if (s_Count % 15 == 0) {
        RemoveSwitch();
        PutBribe();
    }
    // As often as Paper Cut shows them, while Mario can see to it.
    if (features::IsFieldFree()) {
        if (s_Count % 40 == 0 && HasOption(PORT_AP_OPT_BLOCKS_VISIBLE)) {
            paper_cut::RunOpenWorldScript("pce_blocks", "void open_world::ShowBlocks()");
        }
        if (s_Count % 50 == 0 && HasOption(PORT_AP_OPT_PANEL_HINTS)) {
            paper_cut::RunOpenWorldScript("pce_panels", "void open_world::ShowPanels()");
        }
    }
});

}  // namespace

s32 pce_GetEscapeRate(s32 rate) { return HasOption(PORT_AP_OPT_FULL_RUN_BAR) ? 100 : rate; }
bool pce_IsFastOnMoon() { return HasOption(PORT_AP_OPT_MOON_SPEED); }
bool pce_KeepsEveryCondition() { return HasOption(PORT_AP_OPT_SUCCEED_CONDITIONS); }

namespace pce {
namespace paper_cut {

bool HasSlotPeekaboo() { return HasOption(PORT_AP_OPT_PEEKABOO); }

bool ChangeSlotExit(wld::fld::maplink::LinkNode* link) {
    if (portApNativeOn() == 0) {
        return false;
    }
    if (HasOption(PORT_AP_OPT_EPILOGUE_SKIP) && IsRoomOf("las_") && link->m_NextMap.compare(0, 4, "las_") != 0 &&
        pouch::GswEvent().get_v() == "STG8_END") {
        pouch::GswEvent().set_v("STG9_00");
        fprintf(stderr, "[ap] epilogue skip: %s -> end_00\n", portOpenHostMap());
        link->m_NextMap = "end_00";
        link->m_NextName = "";
        return true;
    }
    const int story = portOpenOn() ? portOpenChapterStory(8) : portOpenHostStory();
    const int lock = GetStepOf("STG8_14");
    if (s_SkipsPalace && link->m_NextMap == "las_00" && (IsRoomOf("tik_") || IsRoomOf("sys_")) && story < lock) {
        if (portOpenOn()) {
            portOpenSetChapterStory(8, lock);
        } else {
            pouch::GswEvent().set_v("STG8_14");
        }
        fprintf(stderr, "[ap] palace skip: las_00 -> las_28\n");
        link->m_NextMap = "las_28";
        link->m_NextName = "w_bero";
        return true;
    }
    return false;
}

const char* FindTroublePack(int number) {
    return number == PORT_AP_ROM_COURAGE_PACK ? COURAGE_PACK : number == PORT_AP_TRUNK_PACK_HELD ? TRUNK_PACK : nullptr;
}

void AddTroublePacks() {
    for (const char* const pack : {COURAGE_PACK, TRUNK_PACK}) {
        new_items::PutThing(pack, TRUNKS, pack, pack);
    }
    // A thing to keep, like the trunks, with the shell's own picture.
    ItemData* const shells = const_cast<ItemData*>(wld::fld::item::GetData(COURAGE_PACK));
    const ItemData* const shell = wld::fld::item::GetData(SHELL);
    if (shells != nullptr && shell != nullptr) {
        shells->icon = shell->icon;
    }
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portApNativeSetOption(int option, int value) {
    if (option < 0 || option >= PORT_AP_OPT_COUNT) {
        return;
    }
    if (!s_HasOptions) {
        s_HasOptions = true;
        for (int i = 0; i < PORT_AP_OPT_COUNT; i++) {
            s_Options[i] = GetPlain(i);
        }
    }
    if (s_Options[option] != value) {
        fprintf(stderr, "[ap] option %d: %d\n", option, value);
    }
    s_Options[option] = value;
}

int portApNativeOption(int option) {
    if (option < 0 || option >= PORT_AP_OPT_COUNT) {
        return 0;
    }
    return portApNativeOn() != 0 && s_HasOptions ? s_Options[option] : GetPlain(option);
}

void portApNativeRules(int skipInterludes, int palaceSkip) {
    s_SkipsInterludes = skipInterludes != 0;
    s_SkipsPalace = palaceSkip != 0;
}
int portApNativeSkipInterludes(void) { return portApNativeOn() != 0 && s_SkipsInterludes ? 1 : 0; }

void portApNativeTroubles(int on) { s_HasPacks = on != 0; }

void portApNativeCosts(unsigned seed, int badgeBp, int badgeFp, int partnerFp, int firstAttackZero) {
    const Costs costs = {seed, badgeBp, badgeFp, partnerFp, firstAttackZero != 0};
    if (s_HasCosts && !(costs == s_Costs)) {
        LiftCosts();
    }
    s_Costs = costs;
    s_HasCosts = true;
}
void portApNativeCostsOff(void) {
    s_HasCosts = false;
    LiftCosts();
}

// Here the marks are shown by the frame's own turn above.
void portApNativeBlocksFrame(void) {}
void portApNativePanelsFrame(void) {}

}  // extern "C"

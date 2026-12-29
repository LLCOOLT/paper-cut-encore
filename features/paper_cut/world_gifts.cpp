// What somebody hands over in a scene, where a seed has put another thing. The game's scripts stay as they are: the thing they
// make is another one (world_placing.cpp), coins they count out become that thing, and where a partner would join, his scene
// ends with it lying beside Mario.
#include "world_gifts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <map>
#include <string>

#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "port/open_world.h"
#include "port/save_access.h"
#include "port/open_world_host.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shop/shop.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "world_open.h"
#include "world_places.h"

namespace {

using namespace pce::paper_cut;

// ---- coins that are counted out ----

/** The thing that a script shows as coins, until it adds them. */
struct Gift {
    std::string item;  // "" for the coins themselves
    std::string flag;
    bool isWaiting = false;
    int had = 0;  // of this thing, before it was shown
};
Gift s_Gift;

int s_Trouble = 0;
std::chrono::steady_clock::time_point s_AskedAt;

// ---- partners ----

/** Whose scene is in which file of the game's scripts, and what he says after he has joined. */
const struct {
    int partner;
    const char* script;
    const char* lines[2];
} JOININGS[] = {
    {pouch::PARTY_NOKOTARO, "hei_01_NokotarouNakama", {"stg1_hei_09", nullptr}},
    {pouch::PARTY_CLOUD, "win_04_CloudaNakama", {nullptr, nullptr}},
    {pouch::PARTY_YOSHI, "tou_10_ChibiYoshiNakama", {nullptr, nullptr}},
    {pouch::PARTY_VIVIAN, "usu_00_VivianNakama", {"stg4_usu_123", "stg4_usu_124"}},
    {pouch::PARTY_BARREL, "muj_05_BareruNakama", {nullptr, nullptr}},
    {pouch::PARTY_CHUCHULINA, "gor_01_Irai", {nullptr, nullptr}},
};

/** The scene of this partner was played, and what it gave instead may still lie there. */
std::string GetDueFlag(int partner) { return "GSWF_PCE_DUE_" + std::to_string(partner); }

/** In place of the lesson that begins with his joining. */
void StandIn(s32 partner, as::string npcName) {
    as::Context::current()->done();
    if (wld::fld::npc::Npc* const npc = wld::fld::g_Manager->m_NpcManager->find(npcName.c_str())) {
        npc->hide();
    }
    pouch::g_Switch->setGswf(GetDueFlag(partner).c_str(), true);
    if (partner == pouch::PARTY_YOSHI) {
        portSaveFlagPut(PORT_OPEN_YOSHI_PLACE, 0);  // (its thing is still to come)
    }
    fprintf(stderr, "[open] partner %d's scene gives something else\n", static_cast<int>(partner));
}
as::RegisterGlobalFunction s_StandIn("pce_open", asFUNCTION(StandIn), "void StandIn(int partner, string npc)");

/** The scenes call the lesson as a function of another file: each is led to the one it needs, as the seed of the file in play has it. */
void LeadLessons() {
    asIScriptFunction* const standIn = as::g_Engine->GetGlobalFunctionByDecl("void pce_open::StandIn(int, string)");
    for (asUINT m = 0; standIn != nullptr && m < as::g_Engine->GetModuleCount(); m++) {
        asIScriptModule* const module = as::g_Engine->GetModuleByIndex(m);
        const char* const name = module != nullptr ? module->GetName() : nullptr;
        for (const auto& joining : JOININGS) {
            if (name == nullptr || strstr(name, joining.script) == nullptr) {
                continue;
            }
            const asUINT count = module->GetImportedFunctionCount();
            for (asUINT i = 0; i < count; i++) {
                const char* const text = module->GetImportedFunctionDeclaration(i);
                if (text == nullptr || strstr(text, "all_party_lecture") == nullptr) {
                    continue;
                }
                const std::string declaration = text;
                asIScriptModule* const source = as::g_Engine->GetModule(module->GetImportedFunctionSourceModule(i));
                std::string flag;
                asIScriptFunction* const lesson = GetPartnerGift(joining.partner, &flag) != nullptr ? standIn
                                                  : source != nullptr                               ? source->GetFunctionByDecl(declaration.c_str())
                                                                                                    : nullptr;
                if (lesson != nullptr && module->BindImportedFunction(i, lesson) < 0) {
                    fprintf(stderr, "[open] %s: its lesson can't be led elsewhere\n", name);
                }
            }
        }
    }
}

/** A thing falls beside Mario and stays until he takes it, which sets the flag. */
void Drop(const char* gift, const std::string& flag) {
    static wld::fld::item::ItemHandle s_Lying;
    wld::fld::item::Manager* const items = wld::fld::g_Manager->m_ItemManager;
    wld::fld::player::Player* const player = pce::features::GetPlayer();
    if (player == nullptr || s_Lying.get() != nullptr) {
        return;
    }
    wld::fld::item::SetupParam param;
    param.name = "pce_gift";
    param.itemId = gift;
    param.pos = player->getPos() + math::Vec3(0.0f, 8.0f, 0.0f);
    param.getFlag = flag.c_str();
    s_Lying = items->entry(&param);
    if (s_Lying.get() != nullptr) {
        fprintf(stderr, "[open] %s falls beside Mario\n", gift);
    }
}

/** What such a scene gave lies beside Mario until he takes it, in this room or the next. */
void DropDue() {
    for (const auto& joining : JOININGS) {
        std::string flag;
        if (!pouch::g_Switch->getGswf(GetDueFlag(joining.partner).c_str())) {
            continue;
        }
        const char* const gift = GetPartnerGift(joining.partner, &flag);
        if (gift == nullptr || pouch::g_Switch->getGswf(flag.c_str())) {
            pouch::g_Switch->setGswf(GetDueFlag(joining.partner).c_str(), false);
            continue;
        }
        Drop(gift, flag);
        return;
    }
}

/** Mousimilian has nothing to give for his Trouble: what the seed put there comes once it is over. */
void PayMousimilian() {
    if (pouch::g_PouchData->mapName != "gor_01" || !pouch::g_Switch->getGswf("GSWF_IRI_COMP_05")) {
        return;
    }
    std::string flag;
    bool isSold = false;
    const char* const gift = GetSceneItem("gor_01", "", &flag, &isSold);
    if (gift != nullptr && gift[0] != '\0') {
        Drop(gift, flag);
    }
}

pce::features::EachFrame s_Frame([] {
    static int s_Wait = 0;
    if (!pce::features::IsInGame() || pouch::g_Switch == nullptr || pouch::g_PouchData == nullptr || as::g_Engine == nullptr) {
        s_Gift = Gift();
        return;
    }
    if (++s_Wait < 30) {
        return;
    }
    s_Wait = 0;
    LeadLessons();
    if (pce::features::IsFieldFree()) {
        PayMousimilian();
    }
    if (pce_IsOpenWorld() && pce::features::IsFieldFree()) {
        DropDue();
    }
});

// ---- shelves that sell a find once ----

struct Shelf {
    std::string item, flag;
    bool isSoldOut;  // by one sale
};
std::vector<Shelf> s_Shelves;  // of the shop Mario is in
std::map<int, std::pair<std::string, std::string>> s_Owns;  // what its shelves sell, and what the game has there

}  // namespace

namespace pce {
namespace paper_cut {

int GetPaidTrouble() { return std::chrono::steady_clock::now() - s_AskedAt < std::chrono::seconds(1) ? s_Trouble : 0; }

void SetGift(const std::string& item, const std::string& flag) {
    s_Gift.item = item;
    s_Gift.flag = flag;
    s_Gift.isWaiting = true;
    s_Gift.had = item.empty() || pouch::g_PouchData == nullptr ? 0 : pouch::g_PouchData->checkItem(item.c_str());
}

void NotePartnerPlace(int partner) {
    std::string flag;
    if (GetPartnerGift(partner, &flag) == nullptr && !flag.empty()) {
        pouch::g_Switch->setGswf(flag.c_str(), true);
    }
}

void ForgetShelves() {
    s_Shelves.clear();
    s_Owns.clear();
}
void NoteShelfOwn(int shelf, const std::string& item, const std::string& own) { s_Owns[shelf] = {item, own}; }
const char* GetShelfOwn(const char* item) {
    const auto found = s_Owns.find(shop::g_ShopWork.m_CurrentGoods);
    return found != s_Owns.end() && found->second.first == item && found->second.second != item ? found->second.second.c_str() : nullptr;
}
void AddShelf(const std::string& item, const std::string& flag, bool isSoldOut) { s_Shelves.push_back({item, flag, isSoldOut}); }

}  // namespace paper_cut
}  // namespace pce

void pce_NoteParameter(const char* id) {
    static const char START[] = "IRI_REWARD_";
    if (strncmp(id, START, sizeof(START) - 1) == 0) {
        s_Trouble = atoi(id + sizeof(START) - 1);
        s_AskedAt = std::chrono::steady_clock::now();
    }
}

const char* pce_GetGiftForCoins() { return s_Gift.isWaiting && !s_Gift.item.empty() ? s_Gift.item.c_str() : nullptr; }

bool pce_GivesGiftForCoins() {
    if (!s_Gift.isWaiting) {
        return false;
    }
    const Gift gift = s_Gift;
    s_Gift = Gift();
    pouch::g_Switch->setGswf(gift.flag.c_str(), true);
    if (gift.item.empty()) {
        return false;
    }
    fprintf(stderr, "[randomizer] %s instead of coins\n", gift.item.c_str());
    GiveOrOwe(gift.item.c_str(), gift.had);
    return true;
}

void pce_TookGift(const wld::fld::item::Item* item) {
    if (strncmp(item->m_GetFlag.c_str(), "GSWF_PCE_", 9) == 0) {
        pouch::g_Switch->setGswf(item->m_GetFlag.c_str(), true);
    }
}

bool pce_LeavesLineOut(const char* line) {
    if (!pce_IsOpenWorld()) {
        return false;
    }
    for (const auto& joining : JOININGS) {
        for (const char* own : joining.lines) {
            if (own != nullptr && strncmp(line, own, strlen(own)) == 0 && pouch::g_PouchData->followingParty != joining.partner) {
                return true;  // he would say it, and he isn't there
            }
        }
    }
    return false;
}

bool pce_IsSoldOnce(const char* id) {
    for (const Shelf& shelf : s_Shelves) {
        if (shelf.item == id && shelf.isSoldOut) {
            return true;
        }
    }
    return false;
}

void pce_SoldOnce(const char* id) {
    for (size_t i = 0; i < s_Shelves.size(); i++) {
        if (s_Shelves[i].item == id) {
            pouch::g_Switch->setGswf(s_Shelves[i].flag.c_str(), true);
            // The shelf is empty, as after a book of Luigi's, and has its stock again when Mario comes back.
            shop::ShopWork& work = shop::g_ShopWork;
            if (s_Shelves[i].isSoldOut && work.m_CurrentGoods >= 0 && work.m_CurrentGoods < work.m_GoodsCount) {
                work.m_GoodsFlags[work.m_CurrentGoods] |= shop::GOODS_FLAG_GONE;
            }
            s_Shelves.erase(s_Shelves.begin() + static_cast<long>(i));
            return;
        }
    }
}

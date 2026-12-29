// What happens between the battles of a run: the reward after one, shops, events, inns and chests, the way ahead, and
// Mario's badges, items and partners, since a mode has no pause menu.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "encore/items.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "mode_kit/kit.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/game_pictures.h"
#include "paper_cut/linked_members.h"
#include "port/item_wheel.h"
#include "port/members.h"
#include "port/pou.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "roguelike/run.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace rogue {
namespace {

using wld::fld::item::ItemData;

pouch::PouchData& GetPouch() { return *pouch::g_PouchData; }

// ---------------------------------------------------------------------------------------------------------------------
// Rewards
// ---------------------------------------------------------------------------------------------------------------------

struct Pick {
    enum Kind { ITEM, BADGE, PARTNER, UPGRADE };
    enum Upgrade { HP, FP, BP, BOOTS, HAMMER, RANK };
    Kind kind = ITEM;
    std::string item;  // of an item or a badge
    int upgrade = HP;
    int partner = 0;   // who joins, or whose rank goes up
    int friendId = 0;  // who comes in his place: linked::GetPlace
    bool isRare = false;

    bool operator==(const Pick& other) const {
        return kind == other.kind && item == other.item && upgrade == other.upgrade && partner == other.partner && friendId == other.friendId;
    }
};

// The items by how deep in the run they come. One that stands twice comes twice as often.
const size_t ITEMS_IN_TIER = 12;
const char MUSHROOM[] = "ITEM_USE_KINOKO";
const char* const ITEMS[3][ITEMS_IN_TIER] = {
    {MUSHROOM, MUSHROOM, "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER", "ITEM_USE_POW_BLOCK", "ITEM_USE_NEMURE_YOIKOYO",
     "ITEM_USE_KAMINARI_GOROGORO", "ITEM_USE_MINIMINI_KUN", "ITEM_USE_BIRIBIRI_KINOKO", "ITEM_USE_GURUGURU_MEMAWASHI",
     "ITEM_USE_KATIKATI_KOURA", "ITEM_USE_SUKKIRI_DRINK"},
    {"ITEM_USE_SUPER_KINOKO", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_MAPLE_SYRUP", "ITEM_USE_KAMINARI_DOKKAN", "ITEM_USE_KOORINO_IBUKI",
     "ITEM_USE_YURAYURA_JISHIN", "ITEM_USE_DEKADEKA_DRINK", "ITEM_USE_FUNYAFUNYA_KUN", "ITEM_USE_STOP_WATCH", "ITEM_USE_TEKI_YOKEERU",
     "ITEM_USE_SUITOORU", "ITEM_USE_TERESANO_FUKU"},
    {"ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ROYAL_JELLY", "ITEM_USE_ROYAL_JELLY", "ITEM_USE_KIRAKIRA_OTOSHI",
     "ITEM_USE_KINKYUU_KINOKO", "ITEM_USE_KINKYUU_KINOKO", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_MAPLE_SYRUP", "ITEM_USE_KAMINARI_DOKKAN",
     "ITEM_USE_KOORINO_IBUKI", "ITEM_USE_YURAYURA_JISHIN"},
};
/** The most BP that a badge of each tier takes. */
const int BADGE_BP[3] = {1, 3, 99};

const char* const BOOTS[] = {"ITEM_KEY_BOOTS_LV1", "ITEM_KEY_BOOTS_LV2", "ITEM_KEY_BELLOWS"};
const char* const HAMMERS[] = {"ITEM_KEY_HAMMER_LV1", "ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3"};

const ItemData* FindItem(const std::string& id) { return wld::fld::item::GetData(id.c_str()); }

std::u16string GetItemName(const std::string& id) {
    const ItemData* data = FindItem(id);
    const std::u16string name = data != nullptr ? GetGameText(data->labelName) : u"";
    return name.empty() ? u"?" : name;
}
std::u16string GetItemAbout(const std::string& id) {
    const ItemData* data = FindItem(id);
    std::u16string about = data != nullptr ? GetGameText(data->contentsLabel) : u"";
    // A number that the game's own window puts in is missing here: no gap is left where it stood.
    for (size_t gap; (gap = about.find(u"  ")) != std::u16string::npos;) {
        about.erase(gap, 1);
    }
    return about;
}
int GetBp(const std::string& id) {
    const ItemData* data = FindItem(id);
    return data != nullptr ? data->needBp : 0;
}

std::string DrawItem(Random* random, int tier) {
    const char* id = ITEMS[tier][random->next(ITEMS_IN_TIER)];
    return FindItem(id) != nullptr ? id : MUSHROOM;
}

/** A badge of the game that takes BP, up to the tier's most; nothing if there is none. */
std::string DrawBadge(Random* random, int tier) {
    std::vector<const char*> badges;
    const ItemData* const table = wld::fld::data::GetItemTable();
    for (const ItemData* data = table; data != nullptr && data->id != nullptr; data++) {
        // Without the features' own badges, so that a seed gives everybody the same run.
        if (!pce_IsNewItem(static_cast<s32>(data - table)) && data->kind >= wld::fld::item::ITEM_KIND_BADGE_JUMP &&
            data->kind <= wld::fld::item::ITEM_KIND_BADGE_OTHER && data->needBp > 0 && data->needBp <= BADGE_BP[tier] && data->labelName != nullptr) {
            badges.push_back(data->id);
        }
    }
    const int number = random->next(static_cast<int>(badges.size()));
    return badges.empty() ? std::string() : badges[number];
}

bool HasJoined(int partner) { return GetPouch().party[partner].joined; }

std::vector<int> GetMissingPartners() {
    std::vector<int> partners;
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        if (!HasJoined(id)) {
            partners.push_back(id);
        }
    }
    return partners;
}

std::u16string GetPartnerName(int partner) { return features::ToWide(modes::GetPartnerName(partner)); }

/** The partner of the lowest rank who can still go up; 0 if there is none. */
int GetTrainee() {
    int best = 0;
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        const int rank = GetPouch().party[id].lv;
        if (HasJoined(id) && rank < pouch::PARTY_LV_MAX && (best == 0 || rank < GetPouch().party[best].lv)) {
            best = id;
        }
    }
    return best;
}

Pick MakeUpgrade(int upgrade, int partner = 0) {
    Pick pick;
    pick.kind = Pick::UPGRADE;
    pick.upgrade = upgrade;
    pick.partner = partner;
    return pick;
}

std::vector<Pick> GetUpgrades(int floor) {
    std::vector<Pick> upgrades = {MakeUpgrade(Pick::HP), MakeUpgrade(Pick::FP), MakeUpgrade(Pick::BP)};
    const auto isTime = [floor](int level) { return (level == 1 && floor >= 5) || (level == 2 && floor >= 15); };
    if (isTime(GetPouch().getBootsLv())) {
        upgrades.push_back(MakeUpgrade(Pick::BOOTS));
    }
    if (isTime(GetPouch().getHammerLv())) {
        upgrades.push_back(MakeUpgrade(Pick::HAMMER));
    }
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        const int rank = GetPouch().party[id].lv;
        if (HasJoined(id) && rank < pouch::PARTY_LV_MAX && floor >= (rank == 0 ? 6 : 16)) {
            upgrades.push_back(MakeUpgrade(Pick::RANK, id));
        }
    }
    return upgrades;
}

/** One reward of the kind. False: there is none now. */
bool DrawPick(Random* random, Pick::Kind kind, int floor, bool isBetter, Pick* pick) {
    const int highest = std::min(GetTier(floor) + isBetter, 2);
    *pick = Pick();
    pick->kind = kind;
    switch (kind) {
    case Pick::ITEM: {
        const int tier = DrawTier(random, highest);
        pick->isRare = tier == 2;
        pick->item = DrawItem(random, tier);
        return true;
    }
    case Pick::BADGE: {
        const int tier = DrawTier(random, highest);
        pick->isRare = tier == 2;
        pick->item = DrawBadge(random, tier);
        return !pick->item.empty();
    }
    case Pick::PARTNER: {
        const std::vector<int> partners = GetMissingPartners();
        // With another game linked, every other time somebody from there. (Without one nothing is drawn, so that the run is the same.)
        const std::vector<int> friends = linked::GetNewcomers();
        if (!friends.empty() && random->next(2) != 0) {
            pick->friendId = friends[random->next(static_cast<int>(friends.size()))];
            pick->partner = linked::GetPlace(pick->friendId);
            return true;
        }
        pick->partner = partners.empty() ? 0 : partners[random->next(static_cast<int>(partners.size()))];
        return !partners.empty();
    }
    default: {
        const std::vector<Pick> upgrades = GetUpgrades(floor);
        *pick = upgrades[random->next(static_cast<int>(upgrades.size()))];
        return true;
    }
    }
}

std::u16string GetName(const Pick& pick) {
    switch (pick.kind) {
    case Pick::ITEM:
        return GetItemName(pick.item);
    case Pick::BADGE:
        return Say("BADGE", {GetItemName(pick.item), Number(GetBp(pick.item))});
    case Pick::PARTNER:
        return pick.friendId != 0 ? features::ToWide(linked::GetName(pick.friendId)) : GetPartnerName(pick.partner);
    default:
        break;
    }
    switch (pick.upgrade) {
    case Pick::BOOTS:
        return GetItemName(BOOTS[std::min<int>(GetPouch().getBootsLv(), 2)]);
    case Pick::HAMMER:
        return GetItemName(HAMMERS[std::min<int>(GetPouch().getHammerLv(), 2)]);
    case Pick::RANK:
        return Say("RANK", {GetPartnerName(pick.partner)});
    default:
        return Say(pick.upgrade == Pick::HP ? "HP" : pick.upgrade == Pick::FP ? "FP" : "BP");
    }
}

std::u16string GetAbout(const Pick& pick) {
    switch (pick.kind) {
    case Pick::ITEM:
    case Pick::BADGE:
        return GetItemAbout(pick.item);
    case Pick::PARTNER:
        if (pick.friendId != 0) {
            std::string text = portTrGame(pick.friendId >= PORT_MEMBER_PIXL_FIRST ? "A partner in %s's place, with their own moves."
                                                                              : "A partner from Paper Mario, in %s's place, with Paper Mario's moves.");
            const size_t at = text.find("%s");
            return features::ToWide(at == std::string::npos ? text : text.replace(at, 2, linked::GetName(pick.partner)));
        }
        return Say("PARTNER_ABOUT");
    default:
        break;
    }
    const char* const ABOUT[] = {"HP_ABOUT", "FP_ABOUT", "BP_ABOUT", "BOOTS_ABOUT", "HAMMER_ABOUT", "RANK_ABOUT"};
    return Say(ABOUT[pick.upgrade]);
}

/** The kit's picture of it. */
int GetPicture(const Pick& pick) {
    if (pick.kind == Pick::ITEM || pick.kind == Pick::BADGE) {
        return portItemIcon(field::GetItemNumber(pick.item.c_str()));
    }
    if (pick.kind == Pick::PARTNER) {
        return pick.friendId != 0 ? paper_cut::ICON_FRIENDS + pick.friendId : portUiPartnerIcon(pick.partner);
    }
    pouch::PouchData& pouch = GetPouch();
    switch (pick.upgrade) {
    case Pick::HP:
        return portItemIcon(ITEM_HP_PLUS);
    case Pick::FP:
        return portItemIcon(ITEM_FP_PLUS);
    case Pick::BP:
        return portItemIcon(ITEM_STAR_PIECE);
    case Pick::BOOTS:
        return portItemIcon(field::GetItemNumber(BOOTS[std::min<int>(pouch.getBootsLv(), 2)]));
    case Pick::HAMMER:
        return portItemIcon(field::GetItemNumber(HAMMERS[std::min<int>(pouch.getHammerLv(), 2)]));
    default:
        return portItemIcon(ITEM_SHINE_SPRITE);
    }
}

Card MakeCard(const Pick& pick) {
    Card card;
    card.icon = GetPicture(pick);
    card.name = pick.kind == Pick::BADGE ? GetItemName(pick.item) : GetName(pick);
    card.about = GetAbout(pick);
    card.kind = pick.kind == Pick::BADGE ? portUiGameFormat("%d BP", GetBp(pick.item))
                                         : portTrGame(pick.kind == Pick::ITEM ? "An item" : pick.kind == Pick::PARTNER ? "A partner" : "An upgrade");
    card.isRare = pick.isRare;
    return card;
}

/** Whether there is room for it in Mario's bag. */
bool CanTake(const Pick& pick) { return pick.kind != Pick::ITEM || GetPouch().getEmptyHaveItemCount() > 0; }

void Give(const Pick& pick) {
    pouch::PouchData& pouch = GetPouch();
    if (pick.kind == Pick::ITEM) {
        pouch.getItem(pick.item.c_str());
        return;
    }
    if (pick.kind == Pick::BADGE) {
        if (pouch.getItem(pick.item.c_str()) && GetBp(pick.item) <= pouch.unallocatedBp) {
            // A new one is always the first in the list, so that this is the one put on when he has several.
            pouch.equipBadgeIndex(0);
        }
        pouch.reviseMarioParam();
        pouch.revisePartyParam();
        return;
    }
    if (pick.kind == Pick::PARTNER) {
        pouch::PouchParty& member = pouch.party[pick.partner];
        linked::PutInParty(pick.partner, pick.friendId != 0 ? pick.friendId : pick.partner);
        member.joined = true;
        member.away = false;
        member.lv = 0;
        pouch.revisePartyParam();
        member.hp = member.maxHp;
        return;
    }
    switch (pick.upgrade) {
    case Pick::HP:
        pouch.maxHpBase += 5;
        pouch.reviseMarioParam();
        pouch.hp = std::min<s16>(pouch.hp + 5, pouch.maxHp);
        break;
    case Pick::FP:
        pouch.maxFpBase += 5;
        pouch.reviseMarioParam();
        pouch.fp = std::min<s16>(pouch.fp + 5, pouch.maxFp);
        break;
    case Pick::BP:
        pouch.maxBp += 3;
        pouch.reviseMarioParam();
        break;
    case Pick::BOOTS:
        pouch.getItem(BOOTS[std::min<int>(pouch.getBootsLv(), 2)]);
        break;
    case Pick::HAMMER:
        pouch.getItem(HAMMERS[std::min<int>(pouch.getHammerLv(), 2)]);
        break;
    default: {
        pouch::PouchParty& member = pouch.party[pick.partner];
        member.lv = std::min<s16>(member.lv + 1, pouch::PARTY_LV_MAX);
        pouch.revisePartyParam();
        member.hp = member.maxHp;
        break;
    }
    }
}

/** For the history. */
void NotePick(const Pick& pick) {
    Run& run = GetRun();
    const std::string name = pick.kind == Pick::PARTNER   ? std::to_string(pick.friendId != 0 ? pick.friendId : pick.partner)
                             : pick.kind == Pick::UPGRADE ? std::to_string(pick.upgrade | pick.partner << 4)
                                                          : pick.item;
    run.picks++;
    run.pickList += (run.pickList.empty() ? "" : ",") + std::to_string(pick.kind) + ":" + name;
}

/** Says one thing and goes on with `next`. */
void OpenMessage(const std::u16string& text, const std::function<void()>& next = nullptr) {
    Window window;
    window.text = text;
    window.last = Say("GO_ON");
    window.leave = next;
    window.look = HasGuest() ? Window::LOOK_LIST : Window::LOOK_OFFER;
    OpenWindow(window);
}

/** What the reward is, with one thing to do with it, or back. */
void OpenDetails(const Pick& pick, const std::u16string& action, const std::function<void()>& take, const std::function<void()>& back) {
    Window window;
    window.text = GetName(pick);
    const std::u16string about = GetAbout(pick);
    if (!about.empty()) {
        window.text += u"\n" + about;
    }
    window.rows.push_back({action, [pick, take, back] {
        if (CanTake(pick)) {
            take();
        } else {
            OpenMessage(Say("FULL"), back);
        }
    }});
    window.last = Say("BACK");
    window.leave = back;
    OpenWindow(window);
}

enum DraftKind { DRAFT_ANY, DRAFT_BADGES, DRAFT_TRAINING };

void ShowDraft(const std::vector<Pick>& picks, DraftKind kind) {
    const int skipCoins = GetSkipCoins(GetRun().floor);
    Window window;
    window.text = Say("DRAFT", {Number(GetRun().floor)});
    for (const Pick& pick : picks) {
        const auto take = [pick] {
            Give(pick);
            NotePick(pick);
        };
        const auto back = [picks, kind] { ShowDraft(picks, kind); };
        window.cards.push_back(MakeCard(pick));
        window.rows.push_back({pick.isRare ? Say("RARE", {GetName(pick)}) : GetName(pick), [pick, take, back] {
            if (HasGuest()) {
                OpenDetails(pick, Say("TAKE"), take, back);  // (its list says nothing about them)
            } else if (CanTake(pick)) {
                take();
            } else {
                OpenMessage(Say("FULL"), back);
            }
        }});
    }
    if (!HasGuest()) {
        window.look = Window::LOOK_DRAFT;
        window.title = portUiGameFormat(kind == DRAFT_BADGES     ? "Floor %d: a treasure chest, choose one"
                                        : kind == DRAFT_TRAINING ? "Floor %d: training, choose one"
                                                                 : "Floor %d: choose one", GetRun().floor);
        window.skipCoins = skipCoins;
    }
    window.last = Say("SKIP", {Number(skipCoins)});
    window.leave = [skipCoins] {
        GetPouch().coin = std::min<s16>(GetPouch().coin + skipCoins, pouch::COIN_MAX);
        GetRun().skipped++;
    };
    OpenWindow(window);
}

void OpenDraft(DraftKind kind, bool isBetter, bool wantsPartner) {
    Run& run = GetRun();
    Random random = MakeRandom(run.seed, run.floor, 0xd1);
    if (kind != DRAFT_ANY) {
        random.next(7 + kind);
    }
    const size_t count = (run.has(UNLOCK_CHOICE) ? 4 : 3) - (run.encore >= ENCORE_FEWER_CHOICES ? 1 : 0);
    std::vector<Pick> picks;
    Pick pick;
    if (kind != DRAFT_BADGES && run.isRewardOwed && GetTrainee() != 0) {
        picks.push_back(MakeUpgrade(Pick::RANK, GetTrainee()));
    } else if (kind != DRAFT_BADGES && wantsPartner && DrawPick(&random, Pick::PARTNER, run.floor, isBetter, &pick)) {
        picks.push_back(pick);
    }
    run.isRewardOwed = false;
    for (int tries = 0; picks.size() < count && tries < 200; tries++) {
        const int upgrades = run.difficulty == EASY ? 30 : 25;
        const int at = random.next(100 + upgrades + 10);
        const Pick::Kind drawn = kind == DRAFT_BADGES     ? Pick::BADGE
                                 : kind == DRAFT_TRAINING ? (at % 4 == 0 ? Pick::PARTNER : Pick::UPGRADE)
                                 : at < 40                ? Pick::ITEM
                                 : at < 75                ? Pick::BADGE
                                 : at < 75 + upgrades     ? Pick::UPGRADE
                                                          : Pick::PARTNER;
        if (DrawPick(&random, drawn, run.floor, isBetter, &pick) && std::find(picks.begin(), picks.end(), pick) == picks.end()) {
            picks.push_back(pick);
        }
    }
    std::string log;
    for (const Pick& one : picks) {
        log += " " + std::to_string(one.kind) + ":" + (one.item.empty() ? std::to_string(one.upgrade | one.partner << 4) : one.item);
    }
    fprintf(stderr, "[mode] rewards on floor %d:%s\n", run.floor, log.c_str());
    ShowDraft(picks, kind);
}

// ---------------------------------------------------------------------------------------------------------------------
// Coins and shops
// ---------------------------------------------------------------------------------------------------------------------

int GetCoinCount() { return GetPouch().coin; }
void AddCoins(int coins) { GetPouch().coin = static_cast<s16>(std::min<int>(std::max(GetCoinCount() + coins, 0), pouch::COIN_MAX)); }

int GetPickPrice(const Pick& pick, int tier) {
    int price = 30;
    if (pick.kind == Pick::ITEM) {
        const ItemData* data = FindItem(pick.item);
        price = std::max((data != nullptr ? data->price : 0) * 3 / 4, 4 + 6 * tier);
    } else if (pick.kind == Pick::BADGE) {
        price = 10 + 8 * GetBp(pick.item);
    } else if (pick.kind == Pick::UPGRADE) {
        price = pick.upgrade == Pick::BP ? 25 : pick.upgrade == Pick::RANK ? 40 : 30;
    }
    return GetPrice(price, GetRun().encore);
}

struct Ware {
    Pick pick;
    int price;
    bool isSold;
    Card card = {};
};

void ShowShop(const std::shared_ptr<std::vector<Ware>>& wares) {
    Window window;
    window.text = Say("SHOP", {Number(GetRun().floor), Number(GetCoinCount())});
    const auto again = [wares] { ShowShop(wares); };
    for (Ware& ware : *wares) {
        const std::u16string name = GetName(ware.pick);
        window.rows.push_back({ware.isSold ? Say("SOLD", {name}) : Say("PRICE", {name, Number(ware.price)}), [&ware, wares, again] {
            if (ware.isSold) {
                again();
                return;
            }
            if (GetCoinCount() < ware.price || !CanTake(ware.pick)) {
                OpenMessage(Say(CanTake(ware.pick) ? "TOO_DEAR" : "FULL"), again);
                return;
            }
            AddCoins(-ware.price);
            Give(ware.pick);
            ware.isSold = true;
            fprintf(stderr, "[mode] bought for %d, %d coins left\n", ware.price, GetCoinCount());
            again();
        }});
        // (the name as it was in the shop: boots and hammers go up as they are bought)
        if (ware.card.name.empty()) {
            ware.card = MakeCard(ware.pick);
            ware.card.price = ware.price;
        }
        ware.card.isSold = ware.isSold;
        window.cards.push_back(ware.card);
    }
    window.look = Window::LOOK_SHOP;
    window.title = portUiGameFormat("Floor %d: a shop", GetRun().floor);
    window.last = Say("LEAVE_SHOP");
    OpenWindow(window);
}

void OpenShop(Random* random) {
    const int tier = GetTier(GetRun().floor);
    const auto wares = std::make_shared<std::vector<Ware>>();
    for (int tries = 0; wares->size() < 4 && tries < 60; tries++) {
        Pick pick;
        if (wares->size() < 2) {
            pick.item = DrawItem(random, wares->empty() ? tier : random->next(tier + 1));
        } else if (wares->size() == 2) {
            pick.kind = Pick::BADGE;
            pick.item = DrawBadge(random, tier);
            if (pick.item.empty()) {
                continue;
            }
        } else {
            pick = MakeUpgrade(random->next(3));  // HP, FP or BP
        }
        if (std::none_of(wares->begin(), wares->end(), [&pick](const Ware& ware) { return ware.pick == pick; })) {
            wares->push_back({pick, GetPickPrice(pick, tier), false});
        }
    }
    ShowShop(wares);
}

// ---------------------------------------------------------------------------------------------------------------------
// Inns and events
// ---------------------------------------------------------------------------------------------------------------------

void OpenInn() {
    const bool isHalf = GetRun().encore >= ENCORE_HALF_INNS;
    Window window;
    window.text = Say(isHalf ? "INN_HALF" : "INN", {Number(GetRun().floor)});
    window.rows.push_back({Say("INN_SLEEP"), [isHalf] {
        Heal(isHalf ? 2 : 1);
        OpenMessage(Say(isHalf ? "INN_SLEPT_HALF" : "INN_SLEPT"));
    }});
    window.last = Say("INN_TRAIN");
    window.leave = [] { OpenDraft(DRAFT_TRAINING, false, true); };
    window.look = Window::LOOK_OFFER;
    window.icon = portItemIcon(ITEM_SLEEPY_SHEEP);
    window.mustChoose = true;
    OpenWindow(window);
}

/** An event is one offer, which Mario takes or leaves. With a price he needs the coins. */
void OpenOffer(const std::u16string& text, const std::u16string& yes, int price, const std::function<void()>& accept,
               const char* no = "MOVE_ON") {
    Window window;
    window.text = text;
    window.rows.push_back({yes, [price, accept] {
        if (GetCoinCount() < price) {
            OpenMessage(Say("TOO_DEAR"));
            return;
        }
        AddCoins(-price);
        accept();
    }});
    window.last = Say(no);
    window.look = HasGuest() ? Window::LOOK_LIST : Window::LOOK_OFFER;
    window.icon = portItemIcon(ITEM_MYSTERY);
    OpenWindow(window);
}

/** Gives it, unless the bag is full: then the offer is off, and what was paid comes back. */
void GiveOffer(const Pick& pick, const std::string& thanks, int paid = 0) {
    if (!CanTake(pick)) {
        AddCoins(paid);
        OpenMessage(Say("FULL"));
        return;
    }
    const std::u16string name = GetName(pick);  // as long as it is the next one: boots and ranks go up
    Give(pick);
    OpenMessage(Say(thanks, {name}));
}

void OpenFountain() {
    OpenOffer(Say("FOUNTAIN"), Say("FOUNTAIN_YES"), 0, [] {
        Heal(1);
        OpenMessage(Say("FOUNTAIN_DONE"));
    });
}

std::string DrawHeldItem(Random* random) {
    std::vector<std::string> held;
    for (const std::string& item : GetPouch().haveItems) {
        if (!item.empty() && item != pouch::ITEM_NULL) {
            held.push_back(item);
        }
    }
    const int number = random->next(static_cast<int>(held.size()));
    return held.empty() ? std::string() : held[number];
}

/** A badge a tier above the floor's; an item if there is no such badge. */
Pick DrawBadgePick(Random* random, int tier) {
    Pick pick;
    pick.item = DrawBadge(random, tier);
    pick.kind = pick.item.empty() ? Pick::ITEM : Pick::BADGE;
    if (pick.item.empty()) {
        pick.item = DrawItem(random, tier);
    }
    return pick;
}

void OpenCursed(Random* random) {
    const Pick pick = DrawBadgePick(random, 2);
    const int curse = random->next(3);
    const char* const TEXTS[] = {"CURSED_HP", "CURSED_COINS", "CURSED_FP"};
    OpenOffer(Say(TEXTS[curse], {GetName(pick)}), Say("CURSED_YES"), 0, [pick, curse] {
        pouch::PouchData& pouch = GetPouch();
        const bool canTake = CanTake(pick);
        GiveOffer(pick, "CURSED_DONE");
        if (!canTake) {
            return;
        }
        if (curse == 0) {
            pouch.maxHpBase = std::max<s16>(pouch.maxHpBase - 5, 5);
        } else if (curse == 1) {
            pouch.coin = 0;
        } else {
            pouch.maxFpBase = std::max<s16>(pouch.maxFpBase - 5, 0);
        }
        pouch.reviseMarioParam();
    }, "CURSED_NO");
}

void OpenFriend(Random* random) {
    Pick pick;
    if (DrawPick(random, Pick::PARTNER, GetRun().floor, false, &pick)) {
        OpenOffer(Say("FRIEND", {GetName(pick)}), Say("FRIEND_YES"), 0, [pick] { GiveOffer(pick, "FRIEND_DONE"); });
    } else if (const int trainee = GetTrainee()) {
        OpenOffer(Say("TRAINING", {GetPartnerName(trainee)}), Say("INN_TRAIN"), 0,
                  [trainee] { GiveOffer(MakeUpgrade(Pick::RANK, trainee), "TRAINING_DONE"); });
    } else {
        OpenFountain();
    }
}

void OpenEvent(Random* random, int event) {
    const int floor = GetRun().floor;
    const int better = std::min(GetTier(floor) + 1, 2);
    switch (event) {
    case EVENT_CHANCE: {
        const int bet = 5 + floor;
        const bool isLucky = random->next(2) != 0;
        OpenOffer(Say("CHANCE", {Number(bet)}), Say("CHANCE_YES", {Number(bet)}), bet, [bet, isLucky] {
            AddCoins(isLucky ? 2 * bet : 0);
            OpenMessage(isLucky ? Say("CHANCE_WON", {Number(2 * bet)}) : Say("CHANCE_LOST"));
        });
        break;
    }
    case EVENT_MERCHANT: {
        Pick pick;
        if (random->next(2) == 0) {
            pick = DrawBadgePick(random, better);
        } else {
            pick.item = DrawItem(random, 2);
        }
        const int price = GetPickPrice(pick, better) * 3 / 2;
        OpenOffer(Say("MERCHANT", {GetName(pick), Number(price)}), Say("BUY", {Number(price)}), price,
                  [pick, price] { GiveOffer(pick, "MERCHANT_DONE", price); }, "NO_THANKS");
        break;
    }
    case EVENT_TROUBLE: {
        const Pick pick = DrawBadgePick(random, better);
        const std::string wanted = DrawHeldItem(random);
        if (!wanted.empty()) {
            OpenOffer(Say("TROUBLE", {GetItemName(wanted), GetName(pick)}), Say("TROUBLE_YES"), 0, [pick, wanted] {
                GetPouch().removeItem(wanted.c_str());
                GiveOffer(pick, "TROUBLE_DONE");
            });
        } else {
            const int price = 10 + floor;
            OpenOffer(Say("TROUBLE_COINS", {Number(price), GetName(pick)}), Say("TROUBLE_COINS_YES", {Number(price)}), price,
                      [pick, price] { GiveOffer(pick, "TROUBLE_DONE", price); });
        }
        break;
    }
    case EVENT_CURSED:
        OpenCursed(random);
        break;
    case EVENT_FRIEND:
        OpenFriend(random);
        break;
    case EVENT_DOJO: {
        const int price = 20 + floor;
        const int trainee = GetTrainee();
        const Pick pick = trainee != 0 ? MakeUpgrade(Pick::RANK, trainee) : MakeUpgrade(Pick::HP);
        OpenOffer(trainee != 0 ? Say("DOJO", {GetPartnerName(trainee), Number(price)}) : Say("DOJO_MARIO", {Number(price)}),
                  Say("DOJO_YES", {Number(price)}), price,
                  [pick, trainee, price] { GiveOffer(pick, trainee != 0 ? "TRAINING_DONE" : "DOJO_MARIO_DONE", price); });
        break;
    }
    case EVENT_BARGAIN: {
        const std::string wanted = DrawHeldItem(random);
        if (wanted.empty()) {
            const int coins = 5 + floor / 2;
            AddCoins(coins);
            OpenMessage(Say("BARGAIN_COINS", {Number(coins)}));
            break;
        }
        Pick pick;
        pick.item = DrawItem(random, better);
        OpenOffer(Say("BARGAIN", {GetItemName(wanted), GetName(pick)}), Say("BARGAIN_YES"), 0, [pick, wanted] {
            GetPouch().removeItem(wanted.c_str());
            GiveOffer(pick, "BARGAIN_DONE");
        });
        break;
    }
    default:
        OpenFountain();
        break;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Mario's things
// ---------------------------------------------------------------------------------------------------------------------

void ShowThings();

void ShowBadges() {
    pouch::PouchData& pouch = GetPouch();
    Window window;
    window.text = Say("BADGES", {Number(pouch.unallocatedBp), Number(pouch.maxBp)});
    for (int i = 0; i < pouch::BADGE_COUNT; i++) {
        if (pouch.haveBadges[i].empty() || pouch.haveBadges[i] == pouch::ITEM_NULL) {
            continue;
        }
        const bool isWorn = pouch.equipBadges[i] != pouch::ITEM_NULL && !pouch.equipBadges[i].empty();
        const std::u16string name = Say("BADGE", {GetItemName(pouch.haveBadges[i]), Number(GetBp(pouch.haveBadges[i]))});
        window.rows.push_back({isWorn ? Say("WORN", {name}) : name, [i, isWorn] {
            pouch::PouchData& pouch = GetPouch();
            if (isWorn) {
                pouch.unequipBadgeIndex(i);
            } else if (GetBp(pouch.haveBadges[i]) > pouch.unallocatedBp) {
                OpenMessage(Say("NO_BP"), ShowBadges);
                return;
            } else {
                pouch.equipBadgeIndex(i);
            }
            pouch.reviseMarioParam();
            pouch.revisePartyParam();
            ShowBadges();
        }});
    }
    window.last = Say("BACK");
    window.leave = ShowThings;
    OpenWindow(window);
}

void ShowPartners() {
    Window window;
    window.text = Say("PARTNERS");
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        if (HasJoined(id)) {
            const pouch::PouchParty& member = GetPouch().party[id];
            window.rows.push_back({Say("PARTNER_HP", {GetPartnerName(id), Number(member.hp), Number(member.maxHp)}), [id] {
                GetRun().partner = id;
                ShowThings();
            }});
        }
    }
    window.last = Say("BACK");
    window.leave = ShowThings;
    OpenWindow(window);
}

void ShowItems();

void ShowItem(const std::string& item) {
    Window window;
    window.text = GetItemName(item) + u"\n" + GetItemAbout(item);
    const ItemData* data = FindItem(item);
    if (data != nullptr && (data->hpGain > 0 || data->fpGain > 0)) {
        const int hp = data->hpGain, fp = data->fpGain;
        window.rows.push_back({Say("USE"), [item, hp, fp] {
            pouch::PouchData& pouch = GetPouch();
            if (pouch.removeItem(item.c_str())) {
                pouch.hp = static_cast<s16>(std::min<int>(pouch.hp + hp, pouch.maxHp));
                pouch.fp = static_cast<s16>(std::min<int>(pouch.fp + fp, pouch.maxFp));
            }
            ShowItems();
        }});
    }
    window.rows.push_back({Say("DISCARD"), [item] {
        GetPouch().removeItem(item.c_str());
        ShowItems();
    }});
    window.last = Say("BACK");
    window.leave = ShowItems;
    OpenWindow(window);
}

void ShowItems() {
    const pouch::PouchData& pouch = GetPouch();
    Window window;
    window.text = Say("ITEMS", {Number(pouch.hp), Number(pouch.maxHp), Number(pouch.fp), Number(pouch.maxFp)});
    for (const std::string& item : pouch.haveItems) {
        if (!item.empty() && item != pouch::ITEM_NULL) {
            window.rows.push_back({GetItemName(item), [item] { ShowItem(item); }});
        }
    }
    window.last = Say("BACK");
    window.leave = ShowThings;
    OpenWindow(window);
}

void ShowThings() {
    const pouch::PouchData& pouch = GetPouch();
    Window window;
    window.text = Say("THINGS", {Number(pouch.level), Number(pouch.hp), Number(pouch.maxHp), Number(pouch.fp), Number(pouch.maxFp),
                                 Number(pouch.coin), Number(GetRun().revives)});
    window.rows.push_back({Say("THINGS_BADGES"), ShowBadges});
    window.rows.push_back({Say("THINGS_ITEMS"), ShowItems});
    if (GetPouch().getPartyCount() > 0) {
        window.rows.push_back({Say("THINGS_PARTNERS"), ShowPartners});
    }
    window.last = Say("BACK");
    window.leave = HasGuest() ? LeaveGuest : OpenTour;
    OpenWindow(window);
}

// ---------------------------------------------------------------------------------------------------------------------
// The way ahead
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetStopName(int stop) {
    const char* const NAMES[] = {"", "STOP_FIGHT", "STOP_TOUGH", "STOP_SHOP", "STOP_INN", "STOP_EVENT", "STOP_TREASURE", "STOP_AREA", "STOP_BOSS"};
    return Say(NAMES[stop]);
}

const char* const LANE_NAMES[LANES] = {"LANE_TOP", "LANE_MIDDLE", "LANE_BOTTOM"};

void ShowLeave() {
    Window window;
    window.text = Say("STOP", {Number(GetRun().floor)});
    window.rows.push_back({Say("STOP_LATER"), LeaveRun});
    window.rows.push_back({Say("STOP_GIVE_UP"), [] { FinishRun(RESULT_LEFT); }});
    window.last = Say("BACK");
    window.leave = OpenTour;
    OpenWindow(window);
}

}  // namespace

void Heal(int part) {
    pouch::PouchData& pouch = GetPouch();
    const auto add = [part](s16 now, s16 most) { return static_cast<s16>(std::min<int>(now + (most + part - 1) / part, most)); };
    pouch.hp = add(pouch.hp, pouch.maxHp);
    pouch.fp = add(pouch.fp, pouch.maxFp);
    for (pouch::PouchParty& member : pouch.party) {
        member.hp = add(member.hp, member.maxHp);
    }
}

void GiveUnlocks() {
    const Run& run = GetRun();
    Random random(run.seed ^ 0x57a27);
    if (run.has(UNLOCK_COINS)) {
        AddCoins(20);
    }
    for (int unlock : {UNLOCK_BADGE, UNLOCK_BADGE_2}) {
        // Not one that he has already.
        for (int tries = 0; run.has(unlock) && tries < 20; tries++) {
            Pick pick;
            pick.kind = Pick::BADGE;
            pick.item = DrawBadge(&random, 0);
            if (!pick.item.empty() && GetPouch().checkItem(pick.item.c_str()) == 0) {
                Give(pick);
                break;
            }
        }
    }
    Pick pick;
    if (run.has(UNLOCK_PARTNER) && DrawPick(&random, Pick::PARTNER, 1, false, &pick)) {
        Give(pick);
    }
}

void OpenGuestDraft(const Guest& guest) {
    SetGuest(guest);
    OpenDraft(DRAFT_ANY, false, false);
}

void OpenGuestThings(const Guest& guest) {
    SetGuest(guest);
    ShowThings();
}

void OpenReward(bool isBetter) {
    const Run& run = GetRun();
    OpenDraft(DRAFT_ANY, isBetter, run.picks == 0 && run.encore < ENCORE_NO_PARTNER);
}

void OpenStop() {
    const Run& run = GetRun();
    Random random = MakeRandom(run.seed, run.floor, 0xe7);
    switch (run.stop()) {
    case STOP_SHOP:
        OpenShop(&random);
        break;
    case STOP_INN:
        OpenInn();
        break;
    case STOP_EVENT:
        OpenEvent(&random, run.here().events[run.lanes[run.floor]]);
        break;
    case STOP_TREASURE:
        OpenDraft(DRAFT_BADGES, true, false);
        break;
    default:
        break;
    }
}

void OpenTour() {
    const Run& run = GetRun();
    const pouch::PouchData& pouch = GetPouch();
    Window window;
    window.text = Say("TOUR", {Number(run.floor), Number(run.floors), Number(pouch.hp), Number(pouch.maxHp), Number(pouch.fp),
                               Number(pouch.maxFp), Number(pouch.coin)});
    const int straight = run.floor > 1 ? run.lanes[run.floor - 1] : 1;
    bool hasStraight = false;
    int count = 0;
    for (int lane = 0; lane < LANES; lane++) {
        count += run.here().stops[lane] != STOP_NONE;
    }
    for (int lane = 0; lane < LANES; lane++) {
        const int stop = run.here().stops[lane];
        if (stop == STOP_NONE || (run.floor > 1 && !IsReachable(run.lanes[run.floor - 1], lane))) {
            continue;
        }
        window.rows.push_back({count > 1 ? Say(LANE_NAMES[lane], {GetStopName(stop)}) : GetStopName(stop), [lane, stop] {
            GetRun().lanes[GetRun().floor] = lane;
            fprintf(stderr, "[mode] floor %d: lane %d, stop %d\n", GetRun().floor, lane, stop);
        }});
        // Straight on: the lane that Mario is in, else the middle one.
        const bool isMiddle = lane == 1 && !hasStraight;
        hasStraight = hasStraight || lane == straight;
        if (lane == straight || isMiddle) {
            window.cursor = static_cast<int>(window.lanes.size());
        }
        window.lanes.push_back(lane);
    }
    window.look = Window::LOOK_TOUR;
    window.rows.push_back({Say("THINGS_OPEN"), ShowThings});
    window.last = Say("STOP_OPEN");
    window.leave = ShowLeave;
    OpenWindow(window);
}

}  // namespace rogue
}  // namespace pce

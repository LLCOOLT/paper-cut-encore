// The game's side of Paper Cut's own Archipelago client (port/ap_native.h), as far as this game has
// it: whether an item can be given now and giving it, the stars, the story, a game over, what a new file starts with, and for
// a slot of the game's own world the things of other worlds. Its chapters in any order are world_open.cpp's.
#include <string.h>

#include <algorithm>
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "port/mode_lending.h"
#include "port/ap_native.h"
#include "port/open_world.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "shared/shared.h"
#include "story_events/story_events.h"
#include "wld/fld/item/data.h"
#include "world_numbers.h"
#include "world_open.h"
#include "world_slot.h"

namespace {

using namespace pce::paper_cut;

// The GameCube game's numbers of the items this needs by themselves.
const int BOOTS = 0x6, HAMMER = 0x9, FIRST_STAR = 0x72, LAST_STAR = 0x78;
const int COINS = 10;

bool s_IsOn = false;
int s_Offline = PORT_AP_OFFLINE_NO;  // a slot's file that is played without a connection
bool IsFollowing() { return s_IsOn || s_Offline != PORT_AP_OFFLINE_NO; }
bool IsPlacing() { return s_IsOn || s_Offline == PORT_AP_OFFLINE_SEED; }
PortApPlaces s_Places = {};
int (*s_OpenArm)(char*, int, int*) = nullptr;
const char* (*s_RemoteText)(long long, int) = nullptr;
int (*s_Pickup)(int, long long, int) = nullptr;

pouch::PouchData* GetPouch() { return pce::features::IsInGame() ? pouch::g_PouchData : nullptr; }

/** A partner's number (pouch::PARTY_...) by the number the Archipelago world gives the item, 0 for another item. */
int FindPartner(int item) {
    switch (item) {
    case 0x37: return pouch::PARTY_CHRISTINE;
    case 0x38: return pouch::PARTY_NOKOTARO;
    case 0x39: return pouch::PARTY_CLOUD;
    case 0x3a: return pouch::PARTY_YOSHI;
    case 0x3b: return pouch::PARTY_VIVIAN;
    case 0x6f: return pouch::PARTY_BARREL;
    case 0x70: return pouch::PARTY_CHUCHULINA;
    default: return 0;
    }
}

/** The boots and the hammer come one after the other: the number of those Mario gets next. */
int GetNext(pouch::PouchData* pouch, int item) {
    const int level = item == BOOTS ? pouch->getBootsLv() : item == HAMMER ? pouch->getHammerLv() : 0;
    return level <= 0 ? item : item + std::min(level, 2);
}

bool Give(pouch::PouchData* pouch, int number) {
    const char* const pack = FindTroublePack(number);
    const char* const item = pack != nullptr ? pack : FindItem(number);
    if (item == nullptr || !pouch->canGetItem(item) || !pouch->getItem(item)) {
        return false;
    }
    wld::fld::item::SetCollected(as::string(item));
    return true;
}

int PutText(const std::u16string& text, char* out, int size) {
    if (out == nullptr || size <= 0) {
        return 0;
    }
    std::string name = pce::shared::ToUtf8(text);
    while (static_cast<int>(name.size()) >= size) {
        // cut between two letters, never inside one
        do {
            name.pop_back();
        } while (!name.empty() && (name.back() & 0xc0) == 0x80);
    }
    memcpy(out, name.c_str(), name.size() + 1);
    return static_cast<int>(name.size());
}

}  // namespace

namespace pce {
namespace paper_cut {

std::string GetRemoteText(long long place, bool isAbout) {
    const char* const text = s_IsOn && s_RemoteText != nullptr && place >= 0 ? s_RemoteText(place, isAbout ? 1 : 0) : nullptr;
    return text != nullptr ? text : "";
}

void TakeRemoteItem(long long place) {
    if (s_IsOn && s_Pickup != nullptr) {
        s_Pickup(PORT_AP_ROM_REMOTE, place, PORT_AP_GOES_IN);
    }
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portApNativeSet(int on) { s_IsOn = on != 0; }
int portApNativeOn(void) { return s_IsOn ? 1 : 0; }
// A place's flag is its own in this game and lies in the save, so what is found without a connection goes out at the next one by
// itself. What a slot's seed file has at its places is asked for all the same.
void portApNativeOffline(int how) { s_Offline = how; }
int portApPouchLent(void) { return portGameLends(PORT_LEND_POUCH) ? 1 : 0; }
int portApSessionOn(void) { return portApNativeOn(); }  // (this game has no session of another kind)
int portApProgressiveItem(int item) { return s_IsOn && GetPouch() != nullptr ? GetNext(GetPouch(), item) : item; }

int portApNativeCanGive(void) { return pce::features::IsFieldFree() ? 1 : 0; }

int portApNativeGive(int item) {
    pouch::PouchData* const pouch = GetPouch();
    if (pouch == nullptr) {
        return 0;
    }
    if (const int partner = FindPartner(item)) {
        // As the scripts' JoinParty does it. He comes out when he is called.
        pouch->party[partner].joined = true;
        return 1;
    }
    if (item == PORT_AP_ROM_TEN_COINS) {
        pouch->coin = static_cast<s16>(std::min<s32>(pouch->coin + COINS, pouch::COIN_MAX));
        return 1;
    }
    if (item == PORT_AP_ROM_REMOTE) {
        return 1;  // another world's: nothing for the bag
    }
    if (item == PORT_AP_ROM_BRIEFCASE) {
        return Give(pouch, PORT_AP_BRIEFCASE_GAME) ? 1 : 0;
    }
    if (item >= FIRST_STAR && item <= LAST_STAR) {
        // A Crystal Star without its scene: its Star Power comes with it, and room for one more star's.
        const char* const star = FindItem(item);
        const u16 bit = static_cast<u16>(1 << (item - FIRST_STAR + 1));
        if (star != nullptr && pouch->checkItem(star) == 0 && !Give(pouch, item)) {
            return 0;
        }
        if ((pouch->starStones & bit) == 0) {
            pouch->starStones |= bit;
            pouch->maxAp = static_cast<s16>(std::min<s32>(100 * __builtin_popcount(pouch->starStones), pouch::MAX_AP_MAX));
            pouch->ap = pouch->maxAp;
        }
        return 1;
    }
    return Give(pouch, GetNext(pouch, item)) ? 1 : 0;
}

// The picture is the number Paper Cut's notices draw the item by; here the item's own number says the same.
int portApItemShown(int rom, char* name, int size) {
    if (name != nullptr && size > 0) {
        name[0] = '\0';
    }
    if (const int partner = FindPartner(rom)) {
        if (pouch::g_PouchData != nullptr) {
            PutText(pce::hud::GetGameText(pouch::g_PouchData->getPartyName(partner)), name, size);
        }
        return -1;  // Missing: a partner's picture among the items' icons.
    }
    if (rom == PORT_AP_ROM_REMOTE || rom == PORT_AP_ROM_TEN_COINS) {
        return -1;  // named by the server
    }
    int number = rom == PORT_AP_ROM_BRIEFCASE ? static_cast<int>(PORT_AP_BRIEFCASE_GAME) : rom;
    if (pouch::PouchData* const pouch = GetPouch()) {
        number = GetNext(pouch, number);
    }
    const char* const pack = FindTroublePack(rom);
    const char* const item = pack != nullptr ? pack : FindItem(number);
    if (item == nullptr) {
        return -1;
    }
    PutText(pce::hud::GetGameText(wld::fld::item::GetData(item)->labelName), name, size);
    return number;
}

int portApNativeStars(void) {
    pouch::PouchData* const pouch = GetPouch();
    int count = 0;
    for (int star = FIRST_STAR; pouch != nullptr && star <= LAST_STAR; star++) {
        const char* const item = FindItem(star);
        count += item != nullptr && pouch->checkItem(item) != 0 ? 1 : 0;
    }
    return count;
}

int portApNativeStoryRaw(void) { return story_events::GetNow(); }
int portApNativeStory(void) { return portOpenOn() ? portOpenChapterStory(8) : story_events::GetNow(); }

int portApNativeNoFile(void) { return pce::features::IsInGame() ? 0 : 1; }
int portApNativeGameOver(void) {
    const scene::Manager* const manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr &&
                   strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "F_GameOver") == 0
               ? 1
               : 0;
}

int portApNativeKill(void) {
    pouch::PouchData* const pouch = GetPouch();
    if (pouch == nullptr || pouch->side != pouch::SIDE_MARIO || !pce::features::IsFieldFree()) {
        return 0;
    }
    pouch->hp = 0;  // the field looks at it in every frame, and begins the game over by itself
    return 1;
}

int portApNativeRecipesCooked(void) { return CountFlags("GSWF_COOKED_"); }

void portApNativeOpenWestside(void) {
    // The cook stands aside as she does once she has her contact lens back.
    if (s_IsOn && pce::features::IsInGame()) {
        portSaveFlagPut(1188, 1);
    }
}

void portApNativeYoshi(int color, const char* name) {
    pouch::PouchData* const pouch = GetPouch();
    if (!s_IsOn || pouch == nullptr || !pouch->party[pouch::PARTY_YOSHI].joined) {
        return;
    }
    if (color >= pouch::PARTY_COLOR_GREEN && color <= pouch::PARTY_COLOR_WHITE) {
        pouch->party[pouch::PARTY_YOSHI].color = static_cast<u8>(color);
    }
    if (name != nullptr && name[0] != '\0') {
        const std::string wanted(name, std::min<size_t>(strlen(name), 8));
        if (wanted != pouch->yoshiName) {
            pouch->setYoshiName(wanted.c_str(), true);
        }
    }
}

int portApNativeStartFile(int hp, int fp, int bp, int level, int coins) {
    pouch::PouchData* const pouch = GetPouch();
    if (!s_IsOn || pouch == nullptr) {
        return 0;
    }
    const int marks = portSaveByte(PORT_GSW_AP_DIRTY_FIRST);
    if ((marks & PORT_AP_DIRTY_STARTED) != 0) {
        return 0;
    }
    portSaveBytePut(PORT_GSW_AP_DIRTY_FIRST, marks | PORT_AP_DIRTY_STARTED);  // once a file, whatever it was
    if (pouch->level != 1) {
        return 0;  // a file played before the session stays as it is
    }
    if (hp > 0) {
        pouch->maxHpBase = pouch->maxHp = pouch->hp = static_cast<s16>(hp);
    }
    if (fp >= 0) {
        pouch->maxFpBase = pouch->maxFp = pouch->fp = static_cast<s16>(fp);
    }
    if (bp >= 0) {
        pouch->unallocatedBp = static_cast<s16>(std::max(pouch->unallocatedBp + bp - pouch->maxBp, 0));
        pouch->maxBp = static_cast<s16>(bp);
    }
    if (level >= 1) {
        pouch->level = static_cast<s16>(level);
    }
    if (coins >= 0) {
        pouch->coin = static_cast<s16>(std::min(coins, static_cast<int>(pouch::COIN_MAX)));
    }
    return 1;
}

// What only a slot of the game's own world asks for: where each pickup came from, names of other worlds' items, its places
// in scenes and shelves. The built-in randomizer's items need none of it (world_placing.cpp): each place gives its item once
// by its own flag.
void portApNativeSetPickup(int (*pickup)(int, long long, int)) { s_Pickup = pickup; }
void portApNativeWatch(const unsigned long long*, const long long*, int, long long (*)(int)) {}
void portApNativeSetPlaces(const PortApPlaces* places) { s_Places = places != nullptr ? *places : PortApPlaces(); }
long long portApNativePlaceOf(int kind, int key) { return IsPlacing() && s_Places.placeOf != nullptr ? s_Places.placeOf(kind, key) : -1; }
int portApNativePlaceItem(long long place) { return IsPlacing() && place >= 0 && s_Places.item != nullptr ? s_Places.item(place) : 0; }
int portApNativePlaceGive(long long place) { return IsPlacing() && place >= 0 && s_Places.give != nullptr ? s_Places.give(place) : 0; }
int portApNativePlaceFlag(long long place) { return IsFollowing() && place >= 0 && s_Places.flag != nullptr ? s_Places.flag(place) : -1; }
int portApNativePlaceDone(long long place) { return IsFollowing() && place >= 0 && s_Places.done != nullptr ? s_Places.done(place) : 0; }
int portApPartnerOfRom(int rom) { return FindPartner(rom); }
int portApNativePlaceFound(long long place) { return IsFollowing() && place >= 0 && s_Places.found != nullptr ? s_Places.found(place) : 0; }
void portApNativeSetRemoteText(const char* (*text)(long long, int)) { s_RemoteText = text; }
void portApShelfAdd(const char*, const void*, int, int) {}

// A new file asks here whether it is to be the open world of a server's seed (world_open.cpp).
void portApNativeSetOpenArm(int (*arm)(char*, int, int*)) { s_OpenArm = arm; }
int portApNativeOpenArm(char* seed, int seedMax, int* doorStars) { return s_OpenArm != nullptr ? s_OpenArm(seed, seedMax, doorStars) : 0; }

}  // extern "C"

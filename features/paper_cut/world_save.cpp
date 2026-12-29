// The words and flags of the file in play by the GameCube game's numbers, as Paper Cut's own code asks for them
// (port/save_access.h, and the game's side of archipelago/ttyd_ap.h). The game's own go to the switches of the same meaning here, which have
// names. Paper Cut's own, whose numbers begin where the GameCube game's end, are kept in the file as switches of the
// port's own, so they are saved and loaded with it like all others.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>

#include "framework/kit.h"
#include "import_saves/convert.h"
#include "port/ap_native.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_events/story_events.h"
#include "travel/travel.h"
#include "wld/fld/item/data.h"
#include "wld/manager.h"
#include "wld/res/manager.h"
#include "world_numbers.h"
#include "world_places.h"

namespace {

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

template <size_t COUNT>
const char* FindName(const Pair (&pairs)[COUNT], int number) {
    // (the tables are in the order of their numbers)
    const Pair* const found =
        std::lower_bound(std::begin(pairs), std::end(pairs), number, [](const Pair& pair, int wanted) { return pair.number < wanted; });
    return found != std::end(pairs) && found->number == number ? found->name : nullptr;
}

// The first numbers that are Paper Cut's own (port/save_words.h): the GameCube game uses none from here on.
const int FIRST_OWN_BYTE = 1475, FIRST_OWN_FLAG = 5667;

/** Archipelago's notes of who gave the slot's own things stand in two gaps between the GameCube game's own words. */
bool IsOwnByte(int gsw) {
    return gsw >= FIRST_OWN_BYTE || (gsw >= PORT_GSW_AP_GIVEN_FIRST && gsw <= PORT_GSW_AP_GIVEN_LAST) ||
           (gsw >= PORT_GSW_AP_COPIED_FIRST && gsw <= PORT_GSW_AP_COPIED_LAST);
}

bool IsOpen() { return pouch::g_Switch != nullptr && pouch::g_PouchData != nullptr; }

/**
 * Paper Cut's own bytes, four to a word of the file. They stand in memory in one piece as well, since some of the code
 * asks for the address of a word and writes there; what differs goes into the file at the end of the frame.
 */
class OwnBytes {
public:
    unsigned char* get() {
        update();
        return m_Bytes;
    }
    int read(int index) {
        updateWord(index / 4);
        return m_Bytes[index];
    }
    void write(int index, int value) {
        updateWord(index / 4);
        m_Bytes[index] = static_cast<unsigned char>(value);
        updateWord(index / 4);
    }
    void update() {
        for (int word = FIRST_OWN_BYTE / 4; word < PORT_GSW_COUNT / 4; word++) {
            updateWord(word);
        }
    }

private:
    void updateWord(int word) {
        char name[32];
        snprintf(name, sizeof(name), "PCE_GSW_%d", word);
        const s32 inFile = pouch::g_Switch->getGsw(name);
        if (inFile != m_InFile[word]) {
            // Another file, or an older state of it: its bytes count.
            m_InFile[word] = inFile;
            memcpy(&m_Bytes[word * 4], &inFile, sizeof(inFile));
            return;
        }
        s32 now;
        memcpy(&now, &m_Bytes[word * 4], sizeof(now));
        if (now != inFile) {
            pouch::g_Switch->setGsw(name, now);
            m_InFile[word] = now;
        }
    }

    alignas(16) unsigned char m_Bytes[PORT_GSW_COUNT] = {};
    s32 m_InFile[PORT_GSW_COUNT / 4] = {};
};
OwnBytes s_OwnBytes;

/** The word of the file with 32 of Paper Cut's own flags. */
std::string GetFlagWord(int number) { return "PCE_GSWF_" + std::to_string(number / 32); }

pce::features::EachFrame s_Frame([] {
    static bool s_WasInFile = false;
    const bool isInFile = pce::features::IsInGame() && IsOpen();
    if (isInFile) {
        s_OwnBytes.update();
        if (!s_WasInFile) {
            // (between two files there is always the title, which is in none)
            portApFileChanged(pouch::g_PouchData->startMode != pouch::START_NEW_GAME ? 1 : 0);
        }
    }
    s_WasInFile = isInFile;
});

}  // namespace

namespace pce {
namespace paper_cut {

const char* FindItem(int number) {
    const char* const name = FindName(ITEMS, number);
    // While the program starts, the mods' patches are read before the game's items are there to look it up.
    wld::res::ResElf* const items = g_Wld != nullptr && g_Wld->m_ItemData.get() != nullptr ? g_Wld->m_ItemData.getAs<wld::res::ResElf>() : nullptr;
    if (name == nullptr || items == nullptr || items->m_File == nullptr) {
        return name;
    }
    return wld::fld::item::GetData(name) != nullptr ? name : nullptr;
}

const char* FindFlag(int number) { return FindName(FLAGS, number); }
const char* FindWord(int number) { return FindName(WORDS, number); }

int CountFlags(const char* start) {
    int count = 0;
    for (const Pair& flag : FLAGS) {
        count += strncmp(flag.name, start, strlen(start)) == 0 && IsOpen() && pouch::g_Switch->getGswf(flag.name) ? 1 : 0;
    }
    return count;
}

}  // namespace paper_cut
}  // namespace pce

using namespace pce::paper_cut;

extern "C" {

// The game's side of archipelago/ttyd_ap.h, which can only be included with the archipelago folder at hand.
int portApGswfGet(int flag);
void portApGswfSet(int flag);
int portApGswGet(int index);
void portApGswSet(int index, int value);
uint8_t* portApGswBytes(void);
const char* portApMapName(void);
int portApInFile(void);
void* portApReadDiscFile(const char* path, int* size);
int portApSellPrice(int item);
void portApSetSellPrice(int item, int price);
int portApBuyPrice(int item);

int portSaveOpen(void) { return IsOpen() ? 1 : 0; }

int portSaveByte(int gsw) {
    if (!IsOpen() || gsw < 0 || gsw >= PORT_GSW_COUNT) {
        return 0;
    }
    if (IsOwnByte(gsw)) {
        return s_OwnBytes.read(gsw);
    }
    // Missing: what this game keeps for the numbers without a pair in the table; they read as never set.
    const char* const name = FindWord(gsw);
    return name != nullptr ? pouch::g_Switch->getGsw(name) & 0xff : 0;
}

void portSaveBytePut(int gsw, int value) {
    if (!IsOpen() || gsw < 0 || gsw >= PORT_GSW_COUNT) {
        return;
    }
    if (IsOwnByte(gsw)) {
        s_OwnBytes.write(gsw, value);
    } else if (const char* const name = FindWord(gsw)) {
        pouch::g_Switch->setGsw(name, value & 0xff);
    }
}

int portSaveFlag(int gswf) {
    if (!IsOpen() || gswf < 0 || gswf >= PORT_GSWF_COUNT) {
        return 0;
    }
    if (gswf >= FIRST_OWN_FLAG) {
        return static_cast<u32>(pouch::g_Switch->getGsw(GetFlagWord(gswf).c_str())) >> (gswf % 32) & 1;
    }
    // Missing: as for the bytes.
    const char* const name = FindFlag(gswf);
    return name != nullptr ? pouch::g_Switch->getGswf(name) : IsPlaceEmptied(gswf);
}

void portSaveFlagPut(int gswf, int on) {
    if (!IsOpen() || gswf < 0 || gswf >= PORT_GSWF_COUNT) {
        return;
    }
    if (gswf >= FIRST_OWN_FLAG) {
        const std::string word = GetFlagWord(gswf);
        const u32 before = static_cast<u32>(pouch::g_Switch->getGsw(word.c_str()));
        const u32 bit = 1u << (gswf % 32), after = on ? before | bit : before & ~bit;
        if (after != before) {
            pouch::g_Switch->setGsw(word.c_str(), static_cast<s32>(after));
        }
    } else if (const char* const name = FindFlag(gswf)) {
        pouch::g_Switch->setGswf(name, on != 0);
    } else {
        SetPlaceEmptied(gswf, on != 0);
    }
}

// The word 0 is the story, which this game keeps by the event's name.
int portApGswGet(int index) {
    // (a place of a seed whose word this game hasn't: whether its thing was taken says as much)
    return index == 0 ? story_events::GetNow() : std::max(portSaveByte(index), GetPlaceWord(index));
}

void portApGswSet(int index, int value) {
    if (index != 0) {
        portSaveBytePut(index, value);
    } else if (IsOpen()) {
        snprintf(pouch::g_PouchData->gswEvent, sizeof(pouch::g_PouchData->gswEvent), "%s", pce::import_saves::FindEvent(value));
    }
}

int portApGswfGet(int flag) { return portSaveFlag(flag) != 0 || IsPlaceEmptied(flag) ? 1 : 0; }
void portApGswfSet(int flag) { portSaveFlagPut(flag, 1); }

// Of these only Paper Cut's own are the file's, which is all that is asked for; those below are always 0.
uint8_t* portApGswBytes(void) {
    static uint8_t s_None[PORT_GSW_COUNT];
    if (!IsOpen()) {
        memset(s_None, 0, sizeof(s_None));  // no file to write to
        return s_None;
    }
    return s_OwnBytes.get();
}

int portApInFile(void) { return pce::features::IsInGame() ? 1 : 0; }

const char* portApMapName(void) {
    static std::string s_Room;
    s_Room = pce::features::IsInGame() ? pce::travel::GetRoom() : "";
    return s_Room.c_str();
}

int portApBuyPrice(int item) {
    const char* const name = FindItem(item);
    return name != nullptr ? wld::fld::item::GetData(name)->price : 0;
}

int portApSellPrice(int item) {
    const char* const name = FindItem(item);
    return name != nullptr ? wld::fld::item::GetData(name)->tradePrice : 0;
}

void portApSetSellPrice(int item, int price) {
    if (const char* const name = FindItem(item)) {
        // (the table is the running game's own copy, as in Paper Cut: the change lasts until the game ends)
        const_cast<wld::fld::item::ItemData*>(wld::fld::item::GetData(name))->tradePrice = static_cast<u16>(price);
    }
}

// Missing: the GameCube disc. This game has its own files instead, and none of the disc's modules.
void* portApReadDiscFile(const char*, int* size) {
    if (size != nullptr) {
        *size = 0;
    }
    return nullptr;
}

}  // extern "C"

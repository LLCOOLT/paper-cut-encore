// One item storage for all files. While a file is played, the shared storage is its own storage; it is written to
// shared_storage.txt in the save folder only as the file is saved. So whatever was stored or taken out and not saved is
// neither lost nor there twice.
//
// The file itself says that its stored items are those of the shared storage, by the number of that storage. A file without
// it brings its own items along when it first comes in. It also says from which writing of the shared storage its items
// are: if nobody has written it since, the file's own items are right, with what was stored and taken out since then. That
// is so after a game over, which goes back to the last room and not to the last save, and after a mode.

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"

bool pce_IsGuestFile();  // features/online/world.cpp

namespace {

using namespace pce;

const char FILE_NAME[] = "shared_storage.txt";
const char MARK[] = "GSW_PCE_SHARED_STORAGE";  // in the save: the number of the storage its items are in
const char TURN[] = "GSW_PCE_SHARED_STORAGE_TURN";  // and which writing of it they come from
const char NO_ITEM[] = "ITEM_NULL";
// In the save too, with an item's id after it: how many of them the file has put aside, as there was no room for them. It gets them back
// when it leaves the shared storage.
const char ASIDE[] = "GSW_PCE_STORAGE_ASIDE_";

struct Storage {
    s32 number = 0;  // 0: there is none yet
    s32 turn = 0;    // how often it was written
    std::vector<std::string> items;
};

/** The first line has the number and the turn, the others are the items. */
Storage Read() {
    Storage storage;
    const std::vector<std::string> lines = features::ReadLines(FILE_NAME);
    if (!lines.empty()) {
        char* end = nullptr;
        storage.number = static_cast<s32>(strtol(lines[0].c_str(), &end, 10));
        storage.turn = static_cast<s32>(strtol(end, nullptr, 10));
        for (size_t i = 1; i < lines.size() && storage.items.size() < pouch::KEEP_ITEM_COUNT; i++) {
            if (!lines[i].empty()) {
                storage.items.push_back(lines[i]);
            }
        }
    }
    return storage;
}

std::vector<std::string> GetOwn() {
    std::vector<std::string> items;
    for (const std::string& item : pouch::g_PouchData->keepItems) {
        if (item != NO_ITEM && !item.empty()) {
            items.push_back(item);
        }
    }
    return items;
}

void SetOwn(const std::vector<std::string>& items) {
    for (size_t i = 0; i < pouch::KEEP_ITEM_COUNT; i++) {
        pouch::g_PouchData->keepItems[i] = i < items.size() ? items[i] : NO_ITEM;
    }
}

bool s_IsIn = false;       // the file played uses the shared storage
bool s_IsLooked = false;   // at the file played, since it was loaded or the option changed
bool s_WasOn = false;

void SetMark(s32 number, s32 turn) {
    pouch::g_Switch->setGsw(MARK, number);
    pouch::g_Switch->setGsw(TURN, turn);
}

/** Nothing of the shared storage stays in a file that doesn't use it. */
void ClearMark() {
    pouch::g_Switch->m_Gsw.erase(MARK);
    pouch::g_Switch->m_Gsw.erase(TURN);
}

void PutAside(const std::string& item) {
    const std::string name = ASIDE + item;
    pouch::g_Switch->setGsw(name.c_str(), pouch::g_Switch->getGsw(name.c_str()) + 1);
}

/** What the file has put aside, which is so no more. */
std::vector<std::string> TakeAside() {
    std::vector<std::string> items;
    auto& numbers = pouch::g_Switch->m_Gsw;
    for (auto it = numbers.begin(); it != numbers.end();) {
        const std::string name(it->first.c_str());
        if (name.compare(0, sizeof(ASIDE) - 1, ASIDE) != 0) {
            ++it;
            continue;
        }
        items.insert(items.end(), static_cast<size_t>(std::max<s32>(it->second, 0)), name.substr(sizeof(ASIDE) - 1));
        it = numbers.erase(it);
    }
    return items;
}

/** What the file has put aside comes back to `items`, its own, as far as there is room; the rest goes on waiting. */
void GiveBack(std::vector<std::string> items) {
    for (const std::string& item : TakeAside()) {
        if (items.size() < pouch::KEEP_ITEM_COUNT) {
            items.push_back(item);
        } else {
            PutAside(item);
        }
    }
    SetOwn(items);
}

/** The shared storage as this file sees it: with its own changes, if nobody else has written it since. */
Storage GetView() {
    Storage storage = Read();
    if (storage.number != 0 && pouch::g_Switch->getGsw(MARK) == storage.number && pouch::g_Switch->getGsw(TURN) == storage.turn) {
        storage.items = GetOwn();
    }
    return storage;
}

void Enter() {
    Storage storage = GetView();
    if (storage.number == 0 || pouch::g_Switch->getGsw(MARK) != storage.number) {
        // What doesn't fit is put aside.
        bool isFull = false;
        for (const std::string& item : GetOwn()) {
            if (storage.items.size() < pouch::KEEP_ITEM_COUNT) {
                storage.items.push_back(item);
            } else {
                PutAside(item);
                isFull = true;
            }
        }
        if (isFull) {
            shared::OpenText(shared::GetText("SHARED_STORAGE_FULL"));
        }
    }
    if (storage.number == 0) {
        storage.number = static_cast<s32>(time(nullptr) & 0x3fffffff) + 1;
    }
    SetMark(storage.number, storage.turn);
    SetOwn(storage.items);
    s_IsIn = true;
}

/** The option is off. A file that was saved with it goes on with the shared storage until it is saved again. */
void Look() {
    const s32 mark = pouch::g_Switch->getGsw(MARK);
    if (mark != 0 && mark == Read().number) {
        Enter();
    } else {
        // (or that storage is gone: the file keeps the items it had)
        ClearMark();
        const auto& numbers = pouch::g_Switch->m_Gsw;
        if (std::any_of(numbers.begin(), numbers.end(), [](const auto& number) { return strncmp(number.first.c_str(), ASIDE, sizeof(ASIDE) - 1) == 0; })) {
            GiveBack(GetOwn());
        }
    }
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame()) {
        s_IsLooked = s_IsIn = false;
        return;
    }
    const bool isOn = pce_GetOption("shared_storage.shares") != 0;
    if ((s_IsLooked && isOn == s_WasOn) || !features::IsFieldFree() || features::IsModeOn() || pce_IsGuestFile()) {
        return;
    }
    s_IsLooked = true;
    s_WasOn = isOn;
    if (s_IsIn) {
        return;  // turned off, it ends as the file is saved; turned on again before that, it just goes on
    }
    if (isOn) {
        Enter();
    } else {
        Look();
    }
});

}  // namespace

/** The file played is about to be saved. With the option off, its stored items stay behind in the shared storage, and it has those again that it had put aside. */
void pce_SaveStorage() {
    if (!s_IsIn) {
        return;
    }
    const s32 turn = std::max(Read().turn, pouch::g_Switch->getGsw(TURN)) + 1;
    std::vector<std::string> lines = {std::to_string(pouch::g_Switch->getGsw(MARK)) + " " + std::to_string(turn)};
    for (const std::string& item : GetOwn()) {
        lines.push_back(item);
    }
    if (!features::WriteLines(FILE_NAME, lines)) {
        return;
    }
    if (pce_GetOption("shared_storage.shares") != 0) {
        pouch::g_Switch->setGsw(TURN, turn);
    } else {
        GiveBack({});
        ClearMark();
        s_IsIn = false;
    }
}

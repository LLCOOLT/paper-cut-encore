// "Each in their own game": everybody keeps an adventure of their own, and what is known is known to all: the enemies tattled, the items,
// badges and dishes that have been found (as the logs list them) and the gallery. Those only ever fill up, so two files can be put
// together in any order and nothing of a story is touched. The story, items and coins are own_share.cpp's.
#include <stdio.h>

#include <algorithm>
#include <iterator>
#include <set>
#include <string>

#include "file_fields.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/mode.h"
#include "online.h"
#include "own_files.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"

bool pce_IsGuestFile();  // world.cpp

namespace pce {
namespace online {
namespace {

const double EVERY_SECONDS = 1.0;

/** A switch, told as its field: a byte that is 0 or 1. */
bool IsRecord(const std::string& name) {
    static const std::string FLAGS = std::string("Switch") + FIELD_SEPARATOR + "m_gf_table" + FIELD_SEPARATOR;
    static const char* const KINDS[] = {"GSWF_BTL_MONOSIRI_", "SysItem_"};
    static const std::string GALLERY = std::string("mario") + FIELD_SEPARATOR + "gallery_";
    if (name.compare(0, GALLERY.size(), GALLERY) == 0) {
        return true;
    }
    return name.compare(0, FLAGS.size(), FLAGS) == 0 && std::any_of(std::begin(KINDS), std::end(KINDS), [&name](const char* kind) {
               return name.compare(FLAGS.size(), std::string(kind).size(), kind) == 0;
           });
}

/** An item in the log of what was ever found. */
bool IsFind(const std::string& name) {
    static const std::string START = std::string("Switch") + FIELD_SEPARATOR + "m_gf_table" + FIELD_SEPARATOR + "SysItem_";
    return name.compare(0, START.size(), START) == 0;
}

bool IsSet(const std::string& value) { return value.size() == 1 && value[0] != 0; }

Fields ReadRecords() {
    Fields fields = ReadFields();
    for (auto it = fields.begin(); it != fields.end();) {
        it = IsRecord(it->first) && IsSet(it->second) ? std::next(it) : fields.erase(it);
    }
    return fields;
}

std::set<std::string> s_FromOthers;  // finds in the log that this file knows from others only
Fields s_Told;  // what the others know from this game or it from them
uint32_t s_Ids[MAX_PLAYERS];
double s_NextAt = 0.0;

bool s_IsHostOwn = false;  // the host has said so, by telling his

bool IsOn() {
    const bool isPicked = GetRoom().isHost() ? IsEachInOwnGame() : s_IsHostOwn;
    return GetRoom().isInRoom() && isPicked && !IsWorldShared() && !IsFileLent() && IsFileOwn() && !pce_IsGuestFile();
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    Fields arrived;
    if (!UnpackFields(&reader, &arrived)) {
        return;
    }
    s_IsHostOwn = s_IsHostOwn || message.from == 0;
    if (!IsOn() || !tools::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    Fields fields;
    for (const auto& one : arrived) {
        // (between joined files the finds go with the items: own_share.cpp)
        if (IsRecord(one.first) && IsSet(one.second) && !(IsFind(one.first) && AreFilesJoined(message.from))) {
            fields[one.first] = std::string(1, '\1');
        }
    }
    const Fields own = ReadRecords();
    for (auto it = fields.begin(); it != fields.end();) {
        s_Told[it->first] = it->second;
        it = own.count(it->first) == 0 ? std::next(it) : fields.erase(it);
    }
    if (!fields.empty() && KeepCopyFirst()) {
        fprintf(stderr, "[online] records: %d new ones from player %d\n", static_cast<int>(fields.size()), message.from + 1);
        WriteFields(fields);
        for (const auto& one : fields) {
            if (IsFind(one.first)) {
                s_FromOthers.insert(one.first);
            }
        }
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_RECORDS, Take);
        return true;
    }();
    (void)s_IsListening;
    s_IsHostOwn = s_IsHostOwn && GetRoom().isInRoom();
    if (!tools::IsInGame()) {
        s_FromOthers.clear();  // the next file is another
    }
    if (!IsOn() || !tools::IsInGame()) {
        s_Told.clear();
        std::fill(std::begin(s_Ids), std::end(s_Ids), 0u);
        return;
    }
    if (GetTime() < s_NextAt || !tools::IsFieldFree()) {
        return;
    }
    s_NextAt = GetTime() + EVERY_SECONDS;
    const Fields records = ReadRecords();
    Fields fresh;
    for (const auto& one : records) {
        if (s_Told.count(one.first) == 0) {
            fresh.insert(one);
        }
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const Player& player = GetRoom().getPlayer(seat);
        const uint32_t id = player.isHere && seat != GetRoom().getSeat() ? player.id : 0u;
        if (id != 0 && id != s_Ids[seat]) {
            GetRoom().send(MESSAGE_RECORDS, PackFields(records), seat, true);  // he is new: everything
        } else if (id != 0 && !fresh.empty()) {
            GetRoom().send(MESSAGE_RECORDS, PackFields(fresh), seat, true);
        }
        s_Ids[seat] = id;
    }
    s_Told.insert(fresh.begin(), fresh.end());
});

}  // namespace

bool IsOthersRecord(const std::string& name) { return s_FromOthers.count(name) != 0; }
void ForgetOthersRecords() { s_FromOthers.clear(); }

}  // namespace online
}  // namespace pce

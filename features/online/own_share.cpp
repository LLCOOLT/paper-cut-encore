// "Each in their own game", what the players' own files have in common, by Paper Cut's rules (docs/ONLINE_SHARING.md): the story, the
// flags, coins, Star Pieces, items, badges, partners and Mario's level. A file is changed for good here, and not lent. So
//   - it is copied to the co-op copies before the first change (Start menu, Files: it can be put back into a slot),
//   - joining only ever adds: the further of two stories, a flag that either has, never fewer of anything,
//   - and an item is only taken over if this file never had one of its kind. One that was sold or used up here doesn't come back.
//
// Every guest joins with the host. Afterwards each tells the host what changes in his file; the host changes his own and tells the
// others. Numbers and items that two players can change at once go as differences (shared_counts.h).
//
// Unlike Paper Cut, which knows what lay in each emptied place, the items are compared by the game's own list of what was ever found;
// and what players in different areas do to the flags of an area isn't kept for later.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "adventure_book/book.h"
#include "encore/lent_places.h"
#include "file_fields.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "online.h"
#include "own_files.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "randomizer/seed.h"
#include "shared_counts.h"
#include "tool_kit/tools.h"

bool pce_HasGswEvent(const char* name);  // game/src/pouch/script.cpp
bool pce_IsGuestFile();                  // world.cpp

namespace pce {
namespace online {
namespace {

enum Step : u8 {
    STEP_OFFER = 1,  // the host: his room is one of own games, and which kind of file he plays
    STEP_JOIN,       // a guest: all of his
    STEP_JOINED,     // the host: all of his, with what the guest brought
    STEP_CHANGES,
    STEP_COUNTS,  // the host's coins and pieces now
    STEP_REFUSED,
};
const double EVERY_SECONDS = 0.5, OFFER_SECONDS = 5.0, COUNTS_SECONDS = 15.0, QUIET_SECONDS = 4.0;
const int SHINES_A_RANK = 3;
const char EVENT_FIELD[] = "sw_event_str";

std::string Name(const char* first, const std::string& second) { return std::string(first) + FIELD_SEPARATOR + second; }
bool StartsWith(const std::string& text, const std::string& start) { return text.compare(0, start.size(), start) == 0; }

const std::string FLAGS = Name("Switch", "m_gf_table") + FIELD_SEPARATOR, WORDS = Name("Switch", "m_gs_table") + FIELD_SEPARATOR;
const std::string AREA_FLAGS = Name("Switch", "m_groupf_table") + FIELD_SEPARATOR, AREA_WORDS = Name("Switch", "m_groups_table") + FIELD_SEPARATOR;
const std::string PARTY = std::string("party") + FIELD_SEPARATOR;
// Mario's level is one with what was chosen at each.
const char* const LEVEL[] = {"lv", "star_point", "max_hp_base", "max_fp_base", "bp_base"};
const char* const HIGHER[] = {"max_ap", "pp", "starRank", "batstage_set", "jump_lv", "hammer_lv", "renzokuJumpMaxCount"};

bool IsOf(const std::string& name, const char* const* begin, const char* const* end) {
    return std::any_of(begin, end, [&name](const char* one) { return name == Name("mario", one); });
}
bool IsLevel(const std::string& name) { return IsOf(name, std::begin(LEVEL), std::end(LEVEL)); }
bool IsHigher(const std::string& name) { return IsOf(name, std::begin(HIGHER), std::end(HIGHER)); }
bool IsStars(const std::string& name) { return name == Name("mario", "super_action"); }
bool IsArea(const std::string& name) { return StartsWith(name, AREA_FLAGS) || StartsWith(name, AREA_WORDS); }
bool IsPartner(const std::string& name) {
    if (!StartsWith(name, PARTY)) {
        return false;
    }
    const std::string last = name.substr(name.rfind(FIELD_SEPARATOR) + 1);
    return last == "is_joined" || last == "is_away" || last == "lv";
}

/** What goes from one file into another at all. */
bool IsCommon(const std::string& name) {
    // (the floor of the Pit where somebody is now, which everybody has for himself)
    static const std::string OWN[] = {WORDS + "GSW_JON_FLOOR"};
    if (std::find(std::begin(OWN), std::end(OWN), name) != std::end(OWN)) {
        return false;
    }
    // This program's own words: the seed, hardcore's mark, what is each player's alone. No way to tell them apart by their names.
    if ((StartsWith(name, FLAGS) || StartsWith(name, WORDS)) && name.find("PCE") != std::string::npos) {
        return false;
    }
    return name == EVENT_FIELD || StartsWith(name, FLAGS) || StartsWith(name, WORDS) || IsArea(name) || IsLevel(name) || IsHigher(name) ||
           IsStars(name) || IsPartner(name) || IsCounted(name);
}

/** A number of the file, whatever its size. */
long long ToNumber(const std::string& value) {
    long long number = 0;
    if (value.empty() || value.size() > sizeof(number)) {
        return 0;
    }
    memcpy(&number, value.data(), value.size());
    const int unused = static_cast<int>(8 * (sizeof(number) - value.size()));
    return static_cast<long long>(static_cast<unsigned long long>(number) << unused) >> unused;
}
long long GetNumber(const Fields& fields, const std::string& name) {
    const auto it = fields.find(name);
    return it != fields.end() ? ToNumber(it->second) : 0;
}

std::string GetArea() { return GetMapName().substr(0, 3); }

std::string GetJoinedField(s32 partner) { return PARTY + std::to_string(partner) + FIELD_SEPARATOR + "is_joined"; }

Fields ReadCommon() {
    Fields fields = ReadFields();
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        const auto joined = fields.find(GetJoinedField(id));
        if (joined != fields.end() && !pce_HasPartnerHimself(id)) {
            joined->second.assign(joined->second.size(), '\0');  // (a friend of another game in his place doesn't bring him to the others)
        }
    }
    for (auto it = fields.begin(); it != fields.end();) {
        it = IsCommon(it->first) ? std::next(it) : fields.erase(it);
    }
    return fields;
}

/** Leaves of what arrived only what is common, and of the area's only if both are in it. */
void Sift(Fields* fields, const std::string& area) {
    for (auto it = fields->begin(); it != fields->end();) {
        const bool isDifference = !it->first.empty() && it->first[0] == DIFFERENCE_MARK;
        const std::string name = isDifference ? it->first.substr(1) : it->first;
        const bool isGood = isDifference ? IsSharedCount(name) || GetSharedList(name) == name : IsCommon(name) && (!IsArea(name) || area == GetArea());
        it = isGood ? std::next(it) : fields->erase(it);
    }
}

/** Puts these into the file. The story goes on, never back, and the most HP follow the level. */
void Write(Fields fields) {
    const auto event = fields.find(EVENT_FIELD);
    if (event != fields.end()) {
        const std::string name = event->second.c_str();
        fields.erase(event);
        if (pce_HasGswEvent(name.c_str())) {
            pouch::GswEvent().set_v(as::string(name.c_str()));
        }
    }
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        const auto joined = fields.find(GetJoinedField(id));
        if (joined != fields.end() && ToNumber(joined->second) != 0) {
            pce_PartnerJoins(id);  // the place is his own from here on, whoever had it
        }
    }
    WriteFields(fields);
    pouch::PouchData& pouch = *pouch::g_PouchData;
    pouch.maxHpBase = std::clamp<s16>(pouch.maxHpBase, 1, 200);
    pouch.maxFpBase = std::clamp<s16>(pouch.maxFpBase, 0, 200);
    pouch.maxBp = std::clamp<s16>(pouch.maxBp, 0, 99);
    pouch.reviseMarioParam();
    pouch.revisePartyParam();
}

/** The rule for a value of the file; only flags and words have one of their own. */
OwnRule GetRule(const std::string& name) {
    return StartsWith(name, FLAGS) ? GetOwnRule(name.substr(FLAGS.size())) : StartsWith(name, WORDS) ? GetOwnRule(name.substr(WORDS.size())) : OWN_RULE_MORE;
}

int GetEventNumber(const Fields& fields) {
    const auto it = fields.find(EVENT_FIELD);
    return it != fields.end() && pce_HasGswEvent(it->second.c_str()) ? pouch::GetGswEventNo(it->second.c_str(), 0) : -1;
}

/** The other file's values that this one takes when the two are joined. */
Fields Join(const Fields& own, const Fields& other) {
    Fields taken;
    const std::string LV = Name("mario", "lv"), POINTS = Name("mario", "star_point"), SHINES = Name("mario", "powerUpPiece"), PIECES = Name("mario", "starPiece");
    int shinesFound = 0, piecesFound = 0;  // there, and not here
    const bool isHigherLevel = GetNumber(other, LV) != GetNumber(own, LV) ? GetNumber(other, LV) > GetNumber(own, LV) : GetNumber(other, POINTS) > GetNumber(own, POINTS);
    // Two alike in the story: the host's counts, who is joined with first.
    const int step = GetEventNumber(own), otherStep = GetEventNumber(other);
    const long long trouble = GetNumber(own, WORDS + "GSW_IRI_NUM"), otherTrouble = GetNumber(other, WORDS + "GSW_IRI_NUM");
    const bool isGuest = !GetRoom().isHost();
    const bool isStoryTaken = otherStep != step ? otherStep > step : isGuest;
    const bool isTroubleTaken = otherTrouble != trouble ? otherTrouble > trouble : isGuest;
    const auto isTaken = [&](OwnRule rule) { return rule == OWN_RULE_STORY ? isStoryTaken : isTroubleTaken; };
    for (const auto& one : own) {
        if (const OwnRule rule = GetRule(one.first); rule != OWN_RULE_MORE && isTaken(rule) && other.count(one.first) == 0) {
            taken[one.first] = std::string(one.second.size(), '\0');  // (a switch that a file hasn't got is 0)
        }
    }
    long long ranks[2] = {};  // of all partners: here, and the higher of each
    for (const auto& one : other) {
        const std::string& name = one.first;
        const long long here = GetNumber(own, name), there = ToNumber(one.second);
        const bool isPartner = IsPartner(name), isAway = isPartner && name.substr(name.rfind(FIELD_SEPARATOR) + 1) == "is_away";
        if (isPartner && name.substr(name.rfind(FIELD_SEPARATOR) + 1) == "lv") {
            ranks[0] += here;
            ranks[1] += std::max(here, there);
        }
        if (there != 0 && here == 0) {
            shinesFound += StartsWith(name, FLAGS + "GSWF_SHINE_");
            piecesFound += StartsWith(name, FLAGS + "GSWF_STARPIECE_");
        }
        if (name == EVENT_FIELD) {
            taken.insert(one);  // (Write only goes on)
        } else if (const OwnRule rule = GetRule(name); rule != OWN_RULE_MORE) {
            if (isTaken(rule)) {
                taken.insert(one);
            }
        } else if (IsLevel(name)) {
            if (isHigherLevel) {
                taken.insert(one);
            }
        } else if (IsStars(name)) {
            const u16 both = static_cast<u16>(here | there);
            taken[name].assign(reinterpret_cast<const char*>(&both), sizeof(both));
        } else if (!GetSharedList(name).empty() || name == SHINES || name == PIECES || isAway) {
            // (below; and a partner who is away here stays so)
        } else if (there > here || (own.count(name) == 0 && there != 0)) {
            taken.insert(one);
        }
    }
    // Counted from the places that only the other has emptied; the sprites less what the ranks that come along have cost.
    const auto set = [&taken](const std::string& name, long long number) {
        const s16 left = static_cast<s16>(std::clamp<long long>(number, 0, COUNT_MOST));
        taken[name].assign(reinterpret_cast<const char*>(&left), sizeof(left));
    };
    set(SHINES, GetNumber(own, SHINES) + shinesFound - SHINES_A_RANK * (ranks[1] - ranks[0]));
    set(PIECES, std::max(GetNumber(own, PIECES) + piecesFound, GetNumber(other, PIECES)));
    // Key items and badges that this file never had. What is used up stays each player's, as nobody can say what became of it.
    for (const char* second : {"key_item_str", "have_badge_str"}) {
        const std::string list = Name("mario", second);
        std::vector<std::string> items = ReadList(own, list);
        const size_t count = items.size();
        for (const std::string& id : ReadList(other, list)) {
            const std::string find = FLAGS + "SysItem_" + id + "_Collected";
            if ((GetNumber(own, find) == 0 || IsOthersRecord(find)) && std::find(items.begin(), items.begin() + count, id) == items.begin() + count) {
                items.push_back(id);
            }
        }
        if (items.size() > count) {
            Fields places;
            for (auto it = own.lower_bound(list); it != own.end() && StartsWith(it->first, list); ++it) {
                places.insert(*it);
            }
            WriteList(&places, list, items);
            taken.insert(places.begin(), places.end());
        }
    }
    return taken;
}

bool s_IsJoined = false;       // a guest: with the host; the host: he tells
bool s_IsAsked = false;        // a guest has sent his
bool s_IsRefused = false;      // for this host
bool s_IsCopied = false;       // the file, before the first change
bool s_IsCopyFailed = false;   // nothing is shared then
uint32_t s_HostId = 0;
uint32_t s_Joined[MAX_PLAYERS];  // the host's: who told him all, by the players' numbers
Fields s_Last;
std::vector<Room::Message> s_Waiting;  // until the player is free
double s_NextAt = 0.0, s_OfferAt = 0.0, s_CountsAt = 0.0, s_ChangedAt = 0.0;
std::string s_HostsKind;
bool s_HasOffer = false;

/** Which seed the file is of; files of different kinds can't be joined. */
std::string GetKind() {
    const randomizer::Game* const game = randomizer::GetGame();
    return game == nullptr ? "" : game->isFromServer ? "archipelago" : game->options.seed;
}

bool IsOn() {
    return GetRoom().isInRoom() && !IsWorldShared() && !pce_IsGuestFile() && IsFileOwn() && (GetRoom().isHost() ? IsEachInOwnGame() : s_HasOffer);
}

void Forget() {
    s_IsJoined = s_IsAsked = s_IsRefused = s_HasOffer = false;
    std::fill(std::begin(s_Joined), std::end(s_Joined), 0u);
    s_Last.clear();
    s_Waiting.clear();
}

void Say(Step step, const Fields& fields, int seat) {
    GetRoom().send(MESSAGE_OWN_SHARE, Writer().put(step).text(GetArea()).block(PackFields(fields)).bytes, seat, true);
}
bool HasJoined(int seat) {
    const Player& player = GetRoom().getPlayer(seat);
    return seat != GetRoom().getSeat() && player.isHere && player.id != 0 && s_Joined[seat] == player.id;
}
/** To the host, or from him to every guest but `except`. */
void Tell(Step step, const Fields& fields, int except = -1) {
    if (!GetRoom().isHost()) {
        Say(step, fields, 0);
        return;
    }
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        if (seat != except && HasJoined(seat)) {
            Say(step, fields, seat);
        }
    }
}

/** What this player did since the last look. */
void TellChanges() {
    Fields fields = ReadCommon(), changes;
    for (const auto& one : fields) {
        const auto before = s_Last.find(one.first);
        if (before == s_Last.end() || before->second != one.second) {
            changes.insert(one);
        }
    }
    MakeDifferences(s_Last, fields, &changes);
    s_Last = std::move(fields);
    if (!changes.empty()) {
        s_ChangedAt = GetTime();
        Tell(STEP_CHANGES, changes);
    }
}

/** The file as it is now goes to the co-op copies, once for each room. Without a copy nothing may be changed. */
bool Copy() {
    if (!s_IsCopied && !s_IsCopyFailed) {
        s_IsCopied = KeepOwnFile(portTr("Each in their own game"), GetRoom().getCode(), PackFile());
        if (!s_IsCopied) {
            fprintf(stderr, "[online] own games: no copy of this file could be kept, so it stays as it is\n");
            s_IsCopyFailed = true;
            tools::Notify(features::ToWide(std::string(portTr("Each in their own game")) + ": " + portTr("The file couldn't be written.")));
        }
    }
    return s_IsCopied;
}

void JoinWith(const Fields& other) {
    const Fields own = ReadCommon();
    const Fields taken = Join(own, other);
    Write(taken);
    ForgetOthersRecords();
    adventure_book::PassChapterCards();
    s_Last = ReadCommon();
    s_ChangedAt = GetTime();
    int count = 0;
    for (const auto& one : s_Last) {
        const auto before = own.find(one.first);
        count += before == own.end() || before->second != one.second;
    }
    fprintf(stderr, "[online] own games: joined, %d values of this file are new\n", count);
}

void TakeChanges(Fields fields) {
    Fields current;
    for (auto it = fields.begin(); it != fields.end();) {
        if (it->first[0] != DIFFERENCE_MARK) {
            ++it;
            continue;
        }
        if (current.empty()) {
            current = ReadCommon();
        }
        AddDifference(it->first.substr(1), it->second, &current);
        it = fields.erase(it);
    }
    // A lower level of a guest who joined a moment ago isn't a change.
    if (fields.count(Name("mario", "lv")) != 0 && GetNumber(fields, Name("mario", "lv")) < pouch::g_PouchData->level) {
        for (const char* second : LEVEL) {
            fields.erase(Name("mario", second));
        }
    }
    for (const auto& one : current) {
        if (IsCounted(one.first)) {
            fields.insert(one);
        }
    }
    const bool isStory = std::any_of(fields.begin(), fields.end(), [](const auto& one) { return one.first.find(EVENT_FIELD) != std::string::npos; });
    Write(fields);
    if (isStory) {
        adventure_book::PassChapterCards();
    }
    s_Last = ReadCommon();
    s_ChangedAt = GetTime();
}

void Use(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const std::string area = reader.text();
    Fields fields;
    const Bytes packed = reader.block();
    Reader inner(packed);
    if (!reader.isGood || !UnpackFields(&inner, &fields)) {
        return;
    }
    Sift(&fields, area);
    const bool isHost = GetRoom().isHost();
    if (step == STEP_JOIN && isHost) {
        if (!Copy()) {
            return;
        }
        s_Joined[message.from] = GetRoom().getPlayer(message.from).id;
        JoinWith(fields);
        // All of it to everybody: joining twice changes nothing.
        Tell(STEP_JOINED, s_Last);
    } else if (step == STEP_JOINED && !isHost && message.from == 0 && s_IsAsked) {
        const bool isFirst = !s_IsJoined;
        s_IsJoined = true;
        if (isFirst) {
            TellChanges();  // what was done since the file was sent
        }
        JoinWith(fields);
        if (isFirst) {
            tools::Notify(features::ToWide(portTr("Each in their own game: everyone plays their own adventure now.")));
        }
    } else if (step == STEP_CHANGES && s_IsJoined && (isHost ? HasJoined(message.from) : message.from == 0)) {
        TellChanges();
        TakeChanges(fields);
        if (isHost) {
            Fields sent;
            Reader again(packed);
            UnpackFields(&again, &sent);
            // (the area is the guest's, not the host's)
            for (int seat = 1; seat < MAX_PLAYERS; seat++) {
                if (seat != message.from && HasJoined(seat)) {
                    GetRoom().send(MESSAGE_OWN_SHARE, Writer().put(STEP_CHANGES).text(area).block(PackFields(sent)).bytes, seat, true);
                }
            }
        }
    } else if (step == STEP_COUNTS && !isHost && message.from == 0 && s_IsJoined && GetTime() - s_ChangedAt > QUIET_SECONDS) {
        TellChanges();
        if (GetTime() - s_ChangedAt > QUIET_SECONDS) {
            Fields counts;
            for (const auto& one : fields) {
                if (IsSharedCount(one.first)) {
                    counts.insert(one);
                }
            }
            Write(counts);
            s_Last = ReadCommon();
        }
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    if (step == STEP_OFFER || step == STEP_REFUSED) {
        const std::string kind = reader.text();
        if (reader.isGood && message.from == 0 && !GetRoom().isHost()) {
            s_HasOffer = step == STEP_OFFER;
            s_HostsKind = kind;
        }
        return;
    }
    const size_t MOST_WAITING = 4000;
    if (IsOn() && s_Waiting.size() < MOST_WAITING) {
        s_Waiting.push_back(message);
    }
}

/** Why the two files stay apart, in Paper Cut's words; null: they don't. */
const char* GetRefusal() {
    const std::string own = GetKind();
    if (own == "archipelago" || s_HostsKind == "archipelago") {
        return "An Archipelago file can only be played online together: play in co-op.";
    }
    if (own == s_HostsKind) {
        return nullptr;
    }
    return s_HostsKind.empty() ? "Your file is a randomizer, Archipelago or hardcore file and the other player's isn't: play your own files with "
                                 "matching seeds, or play together in co-op."
           : own.empty()       ? "The other player's file is a randomizer, Archipelago or hardcore file and yours isn't: play your own files with "
                                 "matching seeds, or play together in co-op."
                               : "Your files are different randomizer, Archipelago or hardcore files: play your own files with matching seeds, or play "
                                 "together in co-op.";
}

tools::Task s_Task([] {
    static const bool s_IsListening = (Listen(MESSAGE_OWN_SHARE, Take), true);
    static_cast<void>(s_IsListening);
    const uint32_t host = GetRoom().isInRoom() ? GetRoom().getPlayer(0).id : 0;
    if (host == 0 || host != s_HostId || !tools::IsInGame()) {
        // Another host, or another file: joined again from the beginning, which changes nothing that is known already.
        s_IsCopied = s_IsCopied && host != 0;
        s_IsCopyFailed = s_IsCopyFailed && host != 0;
        if (host != s_HostId || s_IsJoined || s_IsAsked) {
            Forget();
        }
        s_HostId = host;
        s_OfferAt = 0.0;
        return;
    }
    if (GetRoom().isHost() && GetTime() > s_OfferAt) {
        s_OfferAt = GetTime() + OFFER_SECONDS;
        const bool isOffered = IsOn();
        if (isOffered || s_IsJoined) {
            GetRoom().send(MESSAGE_OWN_SHARE, Writer().put(isOffered ? STEP_OFFER : STEP_REFUSED).text(GetKind()).bytes, EVERYONE, true);
        }
    }
    if (!IsOn()) {
        if (s_IsJoined || s_IsAsked) {
            Forget();
        }
        return;
    }
    if (GetTime() < s_NextAt || IsFileLent() || !tools::IsFieldFree() || pouch::g_PouchData == nullptr) {
        return;
    }
    s_NextAt = GetTime() + EVERY_SECONDS;
    if (GetRoom().isHost()) {
        if (!s_IsJoined) {
            s_IsJoined = true;
            s_Last = ReadCommon();
        }
    } else if (!s_IsAsked && !s_IsRefused) {
        if (const char* const why = GetRefusal()) {
            s_IsRefused = true;
            tools::Notify(features::ToWide(portTr(why)));
            return;
        }
        if (!Copy()) {
            s_IsRefused = true;
            return;
        }
        s_IsAsked = true;
        s_Last = ReadCommon();
        Say(STEP_JOIN, s_Last, 0);
    }
    if (s_IsRefused) {
        s_Waiting.clear();
        return;
    }
    if (s_IsJoined) {
        TellChanges();
    }
    std::vector<Room::Message> waiting;
    waiting.swap(s_Waiting);
    for (const Room::Message& message : waiting) {
        Use(message);
    }
    if (GetRoom().isHost() && GetTime() - s_CountsAt > COUNTS_SECONDS && GetTime() - s_ChangedAt > QUIET_SECONDS) {
        s_CountsAt = GetTime();
        Fields counts;
        for (const auto& one : s_Last) {
            if (IsSharedCount(one.first)) {
                counts.insert(one);
            }
        }
        Tell(STEP_COUNTS, counts);
    }
});

}  // namespace

bool KeepCopyFirst() { return Copy(); }
bool AreFilesJoined(int seat) { return GetRoom().isHost() ? HasJoined(seat) : s_IsJoined; }

}  // namespace online
}  // namespace pce

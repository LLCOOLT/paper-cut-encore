// The shared adventure: the players of a room go through the host's story together. A guest who says yes keeps his own file
// aside, gets a copy of the host's, and has his own back when he leaves; meanwhile nothing of his is saved. What one does
// (a flag of the story, an item, coins) is told to the others as the values that changed.
//
// Everybody keeps his own HP and FP, place and badges worn. Battles can be fought together (battle.cpp).
//
// Not proven in play: how a map that is open takes a change from outside. A chest that another player opened stays closed
// to the eye until the map is entered again.
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <memory>

#include "encore/features.h"
#include "encore/restart.h"
#include "file_fields.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online.h"
#include "port/online_social.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "shared_counts.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

bool pce_HasGswEvent(const char* name);  // game/src/pouch/script.cpp
bool pce_IsBadgePractice();             // features/badge_try

namespace pce {
namespace online {
namespace {

enum Step : u8 { STEP_OFFER = 1, STEP_ASK = 2, STEP_FILE = 3, STEP_CHANGES = 4, STEP_STOP = 5,
                STEP_STAY = 6,    // a guest is in the story already, which the new host goes on with
                STEP_SUM = 7,     // the host: what the whole story comes to
                STEP_DIFFERS = 8  // a guest's comes to something else, and stays so
};

const double COMPARE_SECONDS = 0.5, SUM_SECONDS = 15.0, QUIET_SECONDS = 4.0;
const s32 LAST_GUEST = 20;  // the guests who follow Mario for a while are 8 to 20 (pouch::GetExPartyId)
const char EVENT_FIELD[] = "sw_event_str";
const std::string FLOOR_FIELD = std::string("Switch") + FIELD_SEPARATOR + "m_gs_table" + FIELD_SEPARATOR + PIT_FLOOR;

/** A guest's own file, and where he stood. */
struct Kept {
    pouch::PouchData pouch;
    pouch::Switch flags;
    std::string map;
    f32 place[4];
};
std::unique_ptr<Kept> s_Kept;
bool s_IsEachOwn = false;    // the host's pick for his room: no common story
bool s_IsSharing = false;    // this game tells and takes changes
bool s_IsOffered = false;    // the host offers it, and the question waits for Mario to stand free
bool s_IsReturning = false;  // the own file comes back as soon as he does
int s_ToldVersion = -1;      // of the room, when the host offered last
uint32_t s_ToldIds[MAX_PLAYERS];
uint32_t s_JoinedIds[MAX_PLAYERS];  // who said yes, for the host: only their changes count
bool s_HasAsked = false;            // this guest said yes, and the host's file is on its way
Bytes s_Arrived;             // the host's file, until it can be used
std::vector<Bytes> s_Later;  // and the changes that came after it
bool s_HasOffer = false;     // the host shares his adventure, whatever was answered
uint32_t s_OfferId = 0;      // which host the last offer came from
uint32_t s_HostId = 0;       // whose story it is
Fields s_Last;
double s_CompareAt = 0.0, s_ChangedAt = 0.0, s_SumAt = 0.0;
int s_DifferCount = 0;

/** The host: what a guest asked for while this game had no file to send (CanTell). */
struct HeldAsk {
    Step step;
    uint32_t id = 0;  // of the player; 0: nothing
};
HeldAsk s_HeldAsks[MAX_PLAYERS];

/** What belongs to each player or each program and is not shared. */
bool IsShared(const std::string& name) {
    static const char* const OWN[] = {"version",
                                      "stage_name",
                                      "course_name",
                                      "map_name",
                                      "bero_name",
                                      "player_side",
                                      "requested_player_side",
                                      "entry_mode",
                                      "is_kagemario",
                                      "countDownWork",
                                      "deathInfo",
                                      "nextFadeInfo",
                                      "playTime",
                                      "time",
                                      "year",
                                      "month",
                                      "day",
                                      "hour",
                                      "minute",
                                      "second",
                                      "follower"};
    static const char* const OWN_STATUS[] = {
        "hp", "fp", "ap", "audienceNum", "bp", "equip_badge_str", "new_badge", "mail_look", "majinai_turn_count"};
    const size_t end = name.find(FIELD_SEPARATOR);
    const std::string first = name.substr(0, end);
    if (std::find(std::begin(OWN), std::end(OWN), first) != std::end(OWN)) {
        return false;
    }
    // Everybody closes the summary of a chapter himself. Shared, the mark of it could go to and fro between two games, and with each
    // time the page would be up again.
    if (name.find("GSW_PCE_BOOK_SEEN") != std::string::npos) {
        return false;
    }
    if (first == "mario" && end != std::string::npos) {
        const std::string second = name.substr(end + 1, name.find(FIELD_SEPARATOR, end + 1) - end - 1);
        return std::find(std::begin(OWN_STATUS), std::end(OWN_STATUS), second) == std::end(OWN_STATUS);
    }
    return first != "party" || name.size() < 3 ||
           name.compare(name.size() - 3, 3, std::string(1, FIELD_SEPARATOR) + "hp") != 0;
}

Fields ReadShared() {
    Fields fields = ReadFields();
    for (auto it = fields.begin(); it != fields.end();) {
        it = IsShared(it->first) ? std::next(it) : fields.erase(it);
    }
    return fields;
}

void Say(Step step, const Bytes& bytes, int to) {
    Writer writer;
    writer.put(step);
    writer.bytes.insert(writer.bytes.end(), bytes.begin(), bytes.end());
    GetRoom().send(MESSAGE_WORLD, writer.bytes, to, true);
}

void TakeChanges(Reader reader) {
    s_ChangedAt = GetTime();
    Fields fields;
    if (!UnpackFields(&reader, &fields)) {
        return;
    }
    Fields current;  // with what this game changed itself and hasn't told yet
    for (auto it = fields.begin(); it != fields.end();) {
        if (!it->first.empty() && it->first[0] == DIFFERENCE_MARK) {
            if (current.empty()) {
                current = ReadShared();
            }
            AddDifference(it->first.substr(1), it->second, &current);
            AddDifference(it->first.substr(1), it->second, &s_Last);
            it = fields.erase(it);
        } else {
            // The Pit's floor is the host's to say (paper_cut/online_room.cpp): after another player's step down it would count twice.
            const bool isOwnFloor = it->first == FLOOR_FIELD && (GetRoom().isHost() || GetHostsFloor() >= 0);
            it = IsShared(it->first) && !isOwnFloor ? std::next(it) : fields.erase(it);
        }
    }
    // Known now, so that it is not told back. What this game changed itself meanwhile still differs, and is told next.
    for (const auto& one : fields) {
        s_Last[one.first] = one.second;
    }
    const auto event = fields.find(EVENT_FIELD);
    if (event != fields.end()) {
        // The story only goes on, never back.
        const std::string name = event->second.c_str();
        fields.erase(event);
        if (pce_HasGswEvent(name.c_str())) {
            pouch::GswEvent().set_v(as::string(name.c_str()));
        }
        s_Last[EVENT_FIELD].assign(pouch::g_PouchData->gswEvent, sizeof(pouch::g_PouchData->gswEvent));
    }
    for (const auto& one : current) {
        if (IsCounted(one.first)) {
            fields.insert(one);
        }
    }
    WriteFields(fields);
}

uint32_t SumUp(Fields fields) {
    SortLists(&fields);
    uint32_t sum = 0x811C9DC5u;
    for (const auto& one : fields) {
        for (const std::string* text : {&one.first, &one.second}) {
            for (const char c : *text) {
                sum = (sum ^ static_cast<uint8_t>(c)) * 0x01000193u;
            }
        }
    }
    return sum;
}

/** The host tells now and then what his story comes to: changes may have crossed, and each side then has the other's. */
void TellSum() {
    const double now = GetTime();
    if (GetRoom().isHost() && s_IsSharing && IsTogether() && now - s_SumAt > SUM_SECONDS && now - s_ChangedAt > QUIET_SECONDS && tools::IsFieldFree()) {
        s_SumAt = now;
        Say(STEP_SUM, Writer().put(SumUp(s_Last)).bytes, EVERYONE);
    }
}

void TakeSum(uint32_t sum) {
    if (!s_IsSharing || !s_Later.empty() || IsInOthersBattle() || IsFileLent() || !tools::IsFieldFree() || GetTime() - s_ChangedAt < QUIET_SECONDS) {
        return;
    }
    Fields own = ReadShared();
    const auto floor = own.find(FLOOR_FIELD);
    if (const s32 hosts = GetHostsFloor(); hosts >= 0 && floor != own.end()) {
        floor->second.assign(reinterpret_cast<const char*>(&hosts), sizeof(hosts));  // (each may be on his own)
    }
    s_DifferCount = sum == SumUp(std::move(own)) ? 0 : s_DifferCount + 1;
    if (s_DifferCount >= 2) {
        s_DifferCount = 0;
        fprintf(stderr, "[online] world: this story isn't the host's any more: it is asked for again\n");
        Say(STEP_DIFFERS, Bytes(), 0);
    }
}

void Compare() {
    const double now = GetTime();
    if (!s_IsSharing || IsInOthersBattle() || IsFileLent() || now < s_CompareAt || pouch::g_PouchData == nullptr || !tools::IsInGame()) {
        return;
    }
    s_CompareAt = now + COMPARE_SECONDS;
    if (!s_Later.empty()) {
        // What came during another player's battle.
        const std::vector<Bytes> later = std::move(s_Later);
        s_Later.clear();
        for (const Bytes& changes : later) {
            TakeChanges(Reader(changes));
        }
    }
    Fields fields = ReadShared(), changes;
    for (const auto& one : fields) {
        const auto before = s_Last.find(one.first);
        if (before == s_Last.end() || before->second != one.second) {
            changes.insert(one);
        }
    }
    MakeDifferences(s_Last, fields, &changes);
    s_Last = std::move(fields);
    if (!changes.empty()) {
        s_ChangedAt = now;
        Say(STEP_CHANGES, PackFields(changes), EVERYONE);
    }
}

void Keep() {
    const math::Vec3& place = tools::GetMario()->m_Position;
    s_Kept.reset(new Kept{
        *pouch::g_PouchData, *pouch::g_Switch, GetMapName(), {place.get_x(), place.get_y(), place.get_z(), 0.0f}});
}

/** Whether tools::Warp finds a way out of this map to lead elsewhere. */
bool HasWayOut() {
    const wld::fld::maplink::Manager* const links = wld::fld::g_Manager->m_MaplinkManager;
    for (u32 i = 0; links != nullptr && i < links->m_Count; i++) {
        if (links->m_Links[i] != nullptr && links->m_Links[i]->nameOrNull() != nullptr) {
            return true;
        }
    }
    return false;
}

enum EndChoice { END_UNASKED, END_ASKED, END_OWN, END_TITLE };
EndChoice s_EndChoice = END_UNASKED;
std::string s_EndNote;  // why the room is over, in Paper Cut's English words

/** What now, as Paper Cut asks it: nothing goes on before the player has chosen. */
void AskWhatNow() {
    s_EndChoice = END_ASKED;
    tools::List list;
    list.text = [] {
        const char* const why = s_EndNote.empty() ? portTr("You left the room.") : portOnlineNoteTr(s_EndNote.c_str(), 0);
        return features::ToWide(why) + u"\n" + features::ToWide(portTr("Your copy of the adventure is kept."));
    };
    list.rows = [] {
        const auto row = [](const char* text, EndChoice choice) {
            return tools::List::Row{features::ToWide(portTr(text)), [choice] {
                                        s_EndChoice = choice;
                                        tools::CloseLists();
                                    }};
        };
        return std::vector<tools::List::Row>{row("Back to your own adventure", END_OWN), row("Title screen", END_TITLE)};
    };
    tools::OpenList(list);
}

/** The own file again, on the map where it was left. */
void Return() {
    if (!tools::IsInGame()) {
        // Back at the title: the file is loaded anew from the disk, where nothing changed.
        s_Kept.reset();
        s_IsReturning = false;
        s_EndChoice = END_UNASKED;
        return;
    }
    if (!tools::IsFieldFree() || !HasWayOut()) {
        return;  // nothing can be saved until it is done
    }
    if (s_EndChoice == END_UNASKED || s_EndChoice == END_ASKED) {
        AskWhatNow();  // (again when the window was closed without a choice)
        return;
    }
    if (s_EndChoice == END_TITLE) {
        KeepWorldCopy(PackFile());
        s_EndChoice = END_OWN;  // (should the way to the title fail)
        shared::GoToTitle();
        return;
    }
    s_EndChoice = END_UNASKED;
    KeepWorldCopy(PackFile());
    // The settings are the player's in both files.
    const pouch::PouchData::SaveConfig config = pouch::g_PouchData->config;
    *pouch::g_PouchData = s_Kept->pouch;
    pouch::g_PouchData->config = config;
    *pouch::g_Switch = s_Kept->flags;
    tools::Warp(s_Kept->map, "", s_Kept->place);
    s_Kept.reset();
    s_IsReturning = false;
    tools::Notify(hud::GetText("ONLINE_WORLD_BACK"));
}

void Stop() {
    s_IsSharing = s_IsOffered = s_HasAsked = false;
    std::fill(s_JoinedIds, s_JoinedIds + MAX_PLAYERS, 0);
    std::fill(s_HeldAsks, s_HeldAsks + MAX_PLAYERS, HeldAsk());
    s_Arrived.clear();
    s_Later.clear();
    s_Last.clear();
    s_IsReturning = s_Kept != nullptr;
    if (s_IsReturning) {
        s_EndNote = GetRoom().getPhase() == Room::PHASE_FAILED ? GetRoom().getNote() : "";
    }
}

/** "the host's file, and go to him" */
void UseFile() {
    const Bytes file = std::move(s_Arrived);
    s_Arrived.clear();
    Keep();
    if (!PlayFile(file)) {
        s_Kept.reset();
        s_Later.clear();
        tools::Notify(hud::GetText("ONLINE_FILE_BROKEN"));
        return;
    }
    s_IsSharing = true;
    BeginWorldCopy(GetRoom().getPlayer(0).name, GetRoom().getCode());
    s_Last = ReadShared();
    for (const Bytes& changes : s_Later) {
        TakeChanges(Reader(changes));
    }
    s_Later.clear();
    tools::Notify(hud::GetText("ONLINE_WORLD_IN"));
}

void AskGuest() {
    tools::List list;
    list.text = [] { return hud::GetText("ONLINE_WORLD_ASK", {GetShownName(0)}); };
    list.rows = [] {
        return std::vector<tools::List::Row>{{hud::GetText("ONLINE_YES"), [] {
                                                  s_HasAsked = true;
                                                  Say(STEP_ASK, Bytes(), 0);
                                                  tools::CloseLists();
                                              }}};
    };
    tools::OpenList(list);
}

/** Whether this game holds the host's adventure at the moment, on a map: not a mode's or a level's Mario, whose file would go over a guest's copy. */
bool CanTell() { return !IsFileLent() && !IsInOthersBattle() && tools::IsInGame() && !tools::IsLoadingMap() && !GetMapName().empty(); }

/** The host: a guest gets the whole file, or all that is shared; as soon as it is there. */
void Answer(Step step, int seat) {
    const uint32_t id = GetRoom().getPlayer(seat).id;
    if (!CanTell()) {
        // (the whole file has everything else in it)
        s_HeldAsks[seat].step = s_HeldAsks[seat].id == id && s_HeldAsks[seat].step == STEP_ASK ? STEP_ASK : step;
        s_HeldAsks[seat].id = id;
        return;
    }
    s_HeldAsks[seat] = HeldAsk();
    if (step == STEP_ASK) {
        s_JoinedIds[seat] = id;
        Say(STEP_FILE, PackFile(), seat);
    } else {
        Say(STEP_CHANGES, PackFields(ReadShared()), seat);
    }
}

void AnswerHeld() {
    for (int seat = 1; seat < MAX_PLAYERS && s_IsSharing && CanTell(); seat++) {
        const HeldAsk held = s_HeldAsks[seat];
        if (held.id == 0) {
            continue;
        }
        if (GetRoom().getPlayer(seat).isHere && GetRoom().getPlayer(seat).id == held.id) {
            Answer(held.step, seat);
        } else {
            s_HeldAsks[seat] = HeldAsk();
        }
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u8 step = reader.get<u8>();
    const bool isHost = GetRoom().isHost();
    if (step == STEP_OFFER && !isHost && message.from == 0) {
        if (s_IsSharing) {
            Say(STEP_STAY, Bytes(), 0);
        }
        s_IsOffered = !s_IsSharing && s_Kept == nullptr;
        s_HasOffer = true;
        s_OfferId = GetRoom().getPlayer(0).id;
    } else if (step == STEP_ASK && isHost && s_IsSharing) {
        Answer(STEP_ASK, message.from);
    } else if (step == STEP_FILE && !isHost && message.from == 0 && s_HasAsked && s_Kept == nullptr) {
        // Never unasked, and never over another one: what is kept then would not be this player's file.
        s_HasAsked = false;
        s_Arrived = reader.rest();
    } else if (step == STEP_CHANGES && (!isHost || (s_JoinedIds[message.from] != 0 &&
                                                     s_JoinedIds[message.from] == GetRoom().getPlayer(message.from).id))) {
        if (s_IsSharing && (IsInOthersBattle() || IsFileLent() || !s_Later.empty())) {
            s_Later.push_back(reader.rest());
        } else if (s_IsSharing) {
            TakeChanges(reader);
        } else if (!s_Arrived.empty()) {
            s_Later.push_back(reader.rest());
        }
    } else if (step == STEP_STAY && isHost && s_IsSharing) {
        s_JoinedIds[message.from] = GetRoom().getPlayer(message.from).id;
        Answer(STEP_STAY, message.from);
    } else if (step == STEP_DIFFERS && isHost && s_IsSharing && s_JoinedIds[message.from] != 0) {
        Answer(STEP_DIFFERS, message.from);
    } else if (step == STEP_SUM && !isHost && message.from == 0) {
        TakeSum(reader.get<uint32_t>());
    } else if (step == STEP_STOP && message.from == 0 && !isHost) {
        s_HasOffer = false;
        Stop();
    }
}

void UpdateHost() {
    // In a room from the list, too: whoever comes in plays the host's adventure, as in Paper Cut.
    const bool isWanted = !s_IsEachOwn;
    if (isWanted && !s_IsSharing && s_Kept == nullptr && tools::IsInGame()) {
        s_IsSharing = true;
        s_Last = ReadShared();
        s_ToldVersion = -1;
        std::fill(s_ToldIds, s_ToldIds + MAX_PLAYERS, 0);
    } else if (s_IsSharing && (!isWanted || !tools::IsInGame())) {
        // Also when the host goes back to the title: the next file is another story.
        Say(STEP_STOP, Bytes(), EVERYONE);
        Stop();
    }
    if (s_IsSharing && s_ToldVersion != GetRoom().getRosterVersion()) {
        s_ToldVersion = GetRoom().getRosterVersion();
        for (int seat = 1; seat < MAX_PLAYERS; seat++) {
            const Player& player = GetRoom().getPlayer(seat);
            if (player.isHere && s_ToldIds[seat] != player.id) {
                s_ToldIds[seat] = player.id;
                Say(STEP_OFFER, Bytes(), seat);
            }
        }
    }
}

/** A guest's copy of the adventure: at each new map, and every few minutes. */
void KeepCopies() {
    const double EVERY_SECONDS = 300.0;
    static std::string s_Map;
    static double s_At = 0.0;
    if (s_Kept == nullptr || !s_IsSharing || !tools::IsFieldFree()) {
        return;
    }
    const std::string map = GetMapName();
    if (map != s_Map || GetTime() - s_At > EVERY_SECONDS) {
        s_Map = map;
        s_At = GetTime();
        KeepWorldCopy(PackFile());
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_WORLD, Take);
        return true;
    }();
    (void)s_IsListening;
    if (IsFileLent()) {
        return;  // a mode has the file put aside and plays with one of its own: the adventure goes on after it
    }
    if (s_IsReturning) {
        Return();
        return;
    }
    if (s_IsSharing && GetRoom().getPhase() == Room::PHASE_CONNECTING) {
        return;  // the room was passed to another player: this game comes in again as a guest
    }
    if (!GetRoom().isInRoom()) {
        if (s_IsSharing || s_Kept != nullptr) {
            Stop();
        }
        s_HostId = 0;
        s_HasOffer = false;
        return;
    }
    if (!tools::IsInGame() && s_Kept != nullptr) {
        Stop();
        return;
    }
    const uint32_t host = GetRoom().getPlayer(0).id;
    if (host != 0 && host != s_HostId) {
        // The room has another host now, who goes on with the story as it is. The old one, if he stays, plays on in it, too; it is
        // his own file. Whoever is a guest in it has his own back once he leaves.
        const bool isLater = s_HostId != 0;
        s_HostId = host;
        s_ToldVersion = -1;
        std::fill(s_ToldIds, s_ToldIds + MAX_PLAYERS, 0);
        std::fill(s_JoinedIds, s_JoinedIds + MAX_PLAYERS, 0);
        // An offer can come in the same frame as the list of players that names this host.
        s_IsOffered = s_IsOffered && s_OfferId == host;
        if (isLater) {
            tools::Notify(hud::GetText(GetRoom().isHost() ? "ONLINE_HOST_YOU" : "ONLINE_HOST_NOW", {GetShownName(0)}));
            fprintf(stderr, "[online] world: another host%s\n", s_IsSharing ? ", the same story" : "");
        }
    }
    if (GetRoom().isHost()) {
        UpdateHost();
        AnswerHeld();
    } else if (tools::IsFieldFree()) {
        if (!s_Arrived.empty() && pouch::g_PouchData->side == pouch::SIDE_KOOPA) {
            // (his levels are games of their own, into the middle of which there is no way back: once he is through)
        } else if (!s_Arrived.empty()) {
            UseFile();
        } else if (s_IsOffered) {
            s_IsOffered = false;
            AskGuest();
        }
    }
    Compare();
    TellSum();
    KeepCopies();
});

}  // namespace

Fields ReadFields() {
    Fields fields;
    FieldArchive archive(&fields, false);
    pouch::g_PouchData->serialize(archive);
    return fields;
}

void WriteFields(Fields fields) {
    FieldArchive archive(&fields, true);
    pouch::PouchData& pouch = *pouch::g_PouchData;
    // A badge is worn at its place of the list. Where the list alone changes, what is worn has to find its new place.
    const std::string BADGES = std::string("mario") + FIELD_SEPARATOR + "have_badge_str" + FIELD_SEPARATOR + "0";
    const std::string WORN = std::string("mario") + FIELD_SEPARATOR + "equip_badge_str" + FIELD_SEPARATOR + "0";
    const bool isMoved = fields.count(BADGES) != 0 && fields.count(WORN) == 0;
    std::vector<std::string> worn;
    for (const std::string& id : pouch.equipBadges) {
        if (isMoved && !id.empty() && id != pouch::ITEM_NULL) {
            worn.push_back(id);
        }
    }
    pouch.serialize(archive);
    for (s32 i = 0; i < pouch::BADGE_COUNT && isMoved; i++) {
        const auto it = std::find(worn.begin(), worn.end(), pouch.haveBadges[i]);
        pouch.equipBadges[i] = it != worn.end() ? pouch.haveBadges[i] : pouch::ITEM_NULL;
        if (it != worn.end()) {
            worn.erase(it);
        }
    }
    // They come from another game: what the game uses as the place in a table has to be one.
    const auto isPartner = [](s32 id) { return id >= 0 && id < pouch::PARTY_COUNT; };
    pouch.followingParty = isPartner(pouch.followingParty) ? pouch.followingParty : 0;
    pouch.followerPartyId = isPartner(pouch.followerPartyId) ? pouch.followerPartyId : 0;
    pouch.exParty = pouch.exParty >= pouch::PARTY_COUNT && pouch.exParty <= LAST_GUEST ? pouch.exParty : 0;
    for (pouch::PouchParty& partner : pouch.party) {
        partner.lv = std::clamp<s16>(partner.lv, 0, pouch::PARTY_LV_MAX);
    }
    // An item that this game doesn't know has neither a name nor a picture: every list of the pouch would end the game.
    const auto keepKnown = [](auto& items) {
        for (std::string& id : items) {
            if (id != pouch::ITEM_NULL && wld::fld::data::GetItemData(id.c_str()) == nullptr) {
                id = pouch::ITEM_NULL;
            }
        }
    };
    keepKnown(pouch.keyItems);
    keepKnown(pouch.haveItems);
    keepKnown(pouch.keepItems);
    keepKnown(pouch.haveBadges);
    keepKnown(pouch.equipBadges);
    pouch.level = std::clamp<s16>(pouch.level, 1, 99);
    pouch.coin = std::max<s16>(pouch.coin, 0);
    pouch.starPoint = std::clamp<s16>(pouch.starPoint, 0, 99);
    pouch.bootsLv = std::clamp<char>(pouch.bootsLv, 0, 3);
    pouch.hammerLv = std::clamp<char>(pouch.hammerLv, 0, 3);
    pouch.audienceCount = isfinite(pouch.audienceCount) ? std::clamp(pouch.audienceCount, 0.0f, 200.0f) : 0.0f;
    pouch.badgeShopWork.badgeSpecialSu = std::clamp(pouch.badgeShopWork.badgeSpecialSu, 0, pouch::BADGE_SHOP_TABLE_COUNT);
    pouch.badgeShopWork.badgeThrowSu = std::clamp(pouch.badgeShopWork.badgeThrowSu, 0, pouch::BADGE_SHOP_TABLE_COUNT);
    // The largest HP and FP follow from the levels and badges.
    pouch::g_PouchData->reviseMarioParam();
    pouch::g_PouchData->revisePartyParam();
}

static bool IsFieldName(const Bytes& name) {
    const size_t LONGEST = 200;
    bool isPartEmpty = true;  // between two separators, or before the first
    for (const uint8_t c : name) {
        const bool isMark = c == static_cast<uint8_t>(DIFFERENCE_MARK) || c == static_cast<uint8_t>(FIELD_SEPARATOR);
        if ((c < 0x20 && !isMark) || c == 0x7f || (c == static_cast<uint8_t>(FIELD_SEPARATOR) && isPartEmpty)) {
            return false;
        }
        isPartEmpty = isMark;
    }
    return !name.empty() && name.size() < LONGEST && !isPartEmpty;
}

Bytes PackFields(const Fields& fields) {
    Writer writer;
    writer.put(static_cast<u32>(fields.size()));
    for (const auto& one : fields) {
        writer.block(Bytes(one.first.begin(), one.first.end())).block(Bytes(one.second.begin(), one.second.end()));
    }
    return writer.bytes;
}

bool UnpackFields(Reader* reader, Fields* fields) {
    const u32 count = reader->get<u32>();
    for (u32 i = 0; i < count && reader->isGood; i++) {
        const Bytes name = reader->block(), value = reader->block();
        // A name with a zero in it would be a switch that the save's writer looks for by the part before the zero, doesn't find, and
        // uses all the same (save/data/archive.h): no file could be written any more. No game like this one sends such a name.
        reader->isGood = reader->isGood && IsFieldName(name);
        if (reader->isGood) {
            (*fields)[std::string(name.begin(), name.end())].assign(value.begin(), value.end());
        }
    }
    return reader->isGood;
}

Bytes PackParty(bool isOwnOnly) {
    Fields fields = ReadFields();
    for (auto it = fields.begin(); it != fields.end();) {
        const std::string first = it->first.substr(0, it->first.find(FIELD_SEPARATOR));
        const bool isWanted = (first == "mario" || first == "party") && !(isOwnOnly && IsShared(it->first));
        it = isWanted ? std::next(it) : fields.erase(it);
    }
    return PackFields(fields);
}

void TakeParty(const Bytes& bytes) {
    Reader reader(bytes);
    Fields fields;
    if (!UnpackFields(&reader, &fields)) {
        return;
    }
    for (auto it = fields.begin(); it != fields.end();) {
        const std::string first = it->first.substr(0, it->first.find(FIELD_SEPARATOR));
        it = first == "mario" || first == "party" ? std::next(it) : fields.erase(it);
    }
    WriteFields(fields);
    // Not a change of this player's, so that it is not told to the others.
    for (const auto& one : fields) {
        if (IsShared(one.first) && !features::IsModeOn() && !(s_IsSharing && IsCounted(one.first))) {
            s_Last[one.first] = one.second;
        }
    }
}

void TellChangesNow() {
    s_CompareAt = 0.0;
    Compare();
}

void RestoreCounts() {
    if (!s_IsSharing) {
        return;
    }
    Fields fields;
    for (const auto& one : s_Last) {
        if (IsCounted(one.first)) {
            fields.insert(one);
        }
    }
    WriteFields(fields);
}

bool IsWorldShared() { return s_IsSharing; }
bool IsFileLent() { return features::IsModeOn() || pce_KeepsFile() || pce_IsBadgePractice(); }
bool IsFileOwn() { return IsFileLent() || !tools::IsInGame() || pce_MaySaveFile(); }
bool CanComeAlong() { return s_HasOffer && GetRoom().isInRoom() && !GetRoom().isHost() && !s_IsSharing && s_Kept == nullptr && s_Arrived.empty(); }
void ComeAlong() {
    if (CanComeAlong()) {
        s_HasAsked = true;
        Say(STEP_ASK, Bytes(), 0);
    }
}
bool IsEachInOwnGame() { return s_IsEachOwn; }
void SetEachInOwnGame(bool isOwn) { s_IsEachOwn = isOwn; }

Bytes PackFile() {
    Writer writer;
    const math::Vec3 place =
        tools::GetMario() != nullptr ? tools::GetMario()->m_Position : math::Vec3(0.0f, 0.0f, 0.0f);
    writer.text(BUILD).text(GetMapName()).put<f32>(place.get_x()).put<f32>(place.get_y()).put<f32>(place.get_z());
    writer.block(PackFields(ReadFields()));
    return writer.bytes;
}

namespace {

bool IsSide(const std::string& side) { return side.size() == 1 && static_cast<u8>(side[0]) <= pouch::SIDE_KOOPA; }

/** Takes PackFile's bytes apart; false: they are not whole, or of a place or a story that this game can't begin with. */
bool ReadPacked(const Bytes& bytes, std::string* map, f32 (&place)[4], Fields* fields) {
    Reader reader(bytes);
    const std::string build = reader.text();
    *map = reader.text();
    for (int i = 0; i < 3; i++) {
        place[i] = reader.get<f32>();
        reader.isGood = reader.isGood && isfinite(place[i]) && fabsf(place[i]) < 100000.0f;
    }
    place[3] = 0.0f;
    const Bytes packed = reader.block();
    Reader inner(packed);
    return reader.isGood && build.compare(0, 7, "encore-") == 0 && UnpackFields(&inner, fields) && pce_HasGswEvent((*fields)[EVENT_FIELD].c_str()) &&
           // Peach's and Bowser's parts of the story have other characters on the field: the file says who comes into the map.
           IsSide((*fields)["player_side"]) && ((*fields)["requested_player_side"] = (*fields)["player_side"], true) && tools::HasMap(*map);
}

}  // namespace

bool SaveFileAs(const Bytes& bytes, int slot) {
    std::string map;
    f32 place[4];
    Fields fields;
    if (slot < 0 || slot > 3 || save::g_Manager == nullptr || pouch::g_PouchData == nullptr || !ReadPacked(bytes, &map, place, &fields)) {
        return false;
    }
    pouch::PouchData* const pouch = pouch::g_PouchData;
    pouch->initGame("GAMESTART", false);
    pouch::g_Switch->clearGlobal();
    pouch::g_Switch->m_Lsw.clear();
    pouch::g_Switch->m_Lswf.clear();
    WriteFields(fields);
    char way[96];
    snprintf(way, sizeof(way), "*%.2f,%.2f,%.2f,%.2f", static_cast<double>(place[0]), static_cast<double>(place[1]), static_cast<double>(place[2]), 90.0);
    pouch->newGame = false;
    pouch->mapName = map;
    pouch->beroName = way;
    save::g_Manager->m_Pouch->save(slot, nullptr);
    return true;
}

bool PlayFile(const Bytes& bytes) {
    std::string map;
    f32 place[4];
    Fields fields;
    if (!ReadPacked(bytes, &map, place, &fields) || pouch::g_PouchData->side == pouch::SIDE_KOOPA || !tools::IsFieldFree() || !HasWayOut()) {
        return false;
    }
    // Flags that the other file does not have must go: what is left of this one would be a mixture.
    pouch::g_Switch->clearGlobal();
    pouch::g_Switch->m_Lsw.clear();
    pouch::g_Switch->m_Lswf.clear();
    WriteFields(fields);
    tools::Warp(map, "", place);
    return true;
}

}  // namespace online
}  // namespace pce

/** Whether the file being played is another player's: nothing may be saved then. */
bool pce_IsGuestFile() { return pce::online::s_Kept != nullptr; }

#include "online/mod_check.h"
#include "room.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>

#include "port/labs.h"
#include "port/online.h"
#include "port/statesync.h"

extern "C" int ssNetFailed(void);  // the line can't go on, for the reason in ssNetNote

namespace pce {
namespace online {
namespace {

// The numbers that this game's messages have among Paper Cut's, which leave them free.
const int LOOSE = 50;      // sent with the next batch, and lost when it is
const int NUMBERED = 100;  // sent until it has arrived

// An envelope is [type][from][to][flags] and the message.
const size_t HEAD = 4;
const uint8_t FLAG_MORE = 1;            // the rest of the message follows
const size_t PART_SIZE = 48 * 1024;     // below what Paper Cut's line takes at once
const size_t MESSAGE_MAX = 4 * 1024 * 1024;

// The room's own messages; the game's begin at 32.
enum ControlType : uint8_t {
    CONTROL_HELLO = 1,
    CONTROL_ROSTER = 2,
    CONTROL_SUCCESSORS = 3,  // who goes on with the room without the host, and the name it is listed under
    CONTROL_LEAVING = 4,
    CONTROL_PASS = 5,  // take the room over now
    CONTROL_AWAY = 6,  // his app is in the background of his phone, or in front again
    CONTROL_MAX = 31,
};

const double AWAY_SECONDS = 600.0;  // so long for one who said that he steps away
const double SEAT_SECONDS = 60.0;  // so long a lost player's place is kept
const double RETURN_SECONDS = 120.0;  // so long the others wait for a host whose room nobody takes over: his game has to start again
const double HOST_SECONDS = 15.0;  // so long the others wait once the relay says that the host is gone,
const double QUIET_SECONDS = 45.0; // or when it says nothing,
const double NEXT_SECONDS = 15.0;  // and each one after the first so much longer
const double GIVE_UP_SECONDS = 180.0;
const double PASS_SECONDS = 20.0;
const double SUCCESSOR_SECONDS = 5.0;

const char HOST_LEFT[] = "The host left the room.";
const char OTHER_VERSION[] = "The other game isn't this version's online play: both need the same version.";
const char NEWER_VERSION[] = "Your friend has a newer Paper Cut Encore: update this one.";
const char OLDER_VERSION[] = "Your friend has an older Paper Cut Encore: they have to update.";

/** The frames that Paper Cut's code counts: 60 in a second, also while this game stands still. */
unsigned GetFrame() { return static_cast<unsigned>(ssNetMs() * 60 / 1000); }

/** The number at the end of a build's name; 0: there is none. */
int GetBuildNumber(const std::string& build) {
    const size_t dash = build.rfind('-');
    return dash != std::string::npos ? atoi(build.c_str() + dash + 1) : 0;
}

bool IsGoingOn() { return portLabOn("succession") != 0; }

}  // namespace

double GetTime() {
    static const std::chrono::steady_clock::time_point s_Start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - s_Start).count();
}

std::string ReadCode(const std::string& text) {
    static const char CODE_CHARS[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";  // none that look alike
    const size_t slash = text.find_last_of('/');
    std::string code;
    for (char c : text.substr(slash == std::string::npos ? 0 : slash + 1)) {
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c;
        if (c == '-' || c == ' ' || c == '\r' || c == '\n' || c == '\t') {
            continue;
        }
        if (c == 0 || strchr(CODE_CHARS, c) == nullptr) {
            return "";
        }
        code += c;
    }
    return code.size() == PORT_ONLINE_CODE_LENGTH ? code.insert(PORT_ONLINE_CODE_LENGTH / 2, "-") : "";
}

std::string CleanName(const std::string& name) {
    std::string clean;
    int count = 0;
    for (size_t i = 0; i < name.size();) {
        const uint8_t c = static_cast<uint8_t>(name[i]);
        const size_t size = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : c >> 3 == 30 ? 4 : 0;
        bool isWhole = size != 0 && i + size <= name.size();
        for (size_t j = 1; isWhole && j < size; j++) {
            isWhole = (name[i + j] & 0xc0) == 0x80;
        }
        if (!isWhole) {
            i++;
            continue;
        }
        // A character written longer than it needs to be could hide a control character.
        static const uint32_t LEAST[] = {0, 0, 0x80, 0x800, 0x10000};
        uint32_t code = size == 1 ? c : c & (0xff >> (size + 1));
        for (size_t j = 1; j < size; j++) {
            code = code << 6 | (name[i + j] & 0x3f);
        }
        const bool isControl = code < 0x20 || (code >= 0x7f && code < 0xa0) || code < LEAST[size] ||
                               (code >= 0xd800 && code < 0xe000) || code > 0x10ffff;
        if (!isControl && strchr("<>{}", c) == nullptr && count < 16 && !(clean.empty() && c == ' ')) {
            clean.append(name, i, size);
            count++;
        }
        i += size;
    }
    while (!clean.empty() && clean.back() == ' ') {
        clean.pop_back();
    }
    return clean;
}

/** The id of a title: anything else is none. */
std::string CleanTitle(const std::string& text) {
    const bool isId = text.size() < SS_NAME && std::all_of(text.begin(), text.end(), [](unsigned char c) {
                          return isalnum(c) != 0 || c == '.' || c == '_' || c == '-';
                      });
    return isId ? text : "";
}

std::string EncodeUrl(const std::string& text) {
    std::string out;
    for (char c : text) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out += c;
        } else {
            char hex[4];
            snprintf(hex, sizeof(hex), "%%%02X", static_cast<uint8_t>(c));
            out += hex;
        }
    }
    return out;
}

std::string DecodeUrl(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 2 < text.size() && isxdigit(static_cast<uint8_t>(text[i + 1])) &&
            isxdigit(static_cast<uint8_t>(text[i + 2]))) {
            out += static_cast<char>(strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string Room::getCode() const { return m_Phase != PHASE_NONE ? ssNetCode() : ""; }

int Room::getPlayerCount() const {
    return static_cast<int>(
        std::count_if(m_Players, m_Players + MAX_PLAYERS, [](const Player& player) { return player.isHere; }));
}

void Room::reset(bool isHost) {
    m_IsHost = isHost;
    m_Seat = isHost ? 0 : -1;
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        m_Players[seat] = Player();
        m_LostAt[seat] = 0.0;
        m_Successors[seat] = 0;
    }
    m_Parts.clear();
    m_PassingTo = 0;
    m_Next = 0;
    m_SuccessorAt = 0.0;
    m_IsToTake = false;
    m_BeganAt = GetTime();
    if (isHost) {
        m_Players[0].isHere = m_Players[0].isConnected = true;
        m_Players[0].name = m_Settings.name;
        m_Players[0].title = m_Settings.title;
        m_Players[0].id = m_Id;
    }
    m_RosterVersion++;
}

void Room::begin(const Settings& settings, const std::string& code, bool isHost, bool isByAddress, int port) {
    leave();
    m_IsByAddress = isByAddress;
    m_Port = port;
    m_Settings = settings;
    m_Settings.name = CleanName(settings.name);
    m_AskedCode = code;
    m_Note.clear();
    m_ReconnectCount = 0;
    if (!ssNetRandom(&m_Id, sizeof(m_Id))) {
        m_Id = static_cast<uint32_t>(ssNetMs());
    }
    reset(isHost);
    m_Phase = PHASE_CONNECTING;
    if (!ssNetBegin(isHost ? 1 : 0, isByAddress ? 0 : 1, code.empty() ? nullptr : code.c_str(), port)) {
        fail(ssNetNote());
    }
}

void Room::host(const Settings& settings, const std::string& code) { begin(settings, code, true); }
void Room::join(const Settings& settings, const std::string& code) { begin(settings, code, false); }
void Room::hostAt(const Settings& settings, int port) { begin(settings, "", true, true, port); }
void Room::joinAt(const Settings& settings, const std::string& address) { begin(settings, address, false, true); }

void Room::retry() {
    if (m_Phase != PHASE_FAILED) {
        return;
    }
    if (ssNetRetry()) {
        m_Phase = PHASE_CONNECTING;  // the same room, its players with it
        m_Note.clear();
        return;
    }
    const Settings settings = m_Settings;
    const std::string code = m_AskedCode;
    begin(settings, code, m_IsHost, m_IsByAddress, m_Port);
}

void Room::leave() {
    if (m_Phase == PHASE_NONE) {
        return;
    }
    if (m_IsHost) {
        int next = 0;
        for (int seat = MAX_PLAYERS - 1; seat > 0; seat--) {
            next = m_Players[seat].isHere && ssNetLinked(seat + 1) ? seat : next;
        }
        next = m_Next > 0 && m_Next < MAX_PLAYERS && m_Players[m_Next].isHere && ssNetLinked(m_Next + 1) ? m_Next : next;
        if (next != 0 && m_Next >= 0 && IsGoingOn() && ssNetHostN() != 0) {
            sendControl(next, CONTROL_PASS, Bytes());
            ssNetHostPass(next + 1);
        } else {
            for (int seat = 1; seat < MAX_PLAYERS; seat++) {
                sendControl(seat, CONTROL_LEAVING, Bytes());
            }
            ssNetHostOver();
        }
    } else {
        sendControl(0, CONTROL_LEAVING, Bytes());
    }
    ssNetStop();  // (what was just said goes out first)
    reset(false);
    m_Phase = PHASE_NONE;
    m_Note.clear();
}

/** The room stays as it is, so that it can be tried again; the player leaves it. */
void Room::fail(const std::string& why) {
    m_Phase = PHASE_FAILED;
    m_Note = why.empty() ? "The relay isn't answering right now: try again later." : why;
    ssLog("the room can't go on: %s", m_Note.c_str());
    if (!m_IsHost) {
        ssNetStop();  // (a host's stays: its room can be asked for again with everybody in it)
    }
    m_RosterVersion++;
}

void Room::setAway(bool isAway) {
    if (m_IsAway == isAway || m_Phase == PHASE_NONE || m_Phase == PHASE_FAILED) {
        m_IsAway = m_IsAway && isAway;
        return;
    }
    m_IsAway = isAway;
    if (!isAway) {
        ssNetBackground(0, 0);  // (connected again at once, if it was long)
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (seat != m_Seat && (m_IsHost ? m_Players[seat].isHere : seat == 0)) {
            sendControl(seat, CONTROL_AWAY, Bytes(1, isAway ? 1 : 0));
        }
    }
    if (isAway) {
#if defined(__APPLE__)
        ssNetBackground(1, 1);  // (iOS takes the sockets of an app that it holds)
#else
        ssNetBackground(1, 0);
#endif
    }
}

void Room::finishFrame() {
    if (m_Phase != PHASE_NONE) {
        ssNetFrameEnd();
    }
}

void Room::update() {
    if (m_Phase == PHASE_NONE || m_Phase == PHASE_FAILED) {
        return;
    }
    ssNetPump(GetFrame());
    if (m_Phase == PHASE_NONE || m_Phase == PHASE_FAILED) {
        return;  // a message ended it
    }
    if (ssNetFailed()) {
        fail(ssNetNote());
        return;
    }
    const double now = GetTime();
    if (m_IsHost) {
        updateHost(now);
    } else {
        updateGuest(now);
    }
}

void Room::updateHost(double now) {
    if (ssNetRoomPassed()) {
        returnAsGuest();  // another game went on with the room while this one was away
        return;
    }
    if (m_PassingTo != 0) {
        if (ssNetHandoffClosed()) {
            returnAsGuest();
            return;
        }
        if (now - m_PassedAt > PASS_SECONDS) {
            ssLog("the room wasn't taken: this game keeps it");
            m_PassingTo = 0;
            ssNetHostPass(0);
            ssNetHandoffHold(0);
        }
    }
    const bool isUp = !ssNetSelfDown();
    if (isUp && m_Phase != PHASE_OPEN && (ssNetCode()[0] != '\0' || (m_IsByAddress && ssNetPort() != 0))) {
        m_Phase = PHASE_OPEN;
    } else if (!isUp && m_Phase == PHASE_OPEN) {
        m_Phase = PHASE_RECONNECTING;
        m_ReconnectCount++;
    }
    bool isChanged = false;
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        Player& player = m_Players[seat];
        if (!player.isHere) {
            continue;
        }
        const bool isLinked = ssNetLinked(seat + 1) != 0;
        player.ping = std::max(ssNetRttMs(seat + 1), 0);
        isChanged = isChanged || isLinked != player.isConnected;
        player.isConnected = isLinked;
        if (isLinked) {
            m_LostAt[seat] = 0.0;
        } else if (m_LostAt[seat] == 0.0) {
            m_LostAt[seat] = now;
        } else if (isUp && now - m_LostAt[seat] > (player.isAway ? AWAY_SECONDS : SEAT_SECONDS)) {
            forget(seat);
            isChanged = true;
        }
    }
    if (isChanged) {
        sendRoster();
    }
    if (now >= m_SuccessorAt && isUp && !m_IsByAddress) {  // (by address the room is where its host is)
        m_SuccessorAt = now + SUCCESSOR_SECONDS;
        uint8_t players[MAX_PLAYERS] = {};
        int count = 0;
        for (int seat = 1; seat < MAX_PLAYERS && IsGoingOn(); seat++) {
            if (m_Players[seat].isConnected) {
                players[count++] = static_cast<uint8_t>(seat + 1);
            }
        }
        ssNetHostSucc(players, count);
        ssNetSuccessor(count != 0, static_cast<int>(HOST_SECONDS) - 1, static_cast<int>(QUIET_SECONDS) - 1);
        Writer writer;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            writer.put<uint8_t>(players[i] != 0 ? players[i] - 1 : 0);
        }
        writer.text(ssNetListName());
        for (int seat = 1; seat < MAX_PLAYERS; seat++) {
            sendControl(seat, CONTROL_SUCCESSORS, writer.bytes);
        }
    }
}

void Room::updateGuest(double now) {
    if (m_IsToTake) {
        takeOver();
        return;
    }
    Player& host = m_Players[0];
    if (ssNetLinked(1)) {
        m_LostAt[0] = 0.0;
        host.ping = std::max(ssNetRttMs(1), 0);
        if (m_Phase == PHASE_RECONNECTING && host.isHere) {
            m_Phase = PHASE_OPEN;
            host.isConnected = true;
            m_RosterVersion++;
        }
        return;
    }
    if (m_Phase == PHASE_CONNECTING) {
        return;  // (the line itself says when it is of no use to wait on)
    }
    if (m_Phase == PHASE_OPEN) {
        m_Phase = PHASE_RECONNECTING;
        m_ReconnectCount++;
        m_LostAt[0] = now;
        host.isConnected = false;
        m_RosterVersion++;
    }
    const double lost = now - m_LostAt[0];
    if (ssNetSelfDown()) {
        if (lost > (m_IsAway ? AWAY_SECONDS : GIVE_UP_SECONDS)) {
            fail("");
        }
        return;  // it says nothing about the host
    }
    int rank = -1, count = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        rank = m_Successors[i] != 0 && m_Successors[i] == m_Seat ? i : rank;
        count += m_Successors[i] != 0 ? 1 : 0;
    }
    const double wait = host.isAway ? AWAY_SECONDS : ssNetHostGoneWord() ? HOST_SECONDS : QUIET_SECONDS;
    if (rank >= 0 && ssNetHostN() != 0 && lost > wait + NEXT_SECONDS * rank) {
        takeOver();
    } else if (lost > (host.isAway ? AWAY_SECONDS : RETURN_SECONDS) + NEXT_SECONDS * count) {
        fail(HOST_LEFT);
    }
}

/** This game goes on with the room: the host's place at the relay, asked for with its own ticket. */
void Room::takeOver() {
    SsNetResume own;
    m_IsToTake = false;
    if (!ssNetResumeInfo(&own) || !own.room || own.hostN == 0) {
        fail(HOST_LEFT);
        return;
    }
    ssLog("this game goes on with the room");
    ssNetStop();
    reset(true);
    m_Phase = PHASE_RECONNECTING;
    ssNetResumeSet(0, own.ticket, 0, nullptr);
    ssNetResumeHost(own.hostN, SS_HOST_TAKE);
    if (!ssNetBegin(1, 1, own.where, 0)) {
        fail(ssNetNote());
    }
}

/** The room is another game's now: this one stays in it as a player. */
void Room::returnAsGuest() {
    SsNetResume own;
    if (!ssNetResumeInfo(&own)) {
        fail(HOST_LEFT);
        return;
    }
    ssLog("another game goes on with the room: this one is a guest in it");
    ssNetStop();
    reset(false);
    m_Phase = PHASE_CONNECTING;
    ssNetResumeSet(0, own.ticket, 0, nullptr);
    ssNetResumeHost(own.hostN, SS_HOST_WAS);
    if (!ssNetBegin(0, 1, own.where, 0)) {
        fail(ssNetNote());
    }
}

void Room::passTo(int seat) {
    if (!m_IsHost || seat <= 0 || seat >= MAX_PLAYERS || !m_Players[seat].isConnected || m_PassingTo != 0 || ssNetHostN() == 0) {
        return;
    }
    ssLog("passing the room to place %d", seat);
    m_PassingTo = seat;
    m_PassedAt = GetTime();
    ssNetHandoffHold(1);  // the other's coming closes this game's connection, which must not be fought over
    ssNetHostPass(seat + 1);
    sendControl(seat, CONTROL_PASS, Bytes());
}

void Room::remove(int seat) {
    if (m_IsHost && seat > 0 && seat < MAX_PLAYERS && m_Players[seat].isHere) {
        ssNetRemove(seat + 1);
        forget(seat);
        sendRoster();
    }
}

void Room::forget(int seat) {
    m_Players[seat] = Player();
    m_LostAt[seat] = 0.0;
    m_Visits[seat]++;
    for (auto it = m_Parts.begin(); it != m_Parts.end();) {
        it = it->first.first == seat ? m_Parts.erase(it) : std::next(it);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------------------------------------------------

void Room::takeSession(int player, bool isFresh) {
    if (player < 1 || player > MAX_PLAYERS || m_Phase == PHASE_NONE) {
        return;
    }
    const int seat = player - 1;
    if (isFresh) {
        // What was half here will not be finished.
        for (auto it = m_Parts.begin(); it != m_Parts.end();) {
            it = !m_IsHost || it->first.first == seat ? m_Parts.erase(it) : std::next(it);
        }
    }
    m_Seat = m_IsHost ? 0 : ssNetMe() > 1 ? ssNetMe() - 1 : m_Seat;
    m_SuccessorAt = 0.0;
    Writer writer;
    writer.text(m_Settings.build).text(m_Settings.name).put(m_Id).text(m_Settings.mods).text(m_Settings.title);
    sendControl(seat, CONTROL_HELLO, writer.bytes);
}

void Room::sendControl(int seat, uint8_t type, const Bytes& bytes) {
    Bytes envelope = {type, static_cast<uint8_t>(std::max(m_Seat, 0)), static_cast<uint8_t>(seat), 0};
    envelope.insert(envelope.end(), bytes.begin(), bytes.end());
    ssNetSendRelTo(seat + 1, NUMBERED, envelope.data(), envelope.size());
}

void Room::send(uint8_t type, const Bytes& bytes, int to, bool isReliable) {
    if (!isInRoom() || m_Seat < 0 || to == m_Seat || bytes.size() > MESSAGE_MAX || (!isReliable && bytes.size() > PART_SIZE)) {
        return;
    }
    size_t at = 0;
    do {
        const size_t size = std::min(bytes.size() - at, PART_SIZE);
        const bool isLast = at + size == bytes.size();
        Bytes envelope = {type, static_cast<uint8_t>(m_Seat), static_cast<uint8_t>(to), isLast ? static_cast<uint8_t>(0) : FLAG_MORE};
        envelope.insert(envelope.end(), bytes.begin() + at, bytes.begin() + at + size);
        // The host is joined with everybody, a guest with the host, who passes on what is for others.
        const int player = !m_IsHost ? 1 : to == EVERYONE ? SS_ALL : to + 1;
        if (isReliable) {
            ssNetSendRelTo(player, NUMBERED, envelope.data(), envelope.size());
        } else {
            ssNetSendTo(player, LOOSE, envelope.data(), envelope.size());
        }
        at += size;
    } while (at < bytes.size());
}

void Room::takeEnvelope(int player, const uint8_t* data, size_t size, bool isReliable) {
    if (player < 1 || player > MAX_PLAYERS || size < HEAD || m_Phase == PHASE_NONE) {
        return;
    }
    const uint8_t type = data[0], to = data[2];
    const int from = m_IsHost ? player - 1 : data[1];
    if (type <= CONTROL_MAX) {
        if (isReliable) {
            takeControl(player - 1, type, Bytes(data + HEAD, data + size));
        }
        return;
    }
    if (from >= MAX_PLAYERS || from == m_Seat || !m_Players[from].isHere || !isInRoom()) {
        return;
    }
    if (m_IsHost) {
        Bytes passed(data, data + size);
        passed[1] = static_cast<uint8_t>(from);  // nobody speaks for another
        for (int other = 1; other < MAX_PLAYERS; other++) {
            if (other != from && (to == EVERYONE || to == other) && m_Players[other].isHere) {
                if (isReliable) {
                    ssNetSendRelTo(other + 1, NUMBERED, passed.data(), passed.size());
                } else {
                    ssNetSendTo(other + 1, LOOSE, passed.data(), passed.size());
                }
            }
        }
    }
    if (to != EVERYONE && to != m_Seat) {
        return;
    }
    Message message = {type, from, Bytes(data + HEAD, data + size)};
    if (isReliable) {
        const std::pair<int, int> key(from, type);
        const auto begun = m_Parts.find(key);
        if (begun != m_Parts.end()) {
            begun->second.insert(begun->second.end(), message.bytes.begin(), message.bytes.end());
            message.bytes.swap(begun->second);
            m_Parts.erase(begun);
        }
        if ((data[3] & FLAG_MORE) != 0) {
            if (message.bytes.size() <= MESSAGE_MAX) {
                m_Parts[key].swap(message.bytes);
            }
            return;
        }
    }
    if (m_Take) {
        m_Take(message);
    }
}

void Room::takeControl(int seat, uint8_t type, const Bytes& bytes) {
    Reader reader(bytes);
    if (type == CONTROL_HELLO) {
        const std::string build = reader.text(), name = CleanName(reader.text());
        const uint32_t id = reader.get<uint32_t>();
        if (!reader.isGood) {
            return;
        }
        // The host leaves both refusals to the guest, who hears them, too.
        if (build != m_Settings.build) {
            const int own = GetBuildNumber(m_Settings.build), theirs = GetBuildNumber(build);
            if (!m_IsHost) {
                fail(own <= 0 || theirs <= 0 ? OTHER_VERSION : theirs > own ? NEWER_VERSION : OLDER_VERSION);
            } else {
                m_TurnedAway = own <= 0 || theirs <= 0 ? OTHER_VERSION : theirs > own ? NEWER_VERSION : OLDER_VERSION;
            }
            return;
        }
        const std::string why = CompareMods(m_Settings.mods, reader.text());
        const std::string title = CleanTitle(reader.text());
        if (!reader.isGood || !why.empty()) {
            if (!m_IsHost) {
                fail(why);
            } else {
                ssLog("place %d has other mods: %s", seat, why.c_str());
                m_TurnedAway = why;
            }
            return;
        }
        Player& player = m_Players[seat];
        if (!player.isHere || player.id != id) {
            m_Visits[seat]++;
        }
        player.isHere = player.isConnected = true;
        player.name = name;
        player.title = title;
        if (player.isAway) {
            player.isAway = false;  // (his word of it may have been lost with the old line)
            ssNetPeerAway(seat + 1, 0);
        }
        player.id = id;
        m_LostAt[seat] = 0.0;
        if (m_IsHost) {
            // Who had to take another place takes it for good; the one he left is free.
            for (int other = 1; other < MAX_PLAYERS; other++) {
                if (other != seat && m_Players[other].isHere && !ssNetLinked(other + 1) && m_Players[other].id == id) {
                    forget(other);
                }
            }
            sendRoster();
        } else {
            m_Phase = PHASE_OPEN;
            m_RosterVersion++;
        }
    } else if (type == CONTROL_ROSTER && !m_IsHost) {
        readRoster(bytes);
    } else if (type == CONTROL_SUCCESSORS && !m_IsHost) {
        for (int& successor : m_Successors) {
            successor = reader.get<uint8_t>();
        }
        const std::string listed = CleanName(reader.text());
        portStateSyncListAs(listed.empty() ? nullptr : listed.c_str());  // should this game be the next host
    } else if (type == CONTROL_PASS && !m_IsHost) {
        m_IsToTake = true;  // (not from here: the line that brought it ends with it)
    } else if (type == CONTROL_AWAY) {
        const bool isAway = reader.get<uint8_t>() != 0;
        if (reader.isGood && m_Players[seat].isHere && m_Players[seat].isAway != isAway) {
            m_Players[seat].isAway = isAway;
            ssNetPeerAway(seat + 1, isAway ? static_cast<int>(AWAY_SECONDS) : 0);
            if (m_IsHost) {
                sendRoster();
            }
            m_RosterVersion++;
        }
    } else if (type == CONTROL_LEAVING) {
        if (m_IsHost) {
            forget(seat);
            sendRoster();
        } else {
            fail(HOST_LEFT);
        }
    }
}

void Room::sendRoster() {
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        if (!m_Players[seat].isHere) {
            continue;
        }
        Writer writer;
        writer.put<uint8_t>(static_cast<uint8_t>(seat));
        for (const Player& player : m_Players) {
            writer.put<uint8_t>((player.isHere ? 1 : 0) | (player.isConnected ? 2 : 0) | (player.isAway ? 4 : 0)).text(player.name).put(player.id).text(player.title);
        }
        sendControl(seat, CONTROL_ROSTER, writer.bytes);
    }
    m_RosterVersion++;
}

void Room::readRoster(const Bytes& bytes) {
    Reader reader(bytes);
    const int seat = reader.get<uint8_t>();
    Player players[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const uint8_t flags = reader.get<uint8_t>();
        players[i].isHere = (flags & 1) != 0;
        players[i].isConnected = (flags & 2) != 0;
        players[i].isAway = (flags & 4) != 0;
        players[i].name = CleanName(reader.text());
        players[i].id = reader.get<uint32_t>();
        players[i].title = CleanTitle(reader.text());
        players[i].ping = players[i].id == m_Players[i].id ? m_Players[i].ping : 0;
    }
    if (!reader.isGood || seat <= 0 || seat >= MAX_PLAYERS) {
        return;
    }
    m_Seat = seat;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (players[i].isHere != m_Players[i].isHere || players[i].id != m_Players[i].id) {
            forget(i);
        }
        m_Players[i] = players[i];
    }
    m_RosterVersion++;
}

}  // namespace online
}  // namespace pce

// The protocol: archipelago.gg's network protocol documentation (docs/network protocol.md in
// ArchipelagoMW/Archipelago).
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <random>
#include <thread>
#include <utility>

#include "pcc/archipelago.h"
#include "pcc/log.h"
#include "system.h"

namespace pcc {
namespace archipelago {

using json::Json;
using json::MakeArray;
using json::MakeBool;
using json::MakeNumber;
using json::MakeObject;
using json::MakeString;

namespace {

const int CLIENT_GOAL = 30;  // Archipelago's ClientStatus

/** A number of the server's; `other` when there is none, or none that fits. */
int64_t ToId(const Json* value, int64_t other = 0) {
    return value != nullptr && value->type == Json::Number && value->n > -9e18 && value->n < 9e18 ? int64_t(value->n)
                                                                                                  : other;
}

int ToInt(const Json* value, int other = 0) {
    const int64_t number = ToId(value, other);
    return number >= INT32_MIN && number <= INT32_MAX ? int(number) : other;
}

/** An array member's items; none when it isn't there. */
const std::vector<Json>& GetItems(const Json& object, const char* key) {
    static const std::vector<Json> NONE;
    const Json* value = object.Get(key);
    return value != nullptr ? value->items : NONE;
}

const std::vector<json::Field>& GetFields(const Json& object, const char* key) {
    static const std::vector<json::Field> NONE;
    const Json* value = object.Get(key);
    return value != nullptr ? value->fields : NONE;
}

std::set<int64_t> GetIds(const Json& object, const char* key) {
    std::set<int64_t> ids;
    for (const Json& id : GetItems(object, key)) {
        ids.insert(ToId(&id));
    }
    return ids;
}

NetworkItem ToItem(const Json& value) {
    NetworkItem item;
    item.item = ToId(value.Get("item"));
    item.location = ToId(value.Get("location"));
    item.player = ToInt(value.Get("player"));
    item.flags = ToInt(value.Get("flags"));
    return item;
}

std::vector<NetworkItem> ToItems(const Json& packet, const char* key) {
    std::vector<NetworkItem> items;
    for (const Json& value : GetItems(packet, key)) {
        items.push_back(ToItem(value));
    }
    return items;
}

template <typename Ids>
Json MakeIds(const Ids& ids) {
    Json list = MakeArray();
    for (const int64_t id : ids) {
        list.items.push_back(MakeNumber(double(id)));
    }
    return list;
}

Json MakeStrings(const std::vector<std::string>& texts) {
    Json list = MakeArray();
    for (const std::string& text : texts) {
        list.items.push_back(MakeString(text));
    }
    return list;
}

std::string MakeUuid() {
    std::random_device random;
    std::string id;
    for (int i = 0; i < 32; i++) {
        id += "0123456789abcdef"[random() & 15];
    }
    return id;
}

std::string Trim(const std::string& text) {
    const char* const SPACE = " \t\r\n";
    const size_t begin = text.find_first_not_of(SPACE);
    return begin == std::string::npos ? std::string() : text.substr(begin, text.find_last_not_of(SPACE) - begin + 1);
}

/** Whether the address is this computer's or in the home network. */
bool IsNear(const std::string& server) {
    std::string host = server.substr(0, server.find('/'));
    if (!host.empty() && host[0] == '[') {
        host = host.substr(1, host.find(']') - 1);
    } else if (host.find(':') == host.rfind(':')) {
        host = host.substr(0, host.find(':'));
    }
    for (char& c : host) {
        c = char(tolower(static_cast<unsigned char>(c)));
    }
    int first = -1, second = -1;
    sscanf(host.c_str(), "%d.%d", &first, &second);
    return host == "localhost" || host == "::1" || first == 127 || first == 10 || (first == 192 && second == 168) ||
           (first == 172 && second >= 16 && second <= 31) ||
           (host.size() > 6 && host.compare(host.size() - 6, 6, ".local") == 0);
}

}  // namespace

// One connection's state, shared with its thread. The game never waits for that thread (one in a name's lookup or a
// connect can take until the system's time limit, tens of seconds): Close marks it stopped, interrupts its socket and
// lets the thread end by itself with this state; the next Open makes a new one, so a thread still finishing never
// touches it.
struct Client::Link {
    mutable std::mutex lock;
    std::deque<Json> inbox;  // packets from the server
    Status status = STATUS_OFF;
    std::string message;
    std::shared_ptr<WebSocket> socket;  // the one in use or being connected
    bool isStopped = false;
    bool isLost = false;        // was connected, and no more: nothing comes after what is in the inbox
    Clock::time_point heard{};  // the server's last word (or the connect)
};

std::vector<std::string> GetUrls(const std::string& typed, bool isSecure) {
    // as pasted: spaces and line ends around it, and the text client's "/connect " before it
    std::string server = Trim(typed);
    if (server == "/connect" || server.rfind("/connect ", 0) == 0) {
        server = Trim(server.substr(8));
    }
    if (server.empty()) {
        return {};
    }
    if (server.find("://") != std::string::npos) {
        return {server};
    }
    // near: a server there (Archipelago's own MultiServer) is ws:// unless it was given certificates, so that one
    // first; a room on the internet (archipelago.gg's) is wss://
    if (!isSecure) {
        return {"ws://" + server};
    }
    if (IsNear(server)) {
        return {"ws://" + server, "wss://" + server};
    }
    return {"wss://" + server, "ws://" + server};
}

Client::Client(Callbacks callbacks) : mCallbacks(std::move(callbacks)), mLink(std::make_shared<Link>()) {}

Client::~Client() { Stop(); }

void Client::Start(const Settings& settings) {
    const Settings copy = settings;  // (it may be a part of this client)
    Stop();
    mSettings = copy;
    mRoom.clear();
    mReported.clear();
    mHasGoal = false;
    Open();
}

void Client::Stop() {
    mWasConnected = false;
    mTries = 0;
    mReconnectAt = {};
    Close();
}

/** A new connection for the settings; keeps what is still to be told to the server. */
void Client::Open() {
    Close();
    mGame = mSettings.game;
    mOtherGame = 0;
    mIsRefused = false;
    mItemsHeld = 0;
    mSlot = 0;
    mTeam = 0;
    mHintPoints = 0;
    mHintCost = 0;
    mSeedName.clear();
    mMissing.clear();
    mChecked.clear();
    mPermissions.clear();
    mPlayers.clear();
    mSlotGames.clear();
    mItemNames.clear();
    mLocationNames.clear();
    if (!HasThreads()) {
        SetStatus(STATUS_FAILED, "connecting to a server isn't in the browser yet");
        return;
    }
    SetStatus(STATUS_CONNECTING, "connecting to " + mSettings.server);
    mStartedAt = Clock::now();
    std::thread(&Client::Run, mLink, mSettings).detach();  // never waited for: see Link
}

void Client::Close() {
    mStartedAt = {};
    mPingAt = {};
    mIsJoinHeld = false;
    std::shared_ptr<WebSocket> socket;
    Status status;
    std::string message;
    {
        std::lock_guard<std::mutex> lock(mLink->lock);
        mLink->isStopped = true;
        socket = mLink->socket;
        status = mLink->status;
        message = mLink->message;
    }
    if (socket != nullptr) {
        // ends a receive in progress, never waiting for the server; the full close is the last user's (the thread's, as
        // it lets go of the link), never the game's
        socket->Interrupt();
    }
    // a new state: the old one stays the thread's until it ends; what shows carries over
    mLink = std::make_shared<Link>();
    if (status == STATUS_CONNECTING || status == STATUS_CONNECTED) {
        status = STATUS_OFF;
        message = "disconnected";
    }
    mLink->status = status;
    mLink->message = std::move(message);
}

void Client::SetStatusOf(Link* link, Status status, const std::string& message) {
    {
        std::lock_guard<std::mutex> lock(link->lock);
        link->status = status;
        link->message = message;
    }
    Log("archipelago: %s", message.c_str());
}

void Client::SetStatus(Status status, const std::string& message) { SetStatusOf(mLink.get(), status, message); }

Status Client::GetStatus() const {
    std::lock_guard<std::mutex> lock(mLink->lock);
    return mLink->status;
}

std::string Client::GetStatusText() const {
    std::lock_guard<std::mutex> lock(mLink->lock);
    return mLink->message;
}

/** The connection's thread: connects (GetUrls' tries in turn), then queues every packet the server sends. Only its own
 *  link: the Client may be gone. */
void Client::Run(std::shared_ptr<Link> link, Settings settings) {
    if (settings.startThread != nullptr) {
        settings.startThread();
    }
    const std::vector<std::string> urls = GetUrls(settings.server, WebSocket::IsSecureSupported(settings.socket));
    if (urls.empty()) {
        SetStatusOf(link.get(), STATUS_FAILED, "no server address");
        return;
    }
    std::string error;
    std::shared_ptr<WebSocket> socket;
    for (const std::string& url : urls) {
        socket = WebSocket::Create(settings.socket);
        {
            std::lock_guard<std::mutex> lock(link->lock);
            if (link->isStopped) {
                return;
            }
            link->socket = socket;
        }
        std::string why;
        const bool isConnected = socket->Connect(url, &why);
        {
            std::lock_guard<std::mutex> lock(link->lock);
            if (link->isStopped) {  // stopped while connecting: nothing to show (a newer state shows)
                return;
            }
            if (isConnected) {
                link->heard = Clock::now();
                break;
            }
            link->socket.reset();
        }
        socket.reset();  // (with the lock free: a close may take a while, and the game asks for the status)
        // (each try's reason: an address without ws:// or wss:// tries both, and the secure one's is usually the one
        // that matters: a server that speaks only wss:// gives ws:// no answer)
        error += (error.empty() ? "" : "; ") + url.substr(0, url.find("://") + 3) + " " + why;
    }
    if (socket == nullptr) {
        SetStatusOf(link.get(), STATUS_FAILED, "can't connect to " + settings.server + ": " + error);
        return;
    }
    std::string text;
    while (socket->Receive(&text)) {
        Json packets;
        std::string why;
        if (!json::Parse(text, &packets, &why) || packets.type != Json::Array) {
            continue;
        }
        std::lock_guard<std::mutex> lock(link->lock);
        if (link->isStopped) {
            return;
        }
        link->heard = Clock::now();
        for (Json& packet : packets.items) {
            link->inbox.push_back(std::move(packet));
        }
    }
    std::lock_guard<std::mutex> lock(link->lock);
    link->isLost = true;
    if (link->status != STATUS_FAILED && !link->isStopped) {
        link->status = STATUS_FAILED;
        link->message = "the server closed the connection";
    }
}

bool Client::Send(const Json& packet) {
    std::shared_ptr<WebSocket> socket;
    {
        std::lock_guard<std::mutex> lock(mLink->lock);
        socket = mLink->socket;
    }
    return socket != nullptr && socket->Send(json::Dump(MakeArray({packet})));
}

/** A connection still not let in after Times::connect (no route, a firewall dropping it, a server that never answers):
 *  closed, and the status says why, never "connecting" for good. Each try's own steps have their limits (the sockets');
 *  this is the whole of it, the slot's "Connected" included. */
void Client::Expire() {
    const std::chrono::milliseconds limit(mSettings.times.connect);
    if (mStartedAt == Clock::time_point{} || mIsJoinHeld || GetStatus() != STATUS_CONNECTING ||
        Clock::now() - mStartedAt < limit) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mLink->lock);
        for (const Json& packet : mLink->inbox) {
            if (packet.GetString("cmd") == "Connected") {
                return;  // (let in just now: handled next)
            }
        }
    }
    Close();
    SetStatus(STATUS_FAILED, "can't connect to " + mSettings.server + ": no answer from the server in " +
                                 std::to_string(limit.count() / 1000) + " s");
}

/** A server that hangs without closing (its machine still answering TCP, a relay or NAT that dropped the link quietly)
 *  sends nothing, and a receive waits on it for good: an Archipelago server sends nothing between events, and no pings.
 *  So, connected: a Get of no keys (answered with an empty Retrieved, nothing changed) once the room has been quiet for
 *  Times::quiet, and a link that hears nothing at all for Times::dead closed and failed. Text packets both ways: the
 * same on every socket. The time counts from when Poll asks: while it isn't called (a slot joined in a launcher and the
 * game still starting, a game that stands still) nobody asks the server anything, and its silence means nothing. */
void Client::KeepAlive() {
    if (GetStatus() != STATUS_CONNECTED) {
        return;
    }
    const std::chrono::milliseconds quiet(mSettings.times.quiet);
    const Clock::time_point now = Clock::now();
    if (now - mAskedAt >= quiet) {
        mAskingSince = now;
    }
    mAskedAt = now;
    Clock::time_point heard;
    {
        std::lock_guard<std::mutex> lock(mLink->lock);
        heard = std::max(mLink->heard, mAskingSince);
    }
    if (now - heard > std::chrono::milliseconds(mSettings.times.dead)) {
        const long long seconds = std::chrono::duration_cast<std::chrono::seconds>(now - heard).count();
        Close();
        SetStatus(STATUS_FAILED, "the server stopped answering (nothing in " + std::to_string(seconds) + " s)");
    } else if (now - heard >= quiet && now - mPingAt >= quiet) {
        mPingAt = now;
        Send(MakeObject({{"cmd", MakeString("Get")}, {"keys", MakeArray()}}));
    }
}

void Client::Reconnect() {
    const std::vector<int>& waits = mSettings.times.reconnect;
    if (!mSettings.reconnects || !mWasConnected || mIsRefused || waits.empty() || GetStatus() != STATUS_FAILED) {
        return;
    }
    const Clock::time_point now = Clock::now();
    if (mReconnectAt == Clock::time_point{}) {
        const int wait = size_t(mTries) < waits.size() ? waits[size_t(mTries)] : waits.back();
        mReconnectAt = now + std::chrono::milliseconds(wait);
        Log("archipelago: %s; connecting again in %d s", GetStatusText().c_str(), wait / 1000);
    } else if (now >= mReconnectAt) {
        mReconnectAt = {};
        mTries++;
        Open();
    }
}

void Client::Poll() {
    Expire();
    KeepAlive();
    const std::shared_ptr<Link> link = mLink;
    std::deque<Json> inbox;
    bool isLost;
    {
        std::lock_guard<std::mutex> lock(link->lock);
        inbox.swap(link->inbox);
        isLost = link->isLost;
    }
    for (const Json& packet : inbox) {
        if (mLink != link) {
            return;  // (a callback stopped the connection, or started another)
        }
        Handle(packet);
    }
    if (mLink != link) {
        return;
    }
    if (isLost && GetStatus() == STATUS_CONNECTED) {  // (let in and dropped between two calls)
        SetStatus(STATUS_FAILED, "the server closed the connection");
    }
    Reconnect();
}

void Client::PollJoin() {
    Expire();
    for (;;) {
        Json packet;
        {
            std::lock_guard<std::mutex> lock(mLink->lock);
            // (a server that refuses and closes at once: its reason is still read)
            if (mLink->inbox.empty() || (mLink->status != STATUS_CONNECTING && !mLink->isLost)) {
                return;
            }
            const std::string name = mLink->inbox.front().GetString("cmd");
            if (name != "RoomInfo" && name != "ConnectionRefused" && name != "DataPackage") {
                // the slot let in: it says so now; Poll hands the slot to the game
                for (const Json& waiting : mLink->inbox) {
                    if (!mIsJoinHeld && !mLink->isLost && waiting.GetString("cmd") == "Connected") {
                        mIsJoinHeld = true;
                        mLink->message = "connected as " + mSettings.slot;
                    }
                }
                return;
            }
            packet = std::move(mLink->inbox.front());
            mLink->inbox.pop_front();
        }
        Handle(packet);
    }
}

void Client::SendConnect() {
    mToldTags = mSettings.tags;
    Send(MakeObject({
        {"cmd", MakeString("Connect")},
        {"password", MakeString(mSettings.password)},
        {"game", MakeString(mGame)},
        {"name", MakeString(mSettings.slot)},
        {"uuid", MakeString(mSettings.uuid.empty() ? MakeUuid() : mSettings.uuid)},
        {"version", MakeObject({{"major", MakeNumber(0)},
                                {"minor", MakeNumber(6)},
                                {"build", MakeNumber(2)},
                                {"class", MakeString("Version")}})},
        {"items_handling", MakeNumber(mSettings.itemsHandling)},
        {"tags", MakeStrings(mSettings.tags)},
        {"slot_data", MakeBool(true)},
    }));
}

void Client::Handle(const Json& packet) {
    const std::string name = packet.GetString("cmd");
    if (name == "RoomInfo") {
        HandleRoomInfo(packet);
    } else if (name == "ConnectionRefused") {
        HandleRefused(packet);
    } else if (name == "Connected") {
        HandleConnected(packet);
    } else if (name == "RoomUpdate") {
        mHintPoints = ToInt(packet.Get("hint_points"), mHintPoints);
        mHintCost = ToInt(packet.Get("hint_cost"), mHintCost);
        for (const int64_t id : GetIds(packet, "checked_locations")) {
            mChecked.insert(id);
            mMissing.erase(id);
        }
    } else if (name == "ReceivedItems") {
        HandleItems(packet);
    } else if (name == "DataPackage") {
        HandleNames(packet);
    } else if (name == "PrintJSON") {
        HandlePrint(packet);
    } else if (name == "LocationInfo") {
        if (mCallbacks.locationInfo) {
            mCallbacks.locationInfo(ToItems(packet, "locations"));
        }
    } else if (name == "Bounced") {
        HandleBounced(packet);
    }
}

void Client::HandleRoomInfo(const Json& packet) {
    mSeedName = packet.GetString("seed_name");
    mHintCost = ToInt(packet.Get("hint_cost"));
    mPermissions.clear();
    for (const json::Field& field : GetFields(packet, "permissions")) {
        mPermissions[field.first] = ToInt(&field.second);
    }
    // the games' names first (a small data package), then the slot
    Send(MakeObject({{"cmd", MakeString("GetDataPackage")}, {"games", MakeArray(GetItems(packet, "games"))}}));
    SendConnect();
}

void Client::HandleRefused(const Json& packet) {
    std::string why;
    for (const Json& error : GetItems(packet, "errors")) {
        why += (why.empty() ? "" : ", ") + error.s;
    }
    if (why.find("InvalidGame") != std::string::npos && mOtherGame < mSettings.otherGames.size()) {
        // the slot plays another game: the next one this client can play, on the same connection
        mGame = mSettings.otherGames[mOtherGame++];
        SendConnect();
        return;
    }
    mIsRefused = true;
    SetStatus(STATUS_FAILED, "the server refused: " + (why.empty() ? std::string("no reason given") : why));
}

void Client::HandleConnected(const Json& packet) {
    mSlot = ToInt(packet.Get("slot"));
    mTeam = ToInt(packet.Get("team"));
    mHintPoints = ToInt(packet.Get("hint_points"));
    mPlayers.clear();
    for (const Json& player : GetItems(packet, "players")) {
        const std::string alias = player.GetString("alias");
        mPlayers[ToInt(player.Get("slot"))] = alias.empty() ? player.GetString("name") : alias;
    }
    mSlotGames.clear();
    for (const json::Field& field : GetFields(packet, "slot_info")) {
        mSlotGames[atoi(field.first.c_str())] = field.second.GetString("game");
    }
    mChecked = GetIds(packet, "checked_locations");
    mMissing = GetIds(packet, "missing_locations");
    // Another room at the same address (a host's next game) with a slot of the same name: what was found in the last one
    // isn't found here, and its goal least of all, which may give away every item of the slot.
    const std::string room =
        std::to_string(mTeam) + "/" + std::to_string(mSlot) + "/" + mGame + "/" + mSeedName;
    if (!mRoom.empty() && room != mRoom) {
        Log("archipelago: another room than before: nothing of the last one's is sent");
        mReported.clear();
        mHasGoal = false;
    }
    mRoom = room;
    mWasConnected = true;
    mTries = 0;
    mReconnectAt = {};
    SetStatus(STATUS_CONNECTED, "connected as " + mSettings.slot);
    if (mToldTags != mSettings.tags) {
        SetTags(std::vector<std::string>(mSettings.tags));  // (changed since the login went out)
    }
    // what was found while not connected, or sent over a link that was already dead
    std::set<int64_t> untold;
    for (const int64_t id : mReported) {
        if (mChecked.count(id) == 0) {
            untold.insert(id);
        }
    }
    SendLocations(untold);
    if (mHasGoal) {
        SendGoal();
    }
    if (mCallbacks.connected) {
        const Json* data = packet.Get("slot_data");
        const std::set<int64_t> checked = mChecked;  // (the callback may start another connection)
        mCallbacks.connected(data != nullptr ? *data : Json(), checked);
    }
}

void Client::HandleItems(const Json& packet) {
    const Json* first = packet.Get("index");
    if (first == nullptr || first->type != Json::Number) {
        return;  // (not a batch: a reset to nothing it isn't)
    }
    // The protocol's rule: a batch starts where the last ended (index 0: every item again). One that starts past it
    // means some were missed; they're asked for again (Sync: the server answers with all of them, from 0), never
    // skipped, or every item after the gap would sit one place off for good.
    const int index = ToInt(first, -1);
    if (index < 0 || index > mItemsHeld) {
        Log("archipelago: items from %d, but %d held: asking for them all again", index, mItemsHeld);
        Send(MakeObject({{"cmd", MakeString("Sync")}}));
        return;
    }
    const std::vector<NetworkItem> items = ToItems(packet, "items");
    mItemsHeld = index + int(items.size());  // (as the callback keeps them: from index on, replaced)
    if (mCallbacks.items) {
        mCallbacks.items(index, items);
    }
}

void Client::HandleNames(const Json& packet) {
    const Json* data = packet.Get("data");
    if (data == nullptr) {
        return;
    }
    for (const json::Field& game : GetFields(*data, "games")) {
        for (const json::Field& item : GetFields(game.second, "item_name_to_id")) {
            mItemNames[game.first][ToId(&item.second)] = item.first;
        }
        for (const json::Field& location : GetFields(game.second, "location_name_to_id")) {
            mLocationNames[game.first][ToId(&location.second)] = location.first;
        }
    }
}

void Client::HandlePrint(const Json& packet) {
    // the parts' text, numbers as names
    std::string line;
    for (const Json& part : GetItems(packet, "data")) {
        const std::string type = part.GetString("type");
        const std::string text = part.GetString("text");
        const int owner = ToInt(part.Get("player"), mSlot);
        if (type == "player_id") {
            line += GetPlayerName(atoi(text.c_str()));
        } else if (type == "item_id") {
            line += GetItemName(atoll(text.c_str()), owner);
        } else if (type == "location_id") {
            line += GetLocationName(atoll(text.c_str()), owner);
        } else {
            line += text;
        }
    }
    const Json* item = packet.Get("item");
    if (packet.GetString("type") == "Hint" && item != nullptr && mCallbacks.hint) {
        const Json* found = packet.Get("found");
        mCallbacks.hint(ToItem(*item), ToInt(packet.Get("receiving")), found != nullptr && found->b, line);
    }
    if (!line.empty() && mCallbacks.print) {
        mCallbacks.print(line);
    }
}

void Client::HandleBounced(const Json& packet) {
    bool isDeath = false;
    for (const Json& tag : GetItems(packet, "tags")) {
        isDeath |= tag.s == "DeathLink";
    }
    const Json* data = packet.Get("data");
    // (ours comes back too)
    if (isDeath && data != nullptr && mCallbacks.deathLink && data->GetString("source") != mSettings.slot) {
        mCallbacks.deathLink(data->GetString("source"), data->GetString("cause"));
    }
}

void Client::SendLocations(const std::set<int64_t>& locations) {
    if (!locations.empty()) {
        Send(MakeObject({{"cmd", MakeString("LocationChecks")}, {"locations", MakeIds(locations)}}));
    }
}

void Client::CheckLocations(const std::vector<int64_t>& locations) {
    mReported.insert(locations.begin(), locations.end());
    if (GetStatus() == STATUS_CONNECTED) {
        SendLocations(std::set<int64_t>(locations.begin(), locations.end()));
    }
}

void Client::SendGoal() {
    mHasGoal = true;
    if (GetStatus() == STATUS_CONNECTED) {
        Send(MakeObject({{"cmd", MakeString("StatusUpdate")}, {"status", MakeNumber(CLIENT_GOAL)}}));
    }
}

void Client::Say(const std::string& text) {
    if (GetStatus() == STATUS_CONNECTED) {
        Send(MakeObject({{"cmd", MakeString("Say")}, {"text", MakeString(text)}}));
    }
}

void Client::Scout(const std::vector<int64_t>& locations) {
    if (!locations.empty() && GetStatus() == STATUS_CONNECTED) {
        Send(MakeObject({{"cmd", MakeString("LocationScouts")},
                         {"locations", MakeIds(locations)},
                         {"create_as_hint", MakeNumber(0)}}));
    }
}

void Client::SendDeathLink(const std::string& cause) {
    if (GetStatus() != STATUS_CONNECTED) {
        return;
    }
    const double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    Send(MakeObject({
        {"cmd", MakeString("Bounce")},
        {"tags", MakeStrings({"DeathLink"})},
        {"data",
         MakeObject({{"time", MakeNumber(now)}, {"source", MakeString(mSettings.slot)}, {"cause", MakeString(cause)}})},
    }));
}

void Client::SetValue(const std::string& key, Json value) {
    if (GetStatus() != STATUS_CONNECTED) {
        return;
    }
    Send(MakeObject({
        {"cmd", MakeString("Set")},
        {"key", MakeString(key)},
        {"default", MakeNumber(0)},
        {"want_reply", MakeBool(false)},
        {"operations", MakeArray({MakeObject({{"operation", MakeString("replace")}, {"value", std::move(value)}})})},
    }));
}

void Client::SetTags(const std::vector<std::string>& tags) {
    mSettings.tags = tags;
    if (GetStatus() == STATUS_CONNECTED) {  // (otherwise "Connect" tells them, or HandleConnected)
        mToldTags = mSettings.tags;
        Send(MakeObject({{"cmd", MakeString("ConnectUpdate")}, {"tags", MakeStrings(tags)}}));
    }
}

std::string Client::GetPlayerName(int slot) const {
    const auto player = mPlayers.find(slot);
    if (player != mPlayers.end()) {
        return player->second;
    }
    // slot 0 is the server itself (starting items, !getitem, a host's sends): the protocol documentation's
    // "Archipelago"
    return slot == 0 ? "Archipelago" : "player " + std::to_string(slot);
}

std::string Client::GetName(const Names& names, const char* kind, int64_t id, int slot) const {
    const auto game = names.find(GetSlotGame(slot));
    if (game != names.end()) {
        const auto name = game->second.find(id);
        if (name != game->second.end()) {
            return name->second;
        }
    }
    return kind + std::to_string(id);
}

std::string Client::GetItemName(int64_t id, int slot) const { return GetName(mItemNames, "item ", id, slot); }

std::string Client::GetLocationName(int64_t id, int slot) const {
    return GetName(mLocationNames, "location ", id, slot);
}

std::string Client::GetSlotGame(int slot) const {
    const auto game = mSlotGames.find(slot);
    return game != mSlotGames.end() ? game->second : std::string();
}

int Client::GetPermission(const std::string& name) const {
    const auto permission = mPermissions.find(name);
    return permission != mPermissions.end() ? permission->second : -1;
}

}  // namespace archipelago
}  // namespace pcc

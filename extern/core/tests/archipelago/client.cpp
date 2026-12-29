// The client against a small multiworld server: two players of two made-up games whose numbers overlap.
#include "pcc/archipelago.h"

#include <utility>

#include "server.h"

using namespace pcc::archipelago;
using pcc::json::Json;

namespace {

bool sIsOwn = true;

const char* const ROOM =
    R"([{"cmd":"RoomInfo","version":{"major":0,"minor":6,"build":4,"class":"Version"},"tags":["AP"],"password":true,
"permissions":{"release":2,"collect":7},"hint_cost":10,"location_check_points":1,"games":["Fruit","Tools"],"seed_name":"S1"}])";

const char* const NAMES =
    R"([{"cmd":"DataPackage","data":{"games":{
"Fruit":{"item_name_to_id":{"Apple":500,"Pear":501},"location_name_to_id":{"Tree":40},"checksum":"a"},
"Tools":{"item_name_to_id":{"Saw":500},"location_name_to_id":{"Shed":40},"checksum":"b"}}}}])";

std::string MakeConnected(const std::string& missing, const std::string& checked) {
    return R"([{"cmd":"Connected","team":0,"slot":1,"players":[{"team":0,"slot":1,"alias":"","name":"Ann"},
{"team":0,"slot":2,"alias":"Bobby","name":"Bob"}],"missing_locations":[)" +
           missing + R"(],"checked_locations":[)" + checked + R"(],
"slot_info":{"1":{"name":"Ann","game":"Fruit","type":1},"2":{"name":"Bob","game":"Tools","type":1}},
"slot_data":{"goal":3},"hint_points":4}])";
}

std::string MakeItems(int index, const std::vector<int>& ids) {
    std::string list;
    for (const int id : ids) {
        list += (list.empty() ? "" : ",") + ("{\"item\":" + std::to_string(id)) +
                ",\"location\":40,\"player\":2,\"flags\":1}";
    }
    return "[{\"cmd\":\"ReceivedItems\",\"index\":" + std::to_string(index) + ",\"items\":[" + list + "]}]";
}

/** The client's next packet; the empty Get of a quiet room is passed over. */
Json ReadPacket(Peer& peer) {
    for (;;) {
        Json packets;
        std::string error;
        if (!pcc::json::Parse(peer.ReadText(), &packets, &error) || packets.items.size() != 1) {
            return Json();
        }
        if (packets.items[0].GetString("cmd") != "Get") {
            return packets.items[0];
        }
    }
}

Json Expect(Peer& peer, const std::string& name) {
    const Json packet = ReadPacket(peer);
    CHECK(packet.GetString("cmd") == name);
    if (packet.GetString("cmd") != name) {
        fprintf(stderr, "  %s, not %s\n", pcc::json::Dump(packet).c_str(), name.c_str());
    }
    return packet;
}

std::string Get(const Json& packet, const char* key) {
    const Json* value = packet.Get(key);
    return value != nullptr ? pcc::json::Dump(*value) : "(none)";
}

/** Lets the slot in; the packets `step` bytes at a time. */
void LetIn(Peer& peer, const std::string& missing = "40,41", const std::string& checked = "42", size_t step = 0) {
    CHECK(peer.Accept(step));
    CHECK(peer.SendText(ROOM, step));
    CHECK(Get(Expect(peer, "GetDataPackage"), "games") == R"(["Fruit","Tools"])");
    Expect(peer, "Connect");
    CHECK(peer.SendText(NAMES, step));
    CHECK(peer.SendText(MakeConnected(missing, checked), step));
}

struct Game {
    std::vector<NetworkItem> items, scouted;
    std::vector<std::string> lines, deaths, hints;
    std::vector<std::set<int64_t>> checked;  // at each "connected"
    std::string data;
    Client client;

    Game() : client(MakeCallbacks()) {}

    Callbacks MakeCallbacks() {
        Callbacks callbacks;
        callbacks.connected = [this](const Json& slotData, const std::set<int64_t>& ids) {
            data = pcc::json::Dump(slotData);
            checked.push_back(ids);
        };
        callbacks.items = [this](int index, const std::vector<NetworkItem>& got) {
            CHECK(size_t(index) <= items.size() || index == 0);
            items.resize(size_t(index));
            items.insert(items.end(), got.begin(), got.end());
        };
        callbacks.print = [this](const std::string& text) { lines.push_back(text); };
        callbacks.deathLink = [this](const std::string& source, const std::string& cause) {
            deaths.push_back(source + ": " + cause);
        };
        callbacks.locationInfo = [this](const std::vector<NetworkItem>& got) { scouted = got; };
        callbacks.hint = [this](const NetworkItem& item, int receiving, bool isFound, const std::string& text) {
            hints.push_back(std::to_string(item.item) + " at " + std::to_string(item.location) + " of " +
                            std::to_string(item.player) + " for " + std::to_string(receiving) +
                            (isFound ? ", found: " : ": ") + text);
        };
        return callbacks;
    }

    bool WaitFor(const std::function<bool()>& isDone) {
        for (int waited = 0; waited < WAIT_MS * 2; waited += 5) {
            client.Poll();
            if (isDone()) {
                return true;
            }
            Sleep(5);
        }
        fprintf(stderr, "  still: %s\n", client.GetStatusText().c_str());
        return false;
    }
    bool WaitFor(Status status) {
        return WaitFor([&] { return client.GetStatus() == status; });
    }
};

Settings MakeSettings(const std::string& server) {
    Settings settings;
    settings.server = server;
    settings.slot = "Ann";
    settings.password = "made up";
    settings.game = "Fruit";
    settings.tags = {"AP"};
    settings.uuid = "0123";
    settings.socket.isOwn = sIsOwn;
    settings.times.reconnect = {50};
    return settings;
}

void TestUrls() {
    using Urls = std::vector<std::string>;
    CHECK((GetUrls("example.org:38281", true) == Urls{"wss://example.org:38281", "ws://example.org:38281"}));
    CHECK((GetUrls("  /connect example.org:38281 \r\n", true) ==
           Urls{"wss://example.org:38281", "ws://example.org:38281"}));
    CHECK((GetUrls("localhost:38281", true) == Urls{"ws://localhost:38281", "wss://localhost:38281"}));
    for (const char* near :
         {"127.0.0.1:1", "192.168.0.1:1", "10.0.0.1", "172.16.0.1:1", "172.31.0.1:1", "[::1]:1", "Room.Local:1"}) {
        CHECK(GetUrls(near, true)[0] == "ws://" + std::string(near));
    }
    CHECK(GetUrls("172.32.0.1:1", true)[0] == "wss://172.32.0.1:1");
    CHECK((GetUrls("wss://example.org:1", true) == Urls{"wss://example.org:1"}));
    CHECK((GetUrls("ws://example.org:1", true) == Urls{"ws://example.org:1"}));
    CHECK((GetUrls("example.org:1", false) == Urls{"ws://example.org:1"}));
    CHECK(GetUrls(" \n", true).empty() && GetUrls("/connect  ", true).empty() && GetUrls("[", true).size() == 2);
}

/** Everything a game hears and says in a connected room. */
void TestRoom(size_t step) {
    Server server({[&](Peer& peer) {
        CHECK(peer.Accept(step));
        CHECK(peer.SendText(ROOM, step));
        Expect(peer, "GetDataPackage");
        const Json connect = Expect(peer, "Connect");
        CHECK(connect.GetString("game") == "Fruit" && connect.GetString("name") == "Ann");
        CHECK(connect.GetString("password") == "made up" && connect.GetString("uuid") == "0123");
        CHECK(Get(connect, "items_handling") == "7" && Get(connect, "tags") == R"(["AP"])" &&
              Get(connect, "slot_data") == "true");
        CHECK(Get(connect, "version") == R"({"major":0,"minor":6,"build":2,"class":"Version"})");
        CHECK(peer.SendText(NAMES, step) && peer.SendText(MakeConnected("40,41", "42"), step));

        // items: in order, a gap asked for again, and what isn't a batch passed over
        CHECK(peer.SendText(MakeItems(0, {500, 501}), step) && peer.SendText(MakeItems(2, {500}), step));
        CHECK(peer.SendText(MakeItems(5, {500})));
        Expect(peer, "Sync");
        CHECK(peer.SendText(MakeItems(0, {500, 501, 500, 501, 501, 500})) && peer.SendText(MakeItems(6, {501})));
        CHECK(peer.SendText(MakeItems(-1, {500})));
        Expect(peer, "Sync");

        // numbers named by their own player's game; our own death doesn't come back to us
        CHECK(peer.SendText(
            R"J([{"cmd":"PrintJSON","type":"ItemSend","data":[{"type":"player_id","text":"1"},{"text":" sent "},
{"type":"item_id","text":"500","player":2},{"text":" to "},{"type":"player_id","text":"2"},{"text":" ("},
{"type":"location_id","text":"40","player":1},{"text":")"}]},
{"cmd":"PrintJSON","type":"Hint","receiving":1,"found":true,"item":{"item":501,"location":40,"player":2,"flags":0},
"data":[{"type":"item_id","text":"501","player":1},{"text":" is at "},{"type":"location_id","text":"40","player":2}]},
{"cmd":"Bounced","tags":["DeathLink"],"data":{"time":1,"source":"Ann","cause":"fell"}},
{"cmd":"Bounced","tags":["DeathLink"],"data":{"time":1,"source":"Bob","cause":"tripped"}},
{"cmd":"Bounced","tags":["Other"],"data":{"source":"Bob"}}])J",
            step));

        // the odd and the malformed
        for (const char* text :
             {"not json", "", "{\"cmd\":\"RoomInfo\"}", "[5,\"text\",null,[]]", "[{\"cmd\":\"New\",\"x\":1}]",
              "[{\"cmd\":\"ReceivedItems\"}]", "[{\"cmd\":\"ReceivedItems\",\"index\":1e30,\"items\":5}]",
              "[{\"cmd\":\"PrintJSON\",\"data\":[{\"type\":\"item_id\",\"text\":\"x\"},7]}]",
              "[{\"cmd\":\"LocationInfo\"},{\"cmd\":\"DataPackage\"},{\"cmd\":\"Bounced\"},{\"cmd\":\"RoomUpdate\"}"
              "]"}) {
            CHECK(peer.SendText(text));
        }
        Expect(peer, "Sync");  // (for the index beyond reason)

        CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[40]");
        CHECK(peer.SendText(R"([{"cmd":"RoomUpdate","checked_locations":[40],"hint_points":9}])"));
        const Json scout = Expect(peer, "LocationScouts");
        CHECK(Get(scout, "locations") == "[40,41]" && Get(scout, "create_as_hint") == "0");
        CHECK(
            peer.SendText(R"([{"cmd":"LocationInfo","locations":[{"item":500,"location":41,"player":2,"flags":4}]}])"));
        CHECK(Expect(peer, "Say").GetString("text") == "hello \"\xC3\xA9\"");
        const Json death = Expect(peer, "Bounce");
        CHECK(Get(death, "tags") == R"(["DeathLink"])" && death.Get("data")->GetString("source") == "Ann" &&
              death.Get("data")->GetString("cause") == "slipped");
        const Json set = Expect(peer, "Set");
        CHECK(set.GetString("key") == "place" &&
              Get(set, "operations") == R"([{"operation":"replace","value":"hill"}])");
        CHECK(Get(Expect(peer, "ConnectUpdate"), "tags") == R"(["AP","DeathLink"])");
        CHECK(Get(Expect(peer, "StatusUpdate"), "status") == "30");
        CHECK(peer.SendText(R"([{"cmd":"PrintJSON","data":[{"text":"done"}]}])"));
        peer.WaitEnd();
    }});
    Game game;
    Client& client = game.client;
    client.Say("not connected: lost");
    client.Start(MakeSettings(server.GetUrl()));
    CHECK(game.WaitFor(STATUS_CONNECTED));
    CHECK(client.GetStatusText() == "connected as Ann" && client.GetGame() == "Fruit" && client.GetSeedName() == "S1");
    CHECK(game.WaitFor([&] { return game.deaths.size() == 1; }));
    CHECK(game.data == R"({"goal":3})" && game.checked.size() == 1 && game.checked[0] == std::set<int64_t>{42});
    CHECK(client.GetSlot() == 1 && client.GetMissing().size() == 2 && client.GetHintPoints() == 4 &&
          client.GetHintCost() == 10);
    CHECK(client.GetPermission("collect") == 7 && client.GetPermission("remaining") == -1);
    CHECK(client.GetItemName(500, 1) == "Apple" && client.GetItemName(500, 2) == "Saw" &&
          client.GetItemName(7, 2) == "item 7");
    CHECK(client.GetLocationName(40, 2) == "Shed" && client.GetLocationName(40, 9) == "location 40");
    CHECK(client.GetPlayerName(1) == "Ann" && client.GetPlayerName(2) == "Bobby" &&
          client.GetPlayerName(0) == "Archipelago" && client.GetPlayerName(9) == "player 9" &&
          client.GetSlotGame(2) == "Tools");
    CHECK(game.items.size() == 7 && game.items[1].item == 501 && game.items[6].item == 501 &&
          game.items[6].player == 2);
    CHECK(game.lines.size() >= 2 && game.lines[0] == "Ann sent Saw to Bobby (Tree)" &&
          game.lines[1] == "Pear is at Shed");
    CHECK(game.hints.size() == 1 && game.hints[0] == "501 at 40 of 2 for 1, found: Pear is at Shed");
    CHECK(game.deaths[0] == "Bob: tripped");
    CHECK(game.WaitFor([&] { return game.lines.size() == 3; }) && game.lines[2] == "item 0");
    client.CheckLocations({40});
    CHECK(game.WaitFor([&] { return client.GetHintPoints() == 9; }));
    CHECK(client.GetMissing() == std::set<int64_t>{41} && client.GetChecked().count(40) == 1);
    client.Scout({40, 41});
    CHECK(game.WaitFor([&] { return game.scouted.size() == 1; }) && game.scouted[0].location == 41 &&
          game.scouted[0].flags == ITEM_TRAP);
    client.Say("hello \"\xC3\xA9\"");
    client.SendDeathLink("slipped");
    client.SetValue("place", pcc::json::MakeString("hill"));
    client.SetTags({"AP", "DeathLink"});
    client.SendGoal();
    CHECK(game.WaitFor([&] { return game.lines.back() == "done"; }));
    CHECK(client.GetStatus() == STATUS_CONNECTED && game.items.size() == 7);
    client.Stop();
    CHECK(client.GetStatus() == STATUS_OFF && client.GetStatusText() == "disconnected");
}

/** A slot not in the room, with its reason, and not tried again; and one that plays the client's other game. */
void TestRefused() {
    {
        Server server({[](Peer& peer) {
            CHECK(peer.Accept() && peer.SendText(ROOM));
            Expect(peer, "GetDataPackage");
            Expect(peer, "Connect");
            CHECK(peer.SendText(R"([{"cmd":"ConnectionRefused","errors":["InvalidSlot","InvalidPassword"]}])"));
        }});
        Game game;
        game.client.Start(MakeSettings(server.GetUrl()));
        CHECK(game.WaitFor([&] { return game.client.IsRefused(); }));
        Sleep(200);  // (cut by now too)
        game.client.Poll();
        CHECK(game.client.GetStatus() == STATUS_FAILED);
        CHECK(game.client.GetStatusText() == "the server refused: InvalidSlot, InvalidPassword");
    }
    Server server({[](Peer& peer) {
        CHECK(peer.Accept() && peer.SendText(ROOM));
        Expect(peer, "GetDataPackage");
        CHECK(Expect(peer, "Connect").GetString("game") == "Fruit");
        CHECK(peer.SendText(R"([{"cmd":"ConnectionRefused","errors":["InvalidGame"]}])"));
        CHECK(Expect(peer, "Connect").GetString("game") == "Tools");
        CHECK(peer.SendText(MakeConnected("", "")));
        peer.WaitEnd();
    }});
    Settings settings = MakeSettings(server.GetUrl());
    settings.otherGames = {"Tools"};
    Game game;
    game.client.Start(settings);
    CHECK(game.WaitFor(STATUS_CONNECTED) && game.client.GetGame() == "Tools" && !game.client.IsRefused());
}

/** Cut again and again: connected anew by itself, every item once, and what the server hadn't heard told again. */
void TestReconnect() {
    std::atomic<bool> isCut{false};
    Server server({
        [&](Peer& peer) {
            LetIn(peer);
            CHECK(peer.SendText(MakeItems(0, {500, 501})));
            CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[40]");  // and dies before it is noted
            peer.Write(Peer::MakeFrame(1, MakeItems(2, {501})).substr(0, 20));
        },
        [](Peer& peer) { peer.ReadRequest(); },     // not up yet
        [](Peer& peer) { CHECK(peer.Accept(3)); },  // up, and down again
        [&](Peer& peer) {
            LetIn(peer);
            CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[40,41]");
            Expect(peer, "StatusUpdate");
            CHECK(peer.SendText(MakeItems(0, {500, 501, 501})));
            while (!isCut) {
                Sleep(5);
            }
        },
        [](Peer& peer) {
            LetIn(peer, "", "40,41,42");  // (all known now: only the goal again)
            Expect(peer, "StatusUpdate");
            CHECK(peer.SendText(MakeItems(0, {500})));
            peer.WaitEnd();
        },
    });
    Game game;
    game.client.Start(MakeSettings(server.GetUrl()));
    CHECK(game.WaitFor([&] { return game.items.size() == 2; }));
    game.client.CheckLocations({40});
    CHECK(game.WaitFor(STATUS_FAILED) && game.client.GetStatusText() == "the server closed the connection");
    game.client.CheckLocations({41});  // while nobody is there
    game.client.SendGoal();
    CHECK(game.WaitFor([&] { return game.items.size() == 3; }) && game.checked.size() == 2);
    isCut = true;
    CHECK(game.WaitFor([&] { return game.items.size() == 1; }) && game.checked.size() == 3);
    CHECK(game.client.GetStatus() == STATUS_CONNECTED);
}

/** Let in and dropped before the game's next frame: not "connected" to nobody. */
void TestDroppedAtOnce() {
    Settings settings;
    Game game;
    {
        Server server({[](Peer& peer) { LetIn(peer); }});
        settings = MakeSettings(server.GetUrl());
        settings.reconnects = false;
        game.client.Start(settings);
        for (int i = 0; i < 400 && game.client.GetStatus() == STATUS_CONNECTING; i++) {
            game.client.PollJoin();
            Sleep(5);
        }
    }
    CHECK(game.client.GetStatus() == STATUS_FAILED && game.checked.empty());
    game.client.Poll();
    CHECK(game.client.GetStatus() == STATUS_FAILED && game.checked.size() == 1);
    Sleep(100);
    game.client.Poll();
    CHECK(game.client.GetStatus() == STATUS_FAILED);  // (reconnects is off)
}

/** A quiet room is asked now and then and stays; one that no longer answers is left, and entered again. */
void TestQuiet() {
    Server server({
        [](Peer& peer) {
            LetIn(peer);
            for (int i = 0; i < 6; i++) {
                CHECK(peer.ReadText() == R"([{"cmd":"Get","keys":[]}])");
                CHECK(peer.SendText(R"([{"cmd":"Retrieved","keys":{}}])"));
            }
            CHECK(peer.SendText(MakeItems(0, {500})));
            peer.WaitEnd();  // and never a word again
        },
        [](Peer& peer) {
            LetIn(peer);
            CHECK(peer.SendText(MakeItems(0, {500, 501})));
            peer.WaitEnd();
        },
    });
    Settings settings = MakeSettings(server.GetUrl());
    settings.times.quiet = 200;
    settings.times.dead = 1000;
    Game game;
    game.client.Start(settings);
    CHECK(game.WaitFor([&] { return game.items.size() == 1; }) && game.checked.size() == 1);
    CHECK(game.WaitFor(STATUS_FAILED));
    CHECK(game.client.GetStatusText() == "the server stopped answering (nothing in 1 s)");
    CHECK(game.WaitFor([&] { return game.items.size() == 2; }) && game.checked.size() == 2);
}

/** The address now has another room with a slot of the same name (a host's next game): nothing of the last one's goes
 *  there, a goal least of all: it may give away every item of the slot. */
void TestOtherRoom() {
    std::string other = ROOM;
    other.replace(other.find("S1"), 2, "S2");
    Server server({
        [](Peer& peer) {
            LetIn(peer);
            CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[40]");
        },
        [&](Peer& peer) {
            CHECK(peer.Accept() && peer.SendText(other));
            Expect(peer, "GetDataPackage");
            Expect(peer, "Connect");
            CHECK(peer.SendText(MakeConnected("40,41,42", "")));
            CHECK(Expect(peer, "Say").GetString("text") == "new here");
            CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[42]");
        },
        [&](Peer& peer) {  // the second room again: its own are told again
            CHECK(peer.Accept() && peer.SendText(other));
            Expect(peer, "GetDataPackage");
            Expect(peer, "Connect");
            CHECK(peer.SendText(MakeConnected("40,41,42", "")));
            CHECK(Get(Expect(peer, "LocationChecks"), "locations") == "[42]");
            CHECK(peer.SendText(R"([{"cmd":"PrintJSON","data":[{"text":"done"}]}])"));
            peer.WaitEnd();
        },
    });
    Game game;
    game.client.Start(MakeSettings(server.GetUrl()));
    CHECK(game.WaitFor(STATUS_CONNECTED));
    game.client.CheckLocations({40});
    CHECK(game.WaitFor(STATUS_FAILED));
    game.client.CheckLocations({41});
    game.client.SendGoal();
    CHECK(game.WaitFor([&] { return game.checked.size() == 2; }) && game.client.GetSeedName() == "S2");
    game.client.Say("new here");
    game.client.CheckLocations({42});
    CHECK(game.WaitFor([&] { return game.lines.size() == 1; }) && game.checked.size() == 3);
}

/** Tags changed after the login went out and before the slot is let in. */
void TestTagsAtLogin() {
    std::atomic<bool> isChanged{false};
    Server server({[&](Peer& peer) {
        CHECK(peer.Accept() && peer.SendText(ROOM));
        Expect(peer, "GetDataPackage");
        CHECK(Get(Expect(peer, "Connect"), "tags") == R"(["AP"])");
        CHECK(peer.SendText(R"([{"cmd":"PrintJSON","data":[{"text":"soon"}]}])"));
        while (!isChanged) {
            Sleep(5);
        }
        CHECK(peer.SendText(MakeConnected("", "")));
        CHECK(Get(Expect(peer, "ConnectUpdate"), "tags") == R"(["AP","DeathLink"])");
    }});
    Game game;
    game.client.Start(MakeSettings(server.GetUrl()));
    CHECK(game.WaitFor([&] { return game.lines.size() == 1; }));
    game.client.SetTags({"AP", "DeathLink"});
    isChanged = true;
    CHECK(game.WaitFor(STATUS_CONNECTED));
    game.client.Say("the end");
    CHECK(game.WaitFor(STATUS_FAILED));
}

/** Joined from a launcher, and the game takes longer to start than a dead server is given: nobody asked the server
 *  anything meanwhile, so its silence says nothing. Then the same with a game that stood still. */
void TestAway() {
    Server server({[](Peer& peer) {
        LetIn(peer);
        while (!peer.ReadText().empty()) {
            peer.SendText(R"([{"cmd":"Retrieved","keys":{}}])");
        }
    }});
    Settings settings = MakeSettings(server.GetUrl());
    settings.times.quiet = 300;
    settings.times.dead = 900;
    settings.reconnects = false;
    Game game;
    game.client.Start(settings);
    for (int i = 0; i < 2000 && game.client.GetStatusText() != "connected as Ann"; i++) {
        game.client.PollJoin();
        Sleep(5);
    }
    for (int away = 0; away < 2; away++) {
        Sleep(1200);
        for (int i = 0; i < 100; i++) {
            game.client.Poll();
            Sleep(5);
        }
        CHECK(game.client.GetStatus() == STATUS_CONNECTED && game.checked.size() == 1);
    }
}

void TestNobody() {
    Game game;
    game.client.Start(MakeSettings("ws://" + FindClosedAddress()));
    CHECK(game.WaitFor(STATUS_FAILED) && game.client.GetStatusText().find("can't connect to ws://127.0.0.1:") == 0);
    Sleep(200);
    game.client.Poll();
    CHECK(game.client.GetStatus() == STATUS_FAILED);  // never let in: not tried again

    game.client.Start(MakeSettings("  "));
    CHECK(game.WaitFor(STATUS_FAILED) && game.client.GetStatusText() == "no server address");

    // it takes the connection and says nothing
    Server server({[](Peer& peer) { peer.ReadRequest(), Sleep(1200); }});
    Settings settings = MakeSettings(server.GetUrl());
    settings.times.connect = 1000;
    game.client.Start(settings);
    CHECK(game.WaitFor(STATUS_FAILED));
    CHECK(game.client.GetStatusText().find("no answer from the server in 1 s") != std::string::npos);
}

/** Typed without ws://, joined from a launcher, stopped and started again, also from a callback. */
void TestJoin() {
    Server server(
        {[](Peer& peer) {
             LetIn(peer);
             CHECK(peer.SendText(MakeItems(0, {500})));
             peer.WaitEnd();
         },
         [](Peer& peer) {
             CHECK(peer.Accept());
             CHECK(peer.SendText(
                 R"([{"cmd":"PrintJSON","data":[{"text":"stop"}]},{"cmd":"PrintJSON","data":[{"text":"late"}]}])"));
             peer.WaitEnd();
         }});
    Game game;
    game.client.Start(MakeSettings(" " + server.GetAddress() + " "));
    for (int i = 0; i < 2000 && game.client.GetStatusText() != "connected as Ann"; i++) {
        game.client.PollJoin();
        Sleep(5);
    }
    CHECK(game.client.GetStatusText() == "connected as Ann" && game.client.GetStatus() == STATUS_CONNECTING);
    CHECK(game.checked.empty() && game.items.empty());
    CHECK(game.WaitFor([&] { return game.items.size() == 1; }) && game.checked.size() == 1);

    int lines = 0;
    Callbacks callbacks;
    Client* self = nullptr;
    callbacks.print = [&](const std::string&) {
        lines++;
        self->Stop();
    };
    Client client(callbacks);
    self = &client;
    game.client.Stop();
    client.Start(MakeSettings(server.GetUrl()));
    for (int i = 0; i < 2000 && client.GetStatus() != STATUS_OFF; i++) {
        client.Poll();
        Sleep(5);
    }
    client.Poll();
    CHECK(client.GetStatus() == STATUS_OFF && lines == 1);
}

}  // namespace

int main() {
    CHECK(pcc::StartSockets());
    TestUrls();
    for (const bool isOwn : {true, false}) {
        sIsOwn = isOwn;
        TestRoom(0);
        TestRoom(1);
        TestRoom(7);
        TestRefused();
        TestReconnect();
        TestDroppedAtOnce();
        TestQuiet();
        TestOtherRoom();
        TestTagsAtLogin();
        TestAway();
        TestNobody();
        TestJoin();
    }
    return Finish();
}

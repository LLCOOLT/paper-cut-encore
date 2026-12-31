#include "room_mode.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "bingo/bingo.h"
#include "coop/coop.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "math/random.h"
#include "mode_battle.h"
#include "mode_kit/kit.h"
#include "online.h"
#include "port/party.h"
#include "port/playmodes.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace online {
namespace {

enum Step : u8 {
    STEP_START = 1,  // the host's has begun: which, and with what
    STEP_HERE,       // a guest's has
    STEP_CANT,       // it won't
    STEP_BINGO,      // the host: everybody on the card of this seed
    STEP_MISSED,     // the host: the battle that a late one was on the way to is over
    STEP_PIT,        // the host: down the Pit from its first floor, in the shared adventure
};

struct Kind {
    const char* id;
    Bytes (*pack)(bool isUnderWay);
    void (*take)(Reader&);
    Bytes (*packFight)();
    void (*takeFight)(Reader&);
    const char* notice;
};
std::vector<Kind>& GetKinds() {
    static auto* kinds = new std::vector<Kind>;
    return *kinds;
}
const Kind* FindKind(const std::string& id) {
    for (const Kind& kind : GetKinds()) {
        if (id == kind.id) {
            return &kind;
        }
    }
    return nullptr;
}

struct Run {
    bool isOn = false, isAsked = false, isHost = false;
    bool isLate = false;  // a guest who came while it was under way
    bool isFightOn = false, wasInFight = false;  // the host's
    bool hasBattle = false;  // a late guest's has been asked for
    std::string id;
    Bytes party;      // the host's values, for a guest
    u32 number = 0;   // of the next battle: the host's draw, then one more each time, in every game alike
    u32 absent = 0;   // a bit for each seat that isn't in it
    u32 known = 0;    // and for each that was told of it
    u32 late = 0;     // and for each on the way into the battle that is on
    uint32_t ids[MAX_PLAYERS] = {};  // who sat there: a game that was started again has its place, but knows nothing
    s8 partner = 0;   // the host's in that battle, for a guest
    int players = 1;
    int master = -1;  // the seat that has the enemies
    double since = 0.0;
};
Run s_Run;
int s_NextMaster = -1;
bool s_IsMissed = false;

/** The host: the bingo card of this room, for whoever comes later. */
struct Card {
    std::string seed;  // "": none
    bool isTeam = false;
    uint32_t told[MAX_PLAYERS] = {};  // the players who have it
};
Card s_Card;

const double BEGIN_SECONDS = 60.0;  // a guest's mode begins once he can walk
const u32 SEED_STEP = 0x9e3779b9u;

u32 GetSeats() {
    u32 seats = 0;
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        seats |= GetRoom().getPlayer(seat).isHere ? 1u << seat : 0;
    }
    return seats;
}

/** Who is beside Mario in the battle that is on (pouch::PARTY_*); 0: nobody, or no battle. The pouch learns of a change only at its end. */
s8 GetFightsPartner() {
    wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const wld::btl::unit::BTLUNIT* const partner = tools::IsInBattle() && work != nullptr ? work->getParty() : nullptr;
    for (s32 id = 1; partner != nullptr && id < pouch::PARTY_COUNT; id++) {
        if (partner->m_Kind == work->getPartyKind(id)) {
            return static_cast<s8>(id);
        }
    }
    return 0;
}

/** Tells the seat, or EVERYONE, to begin the mode of this run. */
void SendStart(int seat, const Bytes& asked, bool isLate) {
    Writer writer;
    // (the number of a battle that is on is the one he counts up to)
    writer.put(STEP_START).text(s_Run.id).put<u32>(s_Run.number - (isLate && s_Run.isFightOn ? 1 : 0)).put<u8>(static_cast<u8>(s_Run.players)).put<u8>(isLate ? 1 : 0).put<s8>(static_cast<s8>(s_Run.master)).put<s8>(GetFightsPartner()).block(PackParty(false));
    writer.bytes.insert(writer.bytes.end(), asked.begin(), asked.end());
    GetRoom().send(MESSAGE_MODE, writer.bytes, seat, true);
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    if (step == STEP_BINGO) {
        const std::string seed = reader.text();
        const bool isTeam = reader.left() != 0 ? reader.get<u8>() != 0 : IsWorldShared();  // (0.1.0 doesn't say it)
        if (message.from == 0 && !GetRoom().isHost() && reader.isGood && !seed.empty()) {
            bingo::StartTogether(seed.c_str(), isTeam);
        }
        return;
    }
    if (step == STEP_PIT) {
        const char* why = nullptr;
        if (message.from == 0 && IsWorldShared() && portPitCoopStartOnline(&why) != 0) {
            tools::Notify(features::ToWide(portTr("The host started the Pit of 100 Trials for everyone.")));
        }
        return;
    }
    if (step == STEP_MISSED) {
        if (message.from == 0 && s_Run.isOn && s_Run.isLate) {
            s_IsMissed = true;
            features::LeaveMode();  // (the host tells him again of what comes next)
        }
        return;
    }
    if (step != STEP_START) {
        if (GetRoom().isHost() && step == STEP_CANT) {
            const u32 bit = 1u << message.from;
            s_Run.absent |= bit;
            // One who gave up a battle on the way is asked again, and one who has no file open yet, once he has; who is busy isn't, or
            // it would never end.
            const bool isAgain = ((s_Run.late & bit) != 0 && reader.get<u8>() != 0) || GetFigureMap(message.from).empty();
            s_Run.known &= isAgain ? ~bit : ~0u;
            s_Run.late &= ~bit;
        }
        return;
    }
    const std::string id = reader.text();
    const u32 number = reader.get<u32>();
    const u8 players = reader.get<u8>();
    const bool isLate = reader.get<u8>() != 0;
    const s8 master = reader.get<s8>();
    const s8 partner = reader.get<s8>();
    const Bytes party = reader.block();
    const Kind* const kind = FindKind(id);
    if (message.from != 0 || GetRoom().isHost() || !reader.isGood || kind == nullptr) {
        return;
    }
    if (features::IsModeOn() || !tools::IsInGame() || tools::IsInBattle()) {
        GetRoom().send(MESSAGE_MODE, Writer().put(STEP_CANT).bytes, 0, true);
        return;
    }
    kind->take(reader);
    s_Run = Run();
    s_Run.isAsked = true;
    s_Run.id = id;
    s_Run.party = party;
    s_Run.number = number;
    s_Run.players = players;
    s_Run.isLate = isLate;
    s_Run.master = master >= 0 && master < MAX_PLAYERS ? master : -1;
    s_Run.partner = partner > 0 && partner < pouch::PARTY_COUNT ? partner : 0;
    s_Run.since = GetTime();
    tools::Notify(features::ToWide(portTr(kind->notice)));
    features::RequestMode(id);
}

/** Who came into the room since is told of the mode, and comes into the battle that is on or the next one. */
void TellNewcomers() {
    const u32 seats = GetSeats() & ~s_Run.known;
    if (seats == 0) {
        return;
    }
    const Bytes asked = FindKind(s_Run.id)->pack(true);
    for (int seat = 1; seat < MAX_PLAYERS && !asked.empty(); seat++) {
        const u32 bit = 1u << seat;
        if ((seats & bit) == 0 || GetFigureMap(seat).empty()) {
            continue;  // (he can't follow from the title: told as soon as he is on a map)
        }
        s_Run.known |= bit;
        s_Run.absent &= ~bit;
        s_Run.late |= s_Run.isFightOn ? bit : 0;
        SendStart(seat, asked, true);
        fprintf(stderr, "[online] player %d comes to %s%s\n", seat + 1, s_Run.id.c_str(), s_Run.isFightOn ? ", while its battle is on" : "");
    }
}

/** Whoever has another player's place, or has started his game again, is new to all of it. */
void ForgetStrangers() {
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        const uint32_t id = GetRoom().getPlayer(seat).id;
        if (s_Run.ids[seat] != id) {
            s_Run.ids[seat] = id;
            s_Run.known &= ~(1u << seat);
            s_Run.late &= ~(1u << seat);
        }
    }
}

void SendCard(int seat) {
    GetRoom().send(MESSAGE_MODE, Writer().put(STEP_BINGO).text(s_Card.seed).put<u8>(s_Card.isTeam ? 1 : 0).bytes, seat, true);
}

/** The host: a late player gets the room's card, as long as it is the one in play. */
void TellCard() {
    if (s_Card.seed.empty()) {
        return;
    }
    if (!GetRoom().isInRoom() || !GetRoom().isHost() || s_Card.seed != portBingoSeed() || (s_Card.isTeam && !IsWorldShared() && IsTogether())) {
        s_Card = Card();
        return;
    }
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        const Player& player = GetRoom().getPlayer(seat);
        if (player.isHere && player.id != s_Card.told[seat] && !GetFigureMap(seat).empty()) {
            s_Card.told[seat] = player.id;
            SendCard(seat);
            fprintf(stderr, "[online] player %d gets the room's bingo card\n", seat + 1);
        }
    }
}

/** The battle is over that these were on the way to. */
void SayMissed() {
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        if ((s_Run.late & (1u << seat)) != 0) {
            GetRoom().send(MESSAGE_MODE, Writer().put(STEP_MISSED).bytes, seat, true);
        }
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (Listen(MESSAGE_MODE, Take), true);
    static_cast<void>(s_IsListening);
    s_Run.known &= GetSeats();  // (whoever takes a seat that was left is new)
    ForgetStrangers();
    TellCard();
    if (s_Run.isOn && !features::IsModeOn()) {
        if (s_Run.isHost) {
            SayMissed();
        } else if (s_Run.isLate) {
            GetRoom().send(MESSAGE_MODE, Writer().put(STEP_CANT).put<u8>(1).bytes, 0, true);
        }
        DropModeBattle();
        s_Run = Run();
    } else if (s_Run.isOn && s_Run.isHost) {
        s_Run.isFightOn = s_Run.isFightOn && (tools::IsInBattle() || !s_Run.wasInFight);
        s_Run.wasInFight = s_Run.isFightOn && tools::IsInBattle();
        s_Run.late &= GetSeats() & ~GetModeBattleSeats();
        TellNewcomers();
    } else if (s_Run.isOn && s_Run.isLate) {
        if (IsModeBattleAbandoned()) {
            s_IsMissed = true;
            features::LeaveMode();  // he never came in: not a fight of his own
        } else if (s_Run.hasBattle && coop::IsInTurn()) {
            s_Run.isLate = false;  // he is in
        }
    } else if (s_Run.isAsked && GetTime() - s_Run.since > BEGIN_SECONDS) {
        s_Run = Run();
        GetRoom().send(MESSAGE_MODE, Writer().put(STEP_CANT).bytes, 0, true);
    }
});

}  // namespace

RoomMode::RoomMode(const char* id, Bytes (*pack)(bool isUnderWay), void (*take)(Reader& reader),
                   Bytes (*packFight)(), void (*takeFight)(Reader& reader), const char* notice) {
    GetKinds().push_back({id, pack, take, packFight, takeFight, notice != nullptr ? notice : "The host starts party modes: you go straight in."});
}

bool IsRoomMode(const char* id) { return FindKind(id) != nullptr && GetRoom().isInRoom(); }

const char* GetRoomModeRefusal() { return GetRoom().isHost() ? nullptr : "The host starts party modes: you go straight in."; }

bool IsRoomModeAsked(const char* id) { return s_Run.isAsked && s_Run.id == id; }

void ForgetRoomModeParty() { s_Run.party.clear(); }

bool IsRoomModeOn() { return s_Run.isOn; }

void SetNextMaster(int seat) { s_NextMaster = seat; }

int GetRoomModePlayers() { return s_Run.isOn ? s_Run.players : 1; }

void StartRoomBingo() {
    const std::string seed = modes::MakeSeed();
    const bool isTeam = IsWorldShared();
    if (GetRoom().isInRoom() && GetRoom().isHost()) {
        s_Card = Card();
        s_Card.seed = seed;
        s_Card.isTeam = isTeam;
        for (int seat = 1; seat < MAX_PLAYERS; seat++) {
            s_Card.told[seat] = GetRoom().getPlayer(seat).isHere ? GetRoom().getPlayer(seat).id : 0;
        }
        if (IsTogether()) {
            SendCard(EVERYONE);
        }
    }
    bingo::StartTogether(seed.c_str(), isTeam);
}

const char* StartRoomPit() {
    const char* why = GetRoomModeRefusal();
    if (why == nullptr && !IsWorldShared()) {
        why = "Not available here.";
    }
    if (why == nullptr && portPitCoopStartOnline(&why) != 0) {
        GetRoom().send(MESSAGE_MODE, Writer().put(STEP_PIT).bytes, EVERYONE, true);
        why = nullptr;
    }
    return why;
}

bool IsRoomModeMissed() { return s_IsMissed; }

void BeginRoomMode(const char* id) {
    s_IsMissed = false;
    if (s_Run.isAsked && s_Run.id == id) {
        s_Run.isAsked = false;
        s_Run.isOn = IsTogether();
        TakeParty(s_Run.party);
        GetRoom().send(MESSAGE_MODE, Writer().put(STEP_HERE).bytes, 0, true);
        return;
    }
    s_Run = Run();
    if (!IsRoomMode(id) || !GetRoom().isHost() || FindKind(id)->pack == nullptr) {
        return;
    }
    s_Run.isOn = s_Run.isHost = true;
    s_Run.id = id;
    s_Run.number = math::g_RandomDevice();
    s_Run.players = GetRoom().getPlayerCount();
    ForgetStrangers();
    s_Run.known = GetSeats();
    s_Run.master = s_NextMaster;
    s_NextMaster = -1;
    SendStart(EVERYONE, FindKind(id)->pack(false), false);
    fprintf(stderr, "[online] the room plays %s, %d players\n", id, s_Run.players);
}

void BeginRoomModeBattle() {
    if (!s_Run.isOn || !GetRoom().isInRoom()) {
        return;
    }
    if (s_Run.isHost) {
        SayMissed();
        s_Run.absent |= s_Run.late | (GetSeats() & ~s_Run.known);
        TellNewcomers();
        s_Run.isFightOn = true;
        s_Run.wasInFight = false;
    } else if (s_Run.isLate) {
        if (!s_Run.party.empty()) {
            TakeParty(s_Run.party);  // as the host is now, after the mode has filled everything up
        }
        if (s_Run.partner != 0) {
            pouch::g_PouchData->followingParty = s_Run.partner;
        }
        s_Run.hasBattle = true;
    }
    ModeBattle battle;
    battle.hasSides = false;
    battle.id = ++s_Run.number;
    battle.seed = battle.id * SEED_STEP;
    battle.absent = s_Run.absent;
    battle.isLate = s_Run.isLate;
    battle.master = s_Run.master;
    battle.pack = FindKind(s_Run.id)->packFight;
    battle.take = FindKind(s_Run.id)->takeFight;
    PrepareModeBattle(battle);
}

}  // namespace online
}  // namespace pce

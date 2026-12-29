// Party modes that Lua mods bring for the players of a room: party.mode{...} names one. The host starts it for everybody. His
// game alone runs it (`frame`) and sends the state to the others when it has changed; each game tells the host about its own
// player (`report`) and draws the mode (`hud`). party.finish ends it with the results on every screen.
//
// Only games whose mod has the very same files take part. What comes from another player is only values, which are looked at
// before Lua gets them, and never code.
#include "lua_party.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../extern/paper_cut/settings/settings_ui.h"
#include "encore/features.h"
#include "framework/package.h"
#include "../../libs/lua/src/lauxlib.h"
#include "../../libs/lua/src/lua.h"
#include "lua_host.h"
#include "mod_list.h"
#include "online/online.h"
#include "paper_cut/comfort_setting.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "shared/shared.h"

namespace pce {
namespace code_mods {
namespace lua_party {
namespace {

using online::Bytes;
using online::Reader;
using online::Writer;

constexpr int PLAYERS = online::MAX_PLAYERS;
constexpr size_t STATE_MAX = 4000, REPORT_MAX = 512;  // bytes in a message
constexpr unsigned STATE_EVERY = 3, REPORT_EVERY = 8, ASK_FRAMES = 90;  // of the game's 30 in a second
constexpr size_t RESULTS_MAX = 8, RESULT_TEXT = 47;
constexpr double CARD_SECONDS = 10.0;

enum Word : uint8_t { WORD_OFFER = 1, WORD_IN, WORD_START, WORD_STATE, WORD_REPORT, WORD_END };

struct Mode {
    lua_State* L;
    std::string mod, id, name, rules;
    int players = 2;
    unsigned reportEvery = REPORT_EVERY;
    int start = LUA_NOREF, frame = LUA_NOREF, report = LUA_NOREF, hud = LUA_NOREF;
};
std::vector<Mode> s_Modes;
const char s_StateKey = 0;  // (its address is where a Lua keeps the state of the mode)

enum Phase { PHASE_NONE, PHASE_ASKING, PHASE_ON };
struct Run {
    Phase phase = PHASE_NONE;
    bool isHost = false;
    uint32_t session = 0;
    lua_State* L = nullptr;
    std::string mod, id, name;
    unsigned joined = 0, asked = 0;  // bit n: player n
    unsigned frames = 0, sentAt = 0, reportedAt = 0;
    double startedAt = 0.0;
    std::string sent, reported;
    std::map<int, std::string> reports;
    bool isFinished = false;
    Bytes results;
} s_Run;

struct Result {
    int player;
    int64_t score;
    std::string text;
};
struct Card {
    std::string title;
    bool isStopped = false;
    std::vector<Result> rows;
    double at = -1000.0;
} s_Card;

paper_cut::Setting s_IsAllowed("lab_lua_party");

int GetMe() { return std::max(online::GetRoom().getSeat(), 0) + 1; }

std::string GetName(int player) { return shared::ToUtf8(online::GetShownName(player - 1)); }

void Notice(const char* english) { shared::ShowNotice(features::ToWide(portTr(english))); }

Mode* FindMode(const std::string& mod, const std::string& id) {
    for (Mode& mode : s_Modes) {
        if (mode.mod == mod && mode.id == id && lua::IsAlive(mode.L)) {
            return &mode;
        }
    }
    return nullptr;
}

Mode* GetRunning() { return s_Run.phase == PHASE_NONE ? nullptr : FindMode(s_Run.mod, s_Run.id); }

void Send(int to, Word word, const Bytes& rest = {}) {
    Writer out;
    out.put(static_cast<uint8_t>(word)).put(s_Run.session);
    out.bytes.insert(out.bytes.end(), rest.begin(), rest.end());
    online::GetRoom().send(online::MESSAGE_LUA_PARTY, out.bytes, to, true);
}

Bytes ToBytes(const std::string& text) { return Bytes(text.begin(), text.end()); }

std::vector<Result> ReadResults(const Bytes& bytes) {
    Reader in(bytes);
    std::vector<Result> rows;
    const size_t count = std::min<size_t>(in.get<uint8_t>(), RESULTS_MAX);
    for (size_t i = 0; i < count; i++) {
        Result row;
        row.player = in.get<uint8_t>();
        row.score = in.get<int64_t>();
        row.text = in.text().substr(0, RESULT_TEXT);
        if (!in.isGood || row.player < 1 || row.player > PLAYERS) {
            break;
        }
        for (char& c : row.text) {
            c = static_cast<unsigned char>(c) < 0x20 || c == 0x7f ? ' ' : c;
        }
        rows.push_back(row);
    }
    return rows;
}

void End(bool isStopped, const Bytes& results) {
    s_Card.title = s_Run.name;
    s_Card.isStopped = isStopped;
    s_Card.rows = isStopped ? std::vector<Result>() : ReadResults(results);
    s_Card.at = online::GetTime();
    fprintf(stderr, "[lua_party] %s %s, %d results\n", s_Run.id.c_str(), isStopped ? "was stopped" : "is over", static_cast<int>(s_Card.rows.size()));
    s_Run = Run();
}

/** The host's, for everybody. */
void EndForAll(bool isStopped) {
    const Bytes results = isStopped ? Bytes{0} : Bytes(s_Run.results);
    Bytes rest = {static_cast<uint8_t>(isStopped)};
    rest.insert(rest.end(), results.begin(), results.end());
    Send(online::EVERYONE, WORD_END, rest);
    End(isStopped, results);
}

// ---------------------------------------------------------------------------------------------------------------------
// The mode's functions
// ---------------------------------------------------------------------------------------------------------------------

void PushState(lua_State* L) {
    if (lua_rawgetp(L, LUA_REGISTRYINDEX, &s_StateKey) != LUA_TTABLE) {
        lua_pop(L, 1);
        lua_newtable(L);
    }
}

/** What a function returned becomes the state, if it is a table. */
void TakeState(lua_State* L) {
    if (lua_istable(L, -1)) {
        lua_pushvalue(L, -1);
        lua_rawsetp(L, LUA_REGISTRYINDEX, &s_StateKey);
    }
}

int PushPlayers(lua_State* L) {
    lua_newtable(L);
    int count = 0;
    for (int player = 1; player <= PLAYERS; player++) {
        if ((s_Run.joined & 1u << player) != 0) {
            lua_pushinteger(L, player);
            lua_rawseti(L, -2, ++count);
        }
    }
    return 1;
}

/** Writes the value on top of the stack; "" when it can't be sent. */
void PackTop(lua_State* L, size_t largest, std::string* out) {
    out->clear();
    if (!lua::PackValue(L, -1, out) || out->size() > largest) {
        out->clear();
        luaL_error(L, "a party mode's state or report can't be sent: only tables, texts, numbers and booleans, and at most %d bytes",
                   static_cast<int>(largest));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The table "party"
// ---------------------------------------------------------------------------------------------------------------------

int AddMode(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_settop(L, 1);
    lua_getfield(L, 1, "id");
    size_t size = 0;
    const char* const id = luaL_checklstring(L, -1, &size);
    luaL_argcheck(L, size >= 1 && size <= 24 && strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789_-") == size, 1, "id: 1 to 24 of a-z, 0-9, _ and -");
    lua_getfield(L, 1, "name");
    const char* const name = luaL_optstring(L, -1, id);
    lua_getfield(L, 1, "rules");
    const char* const rules = luaL_optstring(L, -1, "");
    lua_getfield(L, 1, "players");
    const lua_Integer players = luaL_optinteger(L, -1, 2);
    luaL_argcheck(L, players >= 2 && players <= PLAYERS, 1, "players: 2 to 4");
    lua_getfield(L, 1, "report_every");
    const lua_Integer every = luaL_optinteger(L, -1, REPORT_EVERY * 2);
    luaL_argcheck(L, every >= 6 && every <= 600, 1, "report_every: 6 to 600");
    static const char* const FUNCTIONS[] = {"start", "frame", "report", "hud"};
    for (const char* const function : FUNCTIONS) {
        const int type = lua_getfield(L, 1, function);
        if (type != LUA_TFUNCTION && (type != LUA_TNIL || strcmp(function, "frame") == 0)) {
            return luaL_error(L, "party.mode: %s has to be a function", function);
        }
        lua_pop(L, 1);
    }
    int references[4];
    for (int i = 0; i < 4; i++) {
        references[i] = LUA_NOREF;
        if (lua_getfield(L, 1, FUNCTIONS[i]) == LUA_TFUNCTION) {
            references[i] = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            lua_pop(L, 1);
        }
    }
    // (nothing raises an error from here on, which would leave the texts behind)
    Mode mode;
    mode.L = lua::GetMain(L);
    mode.mod = lua::GetMod(L).id;
    mode.id = id;
    mode.name = std::string(name).substr(0, 40);
    mode.rules = std::string(rules).substr(0, 240);
    mode.players = static_cast<int>(players);
    mode.reportEvery = static_cast<unsigned>(every + 1) / 2;  // (Paper Cut's frames, of which there are 60 in a second)
    mode.start = references[0];
    mode.frame = references[1];
    mode.report = references[2];
    mode.hud = references[3];
    if (Mode* const old = FindMode(mode.mod, mode.id)) {
        for (const int reference : {old->start, old->frame, old->report, old->hud}) {
            luaL_unref(L, LUA_REGISTRYINDEX, reference);
        }
        *old = mode;
    } else {
        s_Modes.push_back(mode);
    }
    lua_settop(L, 0);
    lua_pushboolean(L, true);
    return 1;
}

int Finish(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!s_Run.isHost || s_Run.phase != PHASE_ON || s_Run.L != lua::GetMain(L) || s_Run.isFinished) {
        lua_pushboolean(L, false);
        return 1;
    }
    struct Row {
        uint8_t player, size;
        int64_t score;
        char text[RESULT_TEXT];
    } rows[RESULTS_MAX];
    size_t count = 0;
    const lua_Integer length = static_cast<lua_Integer>(lua_rawlen(L, 1));
    for (lua_Integer i = 1; i <= length && count < RESULTS_MAX; i++) {
        lua_settop(L, 1);
        if (lua_rawgeti(L, 1, i) != LUA_TTABLE) {
            continue;
        }
        lua_getfield(L, 2, "player");
        lua_getfield(L, 2, "score");
        lua_getfield(L, 2, "text");
        const lua_Integer player = lua_isinteger(L, 3) ? lua_tointeger(L, 3) : 0;
        const lua_Number score = lua_isnumber(L, 4) ? lua_tonumber(L, 4) : 0;
        size_t size = 0;
        const char* const text = lua_type(L, 5) == LUA_TSTRING ? lua_tolstring(L, 5, &size) : "";
        if (player < 1 || player > PLAYERS) {
            continue;
        }
        Row& row = rows[count++];
        row.player = static_cast<uint8_t>(player);
        row.score = score == score ? static_cast<int64_t>(std::min<lua_Number>(std::max<lua_Number>(score, -9.0e18), 9.0e18)) : 0;
        row.size = static_cast<uint8_t>(std::min(size, RESULT_TEXT));
        memcpy(row.text, text, row.size);
    }
    lua_settop(L, 1);
    lua_pushboolean(L, true);
    Writer out;
    out.put(static_cast<uint8_t>(count));
    for (size_t i = 0; i < count; i++) {
        out.put(rows[i].player).put(rows[i].score).text(std::string(rows[i].text, rows[i].size));
    }
    s_Run.results = out.bytes;
    s_Run.isFinished = true;
    return 1;
}

double GetSeconds() { return s_Run.phase == PHASE_ON ? online::GetTime() - s_Run.startedAt : 0.0; }

const luaL_Reg PARTY[] = {
    {"mode", AddMode},
    {"finish", Finish},
    {"players", PushPlayers},
    {"me", [](lua_State* L) { lua_pushinteger(L, GetMe()); return 1; }},
    {"host", [](lua_State* L) { lua_pushboolean(L, s_Run.phase != PHASE_NONE ? s_Run.isHost : online::GetRoom().isHost() || !online::GetRoom().isInRoom()); return 1; }},
    {"name", [](lua_State* L) {
        const lua_Integer player = luaL_checkinteger(L, 1);
        luaL_argcheck(L, player >= 1 && player <= PLAYERS, 1, "1 to 4");
        char name[64];
        snprintf(name, sizeof(name), "%s", GetName(static_cast<int>(player)).c_str());
        lua_pushstring(L, name);
        return 1;
    }},
    {"running", [](lua_State* L) {
        if (s_Run.phase == PHASE_ON && s_Run.L == lua::GetMain(L)) {
            lua_pushstring(L, s_Run.id.c_str());
        } else {
            lua_pushnil(L);
        }
        return 1;
    }},
    {"seconds", [](lua_State* L) { lua_pushnumber(L, GetSeconds()); return 1; }},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------------------------------------------------
// The room
// ---------------------------------------------------------------------------------------------------------------------

void Begin(const Mode& mode, bool isHost, uint32_t session) {
    s_Run = Run();
    s_Run.phase = PHASE_ASKING;
    s_Run.isHost = isHost;
    s_Run.session = session;
    s_Run.L = mode.L;
    s_Run.mod = mode.mod;
    s_Run.id = mode.id;
    s_Run.name = mode.name;
}

/** Null: everybody was asked. Otherwise why not. */
const char* Start(const Mode& mode) {
    const online::Room& room = online::GetRoom();
    if (!s_IsAllowed.IsOn()) {
        return "Turn on Party modes from Lua mods first.";
    }
    if (!room.isInRoom() || !room.isHost()) {
        return "Host a room first.";
    }
    if (s_Run.phase != PHASE_NONE) {
        return "Another one is running.";
    }
    unsigned here = 0;
    int count = 0;
    for (int seat = 0; seat < PLAYERS; seat++) {
        if (seat == room.getSeat() || room.getPlayer(seat).isConnected) {
            here |= 1u << (seat + 1);
            count++;
        }
    }
    if (count < mode.players) {
        return "It needs more players in the room.";
    }
    static uint32_t s_Session = static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count());
    Begin(mode, true, ++s_Session);
    s_Run.asked = here;
    s_Run.joined = 1u << GetMe();
    Writer out;
    out.text(mode.mod).text(mode.id).put(static_cast<uint64_t>(lua::GetFilesHash(mode.L)));
    Send(online::EVERYONE, WORD_OFFER, out.bytes);
    fprintf(stderr, "[lua_party] %s: everybody was asked\n", mode.id.c_str());
    return nullptr;
}

void BeginForAll() {
    Mode* const mode = GetRunning();
    int count = 0;
    for (int player = 1; player <= PLAYERS; player++) {
        count += (s_Run.joined >> player) & 1;
    }
    if (mode == nullptr || count < mode->players) {
        fprintf(stderr, "[lua_party] %s: only %d have it\n", s_Run.id.c_str(), count);
        Send(online::EVERYONE, WORD_END, {1, 0});
        Notice("Not enough players have this mode: every player needs the same Lua mods.");
        s_Run = Run();
        return;
    }
    s_Run.phase = PHASE_ON;
    s_Run.startedAt = online::GetTime();
    s_Run.frames = 0;
    Send(online::EVERYONE, WORD_START, {static_cast<uint8_t>(s_Run.joined)});
    fprintf(stderr, "[lua_party] %s: started with %d players\n", s_Run.id.c_str(), count);
    if (!lua::ForgetValue(mode->L, &s_StateKey) || mode->start == LUA_NOREF) {
        return;
    }
    lua::CallReference(mode->L, mode->start, PushPlayers, TakeState);
}

void TakeOffer(Reader& in, uint32_t session) {
    const std::string mod = in.text(), id = in.text();
    const uint64_t hash = in.get<uint64_t>();
    const Mode* const mode = in.isGood ? FindMode(mod, id) : nullptr;
    if (mode == nullptr || !s_IsAllowed.IsOn() || lua::GetFilesHash(mode->L) != hash || s_Run.isHost) {
        fprintf(stderr, "[lua_party] the host asks for a mode that can't be played here (%s)\n",
                mode == nullptr ? "no mod has it" : !s_IsAllowed.IsOn() ? "it is turned off" : "the mod's files differ");
        return;
    }
    if (s_Run.phase != PHASE_NONE) {
        End(true, {});
    }
    Begin(*mode, false, session);
    Send(0, WORD_IN);
}

void Take(const online::Room::Message& message) {
    Reader in(message.bytes);
    const uint8_t word = in.get<uint8_t>();
    const uint32_t session = in.get<uint32_t>();
    const int from = message.from + 1;
    if (!in.isGood || from < 1 || from > PLAYERS) {
        return;
    }
    // A guest answers and reports; everything else is the host's to say.
    const bool isGuestsWord = word == WORD_IN || word == WORD_REPORT;
    if (isGuestsWord != online::GetRoom().isHost() || (!isGuestsWord && from != 1)) {
        return;
    }
    if (word == WORD_OFFER) {
        TakeOffer(in, session);
        return;
    }
    if (s_Run.phase == PHASE_NONE || session != s_Run.session) {
        return;
    }
    const Bytes rest = in.rest();
    const std::string value(rest.begin(), rest.end());
    switch (word) {
    case WORD_IN:
        if (s_Run.phase == PHASE_ASKING && (s_Run.asked & 1u << from) != 0) {
            s_Run.joined |= 1u << from;
        }
        break;
    case WORD_REPORT:
        if (s_Run.phase == PHASE_ON && (s_Run.joined & 1u << from) != 0 && value.size() <= REPORT_MAX && lua::IsSoundValue(value)) {
            s_Run.reports[from] = value;
        }
        break;
    case WORD_START:
        if (s_Run.phase != PHASE_ASKING || rest.empty()) {
            break;
        }
        s_Run.joined = rest[0] & 0x1e;
        if ((s_Run.joined & 1u << GetMe()) == 0) {
            s_Run = Run();
            break;
        }
        s_Run.phase = PHASE_ON;
        s_Run.startedAt = online::GetTime();
        s_Run.frames = 0;
        lua::ForgetValue(s_Run.L, &s_StateKey);
        Notice("The host started a party mode from a Lua mod.");
        break;
    case WORD_STATE:
        if (s_Run.phase == PHASE_ON && value.size() <= STATE_MAX && !value.empty() && value[0] == 'T' && lua::IsSoundValue(value) && GetRunning() != nullptr) {
            lua::KeepValue(s_Run.L, &s_StateKey, value);
        }
        break;
    case WORD_END:
        if (!rest.empty()) {
            End(rest[0] != 0, Bytes(rest.begin() + 1, rest.end()));
        }
        break;
    default:
        break;
    }
}

/** This player's own report, to the host. */
void Report(const Mode& mode) {
    if (mode.report == LUA_NOREF || s_Run.frames % mode.reportEvery != 0) {
        return;
    }
    std::string value;
    if (!lua::CallReference(mode.L, mode.report, [](lua_State*) { return 0; }, [&value](lua_State* L) { PackTop(L, REPORT_MAX, &value); })) {
        return;
    }
    if (s_Run.isHost) {
        s_Run.reports[GetMe()] = value;
    } else if (value != s_Run.reported || s_Run.frames - s_Run.reportedAt >= 60) {
        Send(0, WORD_REPORT, ToBytes(value));
        s_Run.reported = value;
        s_Run.reportedAt = s_Run.frames;
    }
}

void RunHost() {
    const online::Room& room = online::GetRoom();
    for (int player = 1; player <= PLAYERS; player++) {
        if (player != GetMe() && (s_Run.joined & 1u << player) != 0 && !room.getPlayer(player - 1).isHere) {
            s_Run.joined &= ~(1u << player);
            s_Run.reports.erase(player);
        }
    }
    if ((s_Run.joined & ~(1u << GetMe())) == 0) {
        EndForAll(true);
        return;
    }
    const Mode* const mode = GetRunning();
    if (mode == nullptr) {
        return;
    }
    const bool isSent = s_Run.frames - s_Run.sentAt >= STATE_EVERY;
    std::string state;
    const bool isGood = lua::CallReference(
        mode->L, mode->frame,
        [](lua_State* L) {
            luaL_checkstack(L, 8, "a party mode");
            PushState(L);
            lua_newtable(L);
            for (const auto& report : s_Run.reports) {
                lua::PushValue(L, report.second);
                lua_rawseti(L, -2, report.first);
            }
            lua_pushnumber(L, GetSeconds());
            return 3;
        },
        [&state, isSent](lua_State* L) {
            TakeState(L);
            if (isSent) {
                PushState(L);
                PackTop(L, STATE_MAX, &state);
            }
        });
    if (!isGood || s_Run.phase != PHASE_ON) {
        return;
    }
    if (!state.empty() && state != s_Run.sent) {
        Send(online::EVERYONE, WORD_STATE, ToBytes(state));
        s_Run.sent = state;
        s_Run.sentAt = s_Run.frames;
    }
    if (s_Run.isFinished) {
        EndForAll(false);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The page
// ---------------------------------------------------------------------------------------------------------------------

const char LABEL[] = "Mod party modes";
const char NOTE[] = "Party modes that your Lua mods bring for everyone in the room. The host starts one; every player needs the same mod.";

const char* Choose(int id, int dir) {
    if (dir != 0) {
        return nullptr;
    }
    if (s_Run.phase != PHASE_NONE) {
        if (!s_Run.isHost) {
            return "Only the host can stop it.";
        }
        EndForAll(true);
        return nullptr;
    }
    return id >= 0 && static_cast<size_t>(id) < s_Modes.size() && lua::IsAlive(s_Modes[static_cast<size_t>(id)].L)
               ? Start(s_Modes[static_cast<size_t>(id)])
               : nullptr;
}

int GetRows(PortPauseRow* out, int max) {
    int count = 0;
    for (size_t i = 0; i < s_Modes.size() && count < max; i++) {
        const Mode& mode = s_Modes[i];
        if (!lua::IsAlive(mode.L)) {
            continue;
        }
        PortPauseRow row = {};
        snprintf(row.text, sizeof(row.text), "%s", mode.name.c_str());
        row.note = mode.rules.c_str();
        row.valueTr = s_Run.phase != PHASE_NONE && s_Run.id == mode.id && s_Run.mod == mode.mod ? "On" : nullptr;
        row.id = static_cast<int>(i);
        row.flags = PORT_PAUSE_ROW_NOTE_MADE;
        out[count++] = row;
    }
    if (count == 0 && max > 0) {
        PortPauseRow row = {};
        row.label = "None of your mods has one.";
        row.note = NOTE;
        row.id = -1;
        row.flags = PORT_PAUSE_ROW_DIM;
        out[count++] = row;
    }
    return count;
}

void DrawSection(int) {
    static const char* s_Answer = nullptr;
    PortPauseRow rows[32];
    const int count = GetRows(rows, 32);
    for (int i = 0; i < count; i++) {
        if (rows[i].id < 0) {
            portui::hint(rows[i].label);
        } else if (portui::button((std::string(rows[i].text) + "##lua_party" + std::to_string(i)).c_str())) {
            s_Answer = Choose(rows[i].id, 0);
        }
    }
    if (s_Answer != nullptr) {
        portui::hint(s_Answer);
    }
}

[[maybe_unused]] const bool s_IsAdded = [] {
    static const PortPauseForm s_Form = {"Multiplayer", LABEL, GetRows, Choose, PORT_PAUSE_FORM_OWN};
    portSettingsAddSection("Multiplayer", LABEL, NOTE, 0, DrawSection, "lua mods party modes tag coin rush room");
    portPauseSetForm(LABEL, &s_Form);
    online::Listen(online::MESSAGE_LUA_PARTY, Take);
    return true;
}();

}  // namespace

void Open(lua_State* L) {
    // The address may be that of a Lua that is gone, whose modes went with it.
    s_Modes.erase(std::remove_if(s_Modes.begin(), s_Modes.end(), [L](const Mode& mode) { return mode.L == L || !lua::IsAlive(mode.L); }), s_Modes.end());
    lua_newtable(L);
    luaL_setfuncs(L, PARTY, 0);
    lua_setglobal(L, "party");
}

void Update() {
    // For the tests: PCE_LUA_PARTY=ID starts it as soon as it can be.
    if (const char* const wanted = getenv("PCE_LUA_PARTY")) {
        static bool s_IsDone = false;
        for (size_t i = 0; !s_IsDone && i < s_Modes.size(); i++) {
            s_IsDone = s_Modes[i].id == wanted && lua::IsAlive(s_Modes[i].L) && Start(s_Modes[i]) == nullptr;
        }
    }
    if (s_Run.phase == PHASE_NONE) {
        return;
    }
    if (!online::GetRoom().isInRoom() || online::GetRoom().isHost() != s_Run.isHost) {
        End(true, {});
        return;
    }
    const Mode* const mode = GetRunning();
    if (mode == nullptr || mode->L != s_Run.L) {
        s_Run.isHost ? EndForAll(true) : End(true, {});
        return;
    }
    s_Run.frames++;
    if (s_Run.phase == PHASE_ASKING) {
        // A guest who hears nothing more was left out.
        if (s_Run.isHost && ((s_Run.joined & s_Run.asked) == s_Run.asked || s_Run.frames >= ASK_FRAMES)) {
            BeginForAll();
        } else if (!s_Run.isHost && s_Run.frames >= 4 * ASK_FRAMES) {
            s_Run = Run();
        }
        return;
    }
    Report(*mode);
    if (s_Run.isHost && s_Run.phase == PHASE_ON) {
        RunHost();
    }
}

void Draw() {
    if (s_Run.phase == PHASE_ON) {
        const Mode* const mode = GetRunning();
        if (mode != nullptr && mode->hud != LUA_NOREF) {
            lua::CallReference(
                mode->L, mode->hud,
                [](lua_State* L) {
                    PushState(L);
                    lua_pushinteger(L, GetMe());
                    return 2;
                },
                [](lua_State*) {});
        }
    }
    if (online::GetTime() - s_Card.at > CARD_SECONDS) {
        return;
    }
    const float left = 170.0f, top = 110.0f;
    lua::Draw({false, left, top, 300.0f, 62.0f + 22.0f * static_cast<float>(s_Card.rows.size()), 0.0f, 0x101828e0, false, ""});
    lua::Draw({true, left + 12.0f, top + 8.0f, 0.0f, 0.0f, 18.0f, 0xffe080ff, true, s_Card.title});
    lua::Draw({true, left + 12.0f, top + 32.0f, 0.0f, 0.0f, 14.0f, 0xffffffff, true, portTr(s_Card.isStopped ? "Stopped: no results." : "Results")});
    for (size_t i = 0; i < s_Card.rows.size(); i++) {
        const Result& row = s_Card.rows[i];
        const float y = top + 56.0f + 22.0f * static_cast<float>(i);
        lua::Draw({true, left + 16.0f, y, 0.0f, 0.0f, 15.0f, 0xffffffff, true, std::to_string(i + 1) + ". " + GetName(row.player)});
        lua::Draw({true, left + 170.0f, y, 0.0f, 0.0f, 15.0f, 0xa0e0ffff, true, std::to_string(row.score) + (row.text.empty() ? "" : "  " + row.text)});
    }
}

}  // namespace lua_party
}  // namespace code_mods
}  // namespace pce

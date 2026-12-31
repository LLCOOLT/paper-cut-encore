#pragma once
// Online play. Up to four games meet in a room on Paper Cut's relay and see each other in the same map.
//
//   net/            the room (net/room.h explains it) and what the relay offers outside of rooms
//   session.cpp     the one room this game may be in, its name, who came and went
//   figures.cpp     the other players' characters and their names, in the same map
//   controls.cpp    the two buttons the game leaves free: the clicks of the sticks
//   pings.cpp       paper arrows that every player sees
//   status.cpp      the connection's icon
//   notes.cpp       notes on the ground that anybody may leave
//   echoes.cpp      silhouettes of players who passed by
//   goal.cpp        the counts of what the player does
//   spectate.cpp    the values of another player's battle
//   relay_play.cpp  one save file that friends pass on, a chapter each
//   world.cpp       the shared adventure
//   battle.cpp      battles of that adventure, fought together
//   room_mode.cpp   the raid and the boss rush of a room
//
// Every player plays their own game; what one game tells the others are the messages below, and a game that hears nothing
// plays as if it were alone. Nothing touches the network until the player opens a room or switches on something that says
// so: every option that does is off at first.
//
// The rooms, notes and echoes are this version's own. The maps of the two versions are not built to the same measure, so a
// note or a player of one would float or stand in a wall of the other. Only the weekend goal is common, which is a count.

#include <string>
#include <vector>

#include "hud/hud.h"
#include "math/vector.h"
#include "net/room.h"
#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

namespace wld {
namespace fld {
namespace npc {
class Npc;
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace online {

/** The game's messages in a room (Room::send). Only add; a change of one needs a new BUILD. */
enum MessageType : uint8_t {
    MESSAGE_FIGURE = 32,  // where a player is and how he looks, several times a second
    MESSAGE_PING = 33,    // a place he points at
    MESSAGE_WORLD = 37,
    MESSAGE_FILE = 38,  // a save file handed on
    MESSAGE_BATTLE = 39,
    MESSAGE_SPECTATE = 40,  // opt-in live battle spectator snapshot
    MESSAGE_MAIL = 41,  // the address of a player's letters, for friends
    // One list for every feature: two with the same number would read each other's messages.
    MESSAGE_ROOM = 42,    // enemies, blocks and items of the map (paper_cut/online_room.cpp)
    MESSAGE_SCENE = 43,   // the host's scenes (online_scene.cpp)
    MESSAGE_CALL = 44,    // Come to me, Go to them (online_calls.cpp)
    MESSAGE_RULES = 45,   // the host's settings (online_rules.cpp)
    MESSAGE_SEAT = 46,    // who plays whom (online_seats.cpp)
    MESSAGE_EMOTE = 47,   // (online_emotes.cpp)
    MESSAGE_PAUSED = 48,  // (online_paused.cpp)
    MESSAGE_LUA_PARTY = 49,  // the words of a party mode that a Lua mod brings (code_mods/lua_party.cpp)
    MESSAGE_VERSUS = 50,     // a versus fight of the room (versus/together.cpp)
    MESSAGE_MODE = 51,       // a raid or a boss rush of the room (room_mode.cpp)
    MESSAGE_RUN = 52,        // a run that every player has for himself (roguelike/together.cpp)
    MESSAGE_TOWER = 53,      // the tower that everybody climbs (paper_tower/together.cpp)
    MESSAGE_SHOW = 54,       // the quiz and the card duel of a room (party_shows.cpp)
    MESSAGE_RECORDS = 55,    // tattles and finds, each in their own game (records.cpp)
    MESSAGE_OWN_SHARE = 58,     // each in their own game: what the files have in common (own_share.cpp)
    MESSAGE_RUN_TOGETHER = 57,  // the answers of a roguelike run of the room (roguelike/shared_run.cpp)
    MESSAGE_LIST = 56,       // the list of items that is open in the host's game (host_list.cpp)
    MESSAGE_HOUSE = 60,      // which houses of the host's map are open (houses.cpp)
    MESSAGE_PAGE = 59,       // the name entry and the Pianta Parlor's ranking (host_pages.cpp)
};

/** Games with another one don't meet, in rooms as in the lists. */
const char BUILD[] = "encore-11";

/** The room; there is always one object, which may be in no room. */
Room& GetRoom();
/** Whether there is a room with somebody else in it. */
bool IsTogether();
/** Calls `take` for each message of this type that comes. */
void Listen(uint8_t type, void (*take)(const Room::Message&));

/**
 * Brings the room up to date while the game stands still and waits for a word of another one. Only messages of `type` are
 * handed on at once, the others when the frame is over.
 */
void PumpRoom(uint8_t type);
/** The app of a phone goes to the background: the others are told, and keep this player's place for ten minutes. */
void StepAway();

/** Opens a room: a new one ("") or again the one that friends have the code of. */
void HostRoom(const std::string& code);
/** The next one that is opened is in the list under this name, or for "" in none, whatever the player's own row says; null: as it says. */
void ListNextRoom(const char* name);
/** By address: over the players' own network, at that port; to join, "address" or "address:port". */
void HostAtPort(int port);
bool JoinAddress(const std::string& address);
/** False: `text` is no code. */
bool JoinRoom(const std::string& text);
/** Whether strangers may be in the room: it is in the list of rooms, or was found there. */
bool IsPublicRoom();

/** This player's name for others: Paper Cut's (port/online_menu.h). */
std::string GetOwnName();
/** A player's name as this screen may show it: "Player 2" in streamer mode. */
std::u16string GetShownName(int seat);
std::u16string GetShownName(const std::string& name, int seat);
std::u16string GetShownCode(const std::string& code);
bool IsStreaming();

/** "https://..." of what the relay offers outside of rooms. */
std::string GetServices();

/** One value of online.txt in the save folder, "" when there is none. */
std::string GetMemory(const std::string& key);
void SetMemory(const std::string& key, const std::string& value);

/** The colour of a place in the room, 0xRRGGBBAA, the same as for players on one PC. */
u32 GetSeatColor(int seat);

/** "" when Mario stands on no map. */
std::string GetMapName();

// net/clipboard.cpp
bool CopyText(const std::string& text);
bool PasteText(std::string* text);

// figures.cpp
/** Where another player's character is in this map; false when he is elsewhere. */
bool GetFigurePlace(int seat, math::Vec3* place, int player = 0);  // `player` of that computer, 0 to 3
/** Goes to the map and place of a player as soon as he stands in it and this one can; not twice in a few seconds. */
void GoAfter(int seat);
/** The map a player is on, "" when it is not known. */
std::string GetFigureMap(int seat);
// The floors of the Pit of 100 Trials, and those of the Paper Tower, are a few maps again and again: who is on another floor is elsewhere.
const char PIT_FLOOR[] = "GSW_JON_FLOOR";  // the game's word for the Pit's, counted from 0
bool IsInPit(const std::string& map);
/** Of the room as it was entered; -1: it is none of these, or not known yet. */
s32 GetRoomFloor();
bool IsOnOtherFloor(int seat);
/** The Pit's floor in the host's adventure, by his own word of it, for a guest; -1: he hasn't said (features/paper_cut/online_room.cpp). */
s32 GetHostsFloor();
/** The few values by which a walker of a hub is known (features/paper_cut/online_hub.cpp). */
struct Walk {
    std::string model, motion, anime;
    u8 style = 0;
    u8 hero = 0;  // who is played in Mario's place, PORT_PLAY_AS_*
    bool isFlipped = false;
    bool isNpc = false;                    // an NPC's model
    math::Vec3 scale{0.0f, 0.0f, 0.0f};  // 0: as this player's own
    f32 turn = 0.0f;
    u32 tint = 0;  // 0xRRGGBB, and in the last byte how much of it
    math::Vec3 place;
};
const int MAX_WALKERS = 16, MAX_ECHOES = 3, MAX_STRAYS = 8;  // the echoes' own come after the others, then what the owner's enemies throw or call
const int RACER = MAX_WALKERS + MAX_ECHOES + MAX_STRAYS;     // and at last the one whom this player races against (features/runs)
/** This player's own; false: nobody is seen now. */
bool ReadOwnWalk(Walk* walk);
/** The same model in the pose of a recorded walk, PORT_ECHO_POSE_* (echoes.cpp). */
bool ReadPoseWalk(int pose, Walk* walk);
/** An NPC's, as it stands now. */
bool ReadNpcWalk(wld::fld::npc::Npc* npc, Walk* walk);
/** Shows walker `i` as a figure in this map until HideWalker; false: it can't be now. */
bool ShowWalker(int i, const Walk& walk, f32 opacity = 1.0f);
/** Whether other players are drawn see-through, so that they never hide this one or the way ahead (Paper Cut's See-through players). */
bool ArePlayersClear();
void SetPlayersClear(bool areClear);
void HideWalker(int i);

// controls.cpp
// The game reads neither click of a stick on the field (wld::chr::KeyField), so they are free for online play.
struct Controls {
    bool isPingHeld, isPingPressed, isPingReleased;  // the right stick's click
    bool isNoteHeld, isNotePressed;                  // the left stick's click
    bool isAPressed, isBPressed;
    f32 rightX, rightY;  // the right stick, -1 to 1
    f32 leftX, leftY;
};
/** Of this frame; all off while nothing here wants them. */
const Controls& GetControls();
/** The game doesn't get the right stick, or the button A, for as long as this is said in every frame. */
void KeepRightStick();
void KeepA();
void KeepL();  // beside a note, which it reads
void KeepWheel();  // the left stick, A and B: a wheel of notes is up

// notes.cpp and echoes.cpp share these. Lengths on the relay are those of the GameCube version, ten times this one's.
const f32 RELAY_SCALE = 10.0f;
/** The name of a map on the relay: not that of the GameCube version's, whose notes and echoes have other places. */
std::string GetRelayMap(const std::string& map);
/** "gor" of "gor_01"; "" for a map that the relay takes nothing of. */
std::string GetRelayArea(const std::string& map);

// goal.cpp
enum Count {
    COUNT_SUPERGUARDS,
    COUNT_ENEMIES,
    COUNT_COINS,
    COUNT_STYLISH,
    COUNT_BATTLES,
    COUNT_HAMMER,
    COUNT_JUMPS,
    COUNT_STAR_POINTS,
    COUNT_KINDS
};
/** How many since the program started. A relay playthrough counts with them. */
s64 GetCount(Count kind);
/** The Crystal Stars the player has, 0 to 7. */
int GetStarCount();

// pings.cpp
/** Sets this player's arrow at a place of his map, for everybody in the room. False: there is none, or it is too soon. */
bool PlacePing(const math::Vec3& place);
/** An arrow that points down at (x, y). */
void DrawArrow(hud::Canvas& canvas, f32 x, f32 y, hud::Color color);
/** A player's, hopping, with his name; it stays inside the picture. `age`: seconds since it was set. */
void DrawPlayersArrow(hud::Canvas& canvas, hud::Point point, f32 age, int seat);

// session.cpp
/** Whether the way to `seat` is a direct one, and how many there are. */
bool IsDirect(int seat);

// relay_play.cpp, what the room's page and the setting's row ask
/** Whether the file being played can be handed to a player now, and the handing: he is asked first. */
bool CanHandFile(int seat);
void HandFile(int seat);
/** Who played which part of this file. */
std::vector<std::u16string> GetRelayLines();

// spectate.cpp
/** Whether a player fights a battle of his own whose values can be shown here; the player chosen, or -1. */
bool CanWatchBattle(int seat);
int GetWatchedSeat();
void WatchBattle(int seat);

// world.cpp
/** The host's pick for his room: no common story, each player goes through his own. */
bool IsEachInOwnGame();
void SetEachInOwnGame(bool isOwn);
/** Whether the room's players share one adventure. */
bool IsWorldShared();
/** Whether a mode, a level or a badge that is tried out has lent this game another Mario: nothing of him may go into anybody's file. */
bool IsFileLent();
/** Whether the story in play is one of the player's files, though a mode may have it put aside: not a game that a mode began from the title. */
bool IsFileOwn();
/** A guest who said no, or was busy then, can still say yes. */
bool CanComeAlong();
void ComeAlong();
/** The values of Mario and his partners, as a battle needs them; `isOwnOnly`: those that players don't share. */
Bytes PackParty(bool isOwnOnly);
void TakeParty(const Bytes& bytes);
/** What changed in the shared adventure up to now; before a battle begins, whose own changes are its leader's to tell. */
void TellChangesNow();
/** Coins and items as they were before another player's battle: he tells what it brought and cost, and that is added. */
void RestoreCounts();

// battle.cpp
/**
 * Whether this game fights in another player's battle, up to the moment his values after it are here. What others change
 * in the adventure waits so long, and this game tells no changes of its own.
 */
bool IsInOthersBattle();
/** Whether the battle that is on is fought together with others of the room. */
bool IsBattleShared();
/** The place in the room of who plays this character in a shared battle; -1: it isn't one. */
int GetBattleSeat(const wld::btl::unit::BTLUNIT* unit);
/** This player's half of the beat `key` of a duo move or Bros. Attack in a shared battle. */
void TellTeamBeat(int key, int result, int presses);
/** What the beat came to, which the leader says to all; false: not known yet. With two `seats` it is a mash, of all presses together. */
bool TakeTeamBeat(int key, const int (&seats)[2], int good, int perfect, int* result);

/** The whole file being played as bytes, without the settings. */
Bytes PackFile();
/**
 * Plays on with a file that PackFile made, at the map it names; to be called while Mario can walk. False: it is damaged,
 * and nothing was changed.
 */
bool PlayFile(const Bytes& bytes);
/** On the file select: writes it as the save file `slot`. False: it can't be read. The save system is busy for a while then. */
bool SaveFileAs(const Bytes& bytes, int slot);

// features/paper_cut/online_copies.cpp
/** A guest's copy of the host's adventure, kept in the save folder: whose it is from now on, and its newest state. */
void BeginWorldCopy(const std::string& host, const std::string& room);
/** The name of the copy that is kept now, and of one that becomes a file at this moment ("": none). */
std::string GetWorldCopyName();
std::string GetPendingCopyName();
void KeepWorldCopy(const Bytes& file);

}  // namespace online
}  // namespace pce

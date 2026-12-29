#pragma once
// What the battle modes share: pages of text and lists between the battles, battles with other enemies, rules and
// strength, what happened in a battle, equipment for practice, and records. A mode is a Mode in its folder's C++ file,
// registered with ModeEntry; its script is only `wait(run("kit::main"))`, which runs battle_kit/kit.as.

#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace kit {

// ---------------------------------------------------------------------------------------------------------------------
// Texts and pages
// ---------------------------------------------------------------------------------------------------------------------

typedef std::u16string Text;

/** The text with this label, of a feature or of the game, with the arguments in the places of its "%s". */
Text Say(const std::string& label, std::initializer_list<Text> args = {});
Text Number(int number);
/** A text as it is, in UTF-8. */
Text Plain(const std::string& text);
/** The names after one another, with commas. */
Text Join(const std::vector<Text>& names);

struct Row {
    Text text;
    std::function<void()> choose;  // what A does; none: nothing, the next page follows
};

/** Shows a text. Several calls show one after the other. Long lines are broken, and three lines are a page. */
void Show(const Text& text);
/** Shows a text with a list. The last row is also what B chooses. A long list is shown in parts. */
void Ask(const Text& text, const std::vector<Row>& rows, size_t cursor = 0);

// ---------------------------------------------------------------------------------------------------------------------
// Battles
// ---------------------------------------------------------------------------------------------------------------------

/** Enemies of one kind, by the game's name for it. */
struct Foe {
    std::string kind;
    int count;
    int hp = 100;         // of its own HP, in percent, on top of the battle's
    int extraAttack = 0;  // added to the battle's
};

struct Battle {
    std::string name;       // one of the game's battles; or, with foes, the area whose stage is used
    std::vector<Foe> foes;  // at most five in all
    std::string stage;      // with foes: the battle of the area whose stage it is; empty: the first ordinary one
    int rule = 0;           // BATTLERULETYPE_*, the conditions of the Glitz Pit, and its two numbers
    int ruleFrom = 0, ruleTo = 0;
    std::u16string ruleText;  // what the board of the Glitz Pit says of it
    u32 flags = 0;          // BATTLESET_FLAG_* to add
    int hp = 100;           // the enemies' HP and the strength of their hits, in percent
    int attack = 100;
    int extraAttack = 0;    // added to each of their hits that does damage
    int defence = 0;        // taken off each hit on them
    bool isPractice = false;  // the enemies never fall; running away always ends it
    bool canFall = false;     // in a practice: they fall all the same, until the mode has them stay
};

/** Chooses the next battle. It begins when there is no page left to show. */
void Fight(const Battle& battle);

enum Act { ACT_NONE, ACT_JUMP, ACT_HAMMER, ACT_SPECIAL, ACT_ITEM, ACT_PARTNER };

/** What happened in the battle that is on, or in the last one. */
struct Result {
    bool isWon = false;
    bool isFled = false;
    bool isInterrupted = false;  // the battle ended itself, or StopBattle ended it
    bool isRuleKept = true;      // the condition, if there was one
    int rounds = 0;
    int damageTaken = 0;
    int crowd = 0;               // how full the seats were at the end, in percent
    int bestHit = 0;
    int stylish = 0, superguards = 0, timed = 0;
    int items = 0, fp = 0;
    int jumps = 0, hammers = 0, specials = 0, partnerMoves = 0;
    int starPower = 0;           // earned, in hundredths of a star
    bool hasPartnerFallen = false;
    std::vector<std::string> fallen;  // the enemies that fell, in order, by the name in their label ("kuriboo")
    Act lastAct = ACT_NONE;      // the kind of the action that was last done
};
const Result& GetResult();

/** Whether it is an enemy whose turn it is. */
bool IsEnemyActing();
/** Gives a status (btl::STATUS_*) as an attack would. False: nobody is there to take it. */
bool GiveStatus(wld::btl::unit::BTLUNIT* unit, int status, int turns, int power);
/** Fills up HP, FP and star power of Mario and the partner who fights. */
void Refill();
/** The one of Mario and the partner whose turn it is: the partner's PARTY_*, 0 for Mario, -1 for neither. */
int GetActingPartner();
/** Whether Mario or the partner has chosen to defend in this round. */
bool IsDefending();
/** Ends the battle at the end of the action that is on. */
void StopBattle();
/** Shows a text in the battle for a while, two lines at a time; the next one takes its place. Before the first turn it waits. */
void Announce(const Text& text);
/** A new enemy joins the battle and moves last. False: there is no room, or no such kind. */
bool AddEnemy(const std::string& kind);
/** The living enemies; with `all` those that have fallen too. */
std::vector<wld::btl::unit::BTLUNIT*> GetEnemies(bool all = false);
/** Whether there is an enemy of this kind in the game. */
bool IsKind(const std::string& kind);
/** An enemy's name in the game's language. */
Text GetKindName(const std::string& kind);
/** Whether the unit is of this kind itself; its label may be that of others too. */
bool IsOfKind(const wld::btl::unit::BTLUNIT* unit, const std::string& kind);
/** The name in its label ("kuriboo"), as in Result::fallen; empty if there is no such kind. */
std::string GetKindLabel(const std::string& kind);
/** The same of an enemy in the battle. */
std::string GetLabel(const wld::btl::unit::BTLUNIT* unit);

/** The ordinary battles of an area, for choosing a stage and enemies. */
struct Area {
    struct Group {
        std::string name, stage;
    };
    std::vector<Group> stages;        // one battle for each stage
    std::vector<std::string> kinds;   // every ordinary enemy once
};
const Area& GetArea(const std::string& area);

// ---------------------------------------------------------------------------------------------------------------------
// Mario
// ---------------------------------------------------------------------------------------------------------------------

/** Mario, his partners and his things for a mode. The player's own come back when the mode is over. */
struct Gear {
    int level, hp, fp, bp;
    int boots, hammer;  // 1 to 3
    int rank;           // the partners', 0 to 2
    int stars;          // the crystal stars, a bit each
    int starPower;      // the largest, 100 for each star
    std::vector<std::string> badges;  // all worn, whatever they cost
    std::vector<std::string> items;
    int partner;        // PARTY_*: who comes along first; 0 nobody; -1 as it is
    int partners;       // who has joined, a bit each
};
void Wear(const Gear& gear);
/** Badges in the place of those Mario wears; he needs neither own them nor have the points. */
void WearBadges(const std::vector<std::string>& badges);
void SetItems(const std::vector<std::string>& items);
void SetPartner(int partner);
/** The points left now; -1 leaves them as they are, and so does more than the largest. */
void SetPoints(int hp, int fp, int starPower, int partnerHp);
/** The name of an item or badge in the game's language. */
Text GetItemName(const std::string& item);
/** Adds coins to those of the mode's Mario. */
void AddCoins(int coins);
/** Fills up HP, FP and star power, of everybody, by so many percent of the largest. */
void Rest(int percent);

/** Mid-game (level 15) and late game (level 30). */
const Gear& GetLoadout(bool isLate);

/** Whether the story of the player's file has come to this event. */
bool IsStoryAt(const char* event);

/** Coins and things for the player's own file: given as soon as it is back, after the mode. */
void SendHome(int coins, const std::vector<std::string>& items = {});

// ---------------------------------------------------------------------------------------------------------------------
// Records, in the save folder
// ---------------------------------------------------------------------------------------------------------------------

// They are in the file one frame later, or after the battle that is on.
int GetRecord(const std::string& name, int standard = 0);
void SetRecord(const std::string& name, int value);
/** Keeps the value if it is higher than the record. True: it is. */
bool RaiseRecord(const std::string& name, int value);
/** Keeps the value if it is lower than the record or there is none. True: it is. */
bool LowerRecord(const std::string& name, int value);
std::vector<std::string> ReadLines(const std::string& file);
bool WriteLines(const std::string& file, const std::vector<std::string>& lines);

/** Minutes and seconds, "1:05.3". */
Text Clock(int milliseconds);
/** Milliseconds since the program started. */
int GetTime();

/** Days since 1970, in UTC. */
unsigned GetDay();
/** A number that looks drawn by chance, always the same for the same seed. */
unsigned Mix(unsigned seed);

// ---------------------------------------------------------------------------------------------------------------------
// The mode
// ---------------------------------------------------------------------------------------------------------------------

class Mode {
public:
    virtual ~Mode() {}
    /** Once, before anything else. */
    virtual void Begin() {}
    /** There is nothing to show: Show, Ask or Fight. If it does none of them, the mode is over. */
    virtual void Next() = 0;
    /** A battle is over; GetResult() tells how. */
    virtual void End() {}

    // While a battle is on:
    /** The units are there, before the first frame. */
    virtual void Setup() {}
    virtual void Frame() {}
    /** An enemy hit Mario or the partner. */
    virtual void Hit(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target) { (void)attacker, (void)target; }
    /** An enemy is about to lose HP; returns how many. */
    virtual int Strike(wld::btl::unit::BTLUNIT* target, int damage) {
        (void)target;
        return damage;
    }
    virtual bool SkipsAct(wld::btl::unit::BTLUNIT*) { return false; }
    /** A press was judged: `isGuard` for guards. `offset`: how many frames early (below 0) or late; 0 in time. */
    virtual void Timed(bool isGuard, bool isSuperguard, bool isGood, bool isKnown, int offset) {
        (void)isGuard, (void)isSuperguard, (void)isGood, (void)isKnown, (void)offset;
    }
};

struct ModeEntry {
    typedef Mode* (*Make)();
    ModeEntry(const char* id, Make make);
};

/** The end of a boss rush and of similar runs in the log, for the tests. */
void Log(const std::string& text);

}  // namespace kit
}  // namespace pce

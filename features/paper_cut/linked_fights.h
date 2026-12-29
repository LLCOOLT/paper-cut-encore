#pragma once
// The bosses of the linked games as fights of this game (linked_fights.cpp). What each does is in tables: Paper Mario 64's in Paper
// Cut's shared code (port/pm64_boss.h), the others' beside this file (linked_fights_spm.cpp, linked_fights_ss.cpp).
#include <memory>
#include <string>

#include "port/pm64_boss.h"

namespace wld {
namespace base {
class Model;
}
}  // namespace wld

namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace linked {
namespace fights {

/** A fight's number: Paper Mario 64's as port/pm64.h counts them, then the dojo's, Super Paper Mario's and Sticker Star's. */
enum { FIGHT_DOJO = 20, FIGHT_SPM = 30, FIGHT_SS = 40, FIGHT_END = 50 };
enum Game { GAME_PM64, GAME_SPM, GAME_SS };

/** What a move of these other games' bosses does beyond the table's (port/pm64_boss.h). */
struct MoveExtra {
    signed char every = 0;  // only on each such turn, and then for sure
    signed char from = 0;   // not before this turn
    signed char status = 0, statusPower = 0, statusTurns = 0;  // of its own (STATUS_*), as it plays a move for itself
    signed char attackDown = 0, attackDownChance = 0;  // the targets' attack, for three turns
    short hit = 0;  // so many frames after it lets go its blow lands (0: the engine's own)
    bool isScattered = false;  // each hit at anyone
    const char* prop = nullptr;      // what it throws: a model's file
    const char* propAnim = nullptr;
};
/** A part of a body that is made of several models. */
struct Limb {
    const char* file;
    float x, y, z, size;
};

/** The look of a unit from another game than Paper Mario 64. */
struct Cast {
    const char* file;
    // What each row of its table shows: the names of its game's animations by their ends, the first that the model has
    // ("A1b|A1|S1": Super Paper Mario's codes, "A_1B|S_1": Sticker Star's).
    const char* const* anims;
    int animCount;
    const char* name;    // of the boss, in English
    const char* tattle;  // the text's tag (port/spm_boss_texts.h, ss_boss_texts.h)
    const char* const* lines;  // a message's number is the place here + 1; tags too
    int lineCount;
    const MoveExtra* extras;  // one for each move, null: none
    signed char again;        // below half its HP: the move (counted from 1) after each of its own, -1: another one
    bool keepsHp;             // it comes in the place of another with the HP that one had
    const char* song;         // of a fight's first unit: how its stream's file begins
    const Limb* limbs = nullptr;
    int limbCount = 0;
    bool isMirror = false;  // Mr. L: he answers with the move that Mario used on him
    int weak = 0;           // IM_*: what hurts it more
};
struct CastSet {
    Game game;
    const Pm64BossSet* set;  // null: none
    const Cast* casts;       // one for each unit
};
extern const CastSet g_SpmBosses, g_SsBosses;

struct Options {
    bool isScaled = true;  // to Mario's level
    bool isFirst = false;  // the boss's first meeting (Jr. Troopa's)
};

/** The game that the fight is from is linked and can be read. */
bool IsThere(int fight);
/** What the fight is called, in English and in the game's language. */
const char* GetEnglishName(int fight);
std::string GetName(int fight);
/** Its lead's HP by the options. */
int GetHp(int fight, const Options& options);
/** For its look outside of the battle: its first unit's entry in the tables. */
const Pm64Boss* GetLead(int fight, bool isFirst = false);
const Cast* GetCast(int fight);
/** Goombella has tattled the lead of this fight of Super Paper Mario's or Sticker Star's; kept in the player's file. */
bool IsTattled(int fight);
/** His picture on one of the game's icons. False: it can't be had now. */
bool PutBossOnIcon(::gfx::models::DefaultObj* icon, int fight);
/** Paper Mario 64's units, one after another; null behind the last. */
const Pm64Boss* GetPm64Unit(int i);
/** The name of its battle, to be started as one of the game's: "gor_linked_3". */
std::string GetBattleName(int fight, const Options& options);
/** The other way: -1 when the battle isn't one of these. */
int GetFightOf(const char* battle);
/** The fight that is on, -1: none. */
int GetCurrent();
/** One of the texts of the linked games' bosses, by its tag; "" when there is none. */
std::string GetText(const char* tag);
/** The Star Beam comes down on bosses under a barrier: the Peach Beam breaks it, the other one fails on it. False: it did fail. */
bool BeamBarriers(bool isPeach);
/** Somebody stands under one now. */
bool HasBarrier();
/** A loss of the fights that begin from now on is the end of the game, as in the story; else it leads back to the field. */
void SetLossFinal(bool isFinal);

/** A boss as he stands about the world, drawn in the place of a character there. */
class Portrait {
public:
    /** `size`: of one who is too big for the place he stands in. */
    explicit Portrait(int fight, bool isFirst = false, float size = 1.0f);
    ~Portrait();
    /** Every frame, after the world has moved. */
    void Update(wld::base::Model* character);
    /** How high his head is over his feet, in the lengths of a character; 0 while nothing of him is drawn. */
    float GetTop() const;

private:
    struct State;
    std::unique_ptr<State> m_State;
};

/** The linked game's stream for the battle's track (as linked_music.cpp names files), "": the track's own. */
std::string FindSong(const char* track);

}  // namespace fights
/** Which fight the person "linked_boss_<i>" about the world is for (linked_fights_places.cpp); from FIGHT_PERSON on it is i - FIGHT_PERSON. */
const int FIGHT_PERSON = 100;
int GetPlaceFight(int i);

}  // namespace linked

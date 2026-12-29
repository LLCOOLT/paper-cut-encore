#pragma once
// What a unit can do in this turn, by its own script, and having it do one of these things.
//
// A unit's attack event is a script that takes its chances (math::Randi, btl::DrawLots...), picks a weapon and a target
// and attacks. The look ahead runs that script several times without letting it touch the battle: questions it asks are
// answered, anything it would do is left out, and it is stopped at the attack. Each time the dice begin with another
// number, so all it could do turns up, about as often as it would. Steering gives the real run the same dice.

#include <string>
#include <vector>

#include "math/vector.h"
#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace look_ahead {

struct Target {
    s32 unit = -1, parts = 0;
    math::Vec3 place{0.0f, 0.0f, 0.0f};  // on the stage
};

struct Move {
    wld::btl::data::WEAPON* weapon = nullptr;  // null: it calls for help
    int percent = 0;                           // how often the unit's own script would do it
    std::vector<Target> targets;               // whom it can choose from; empty when the script doesn't choose
    Target chosen;                             // whom it would take
    u32 dice = 0;                              // what the dice begin with
    std::vector<int> chances;                  // the functions that throw them, in their order
};

/** Whether an attack script runs only to see what it would do, on this thread. */
bool IsLooking();

/** Everything the unit may do now, the likeliest first. `hasChance`: whether the script throws dice at all. */
std::vector<Move> Find(wld::btl::unit::BTLUNIT* unit, bool* hasChance);

/**
 * The weapon that the unit will use in its next turn, if that is certain now: its script leaves nothing to chance on the way
 * there and asks for nothing that may change until then. Else null. The battle and the game's random numbers stay as they are.
 */
wld::btl::data::WEAPON* Foresee(wld::btl::unit::BTLUNIT* unit);

/**
 * Has the attack event that `unit` is about to start do `move`, at `target` (null: whom it takes itself). As the unit
 * stands ready to strike, `holds` is asked each frame whether it shall still wait.
 */
void Steer(wld::btl::unit::BTLUNIT* unit, const Move& move, const Target* target, bool (*holds)());
/** Leaves every script alone again. */
void Stop();

}  // namespace look_ahead

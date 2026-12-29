#pragma once
// Prizes that are given once and counted by the device, not by the file (the Paper Tower's Star Pieces, the savings of a
// Glitz Pit career). They are in the game's memory until the file is saved; after a Game Over or a quit without a save the
// file never had them, and the device takes back that they were given (Paper Cut: port/src/aurora/file_pay_aurora.c).

namespace pce {
namespace owed_prizes {

/** What was given: `amounts` add up and `bits` come together until a save has them. */
struct Kind {
    /**
     * `lost` takes them back; `isSameFile`: the file that is played is the one that should have had them. False: it can't
     * be done now, and is asked for again.
     */
    Kind(const char* name, bool (*lost)(int amount, unsigned bits, bool isSameFile));
};

/** The prizes of this kind go to the player's file, now or as soon as the mode has left it. */
void Pay(const char* name, int amount, unsigned bits);

}  // namespace owed_prizes
}  // namespace pce

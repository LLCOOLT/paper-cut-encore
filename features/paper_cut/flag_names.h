#pragma once
// The Story and flags editor (Tools, Edit the file) in this game: it knows its flags and words by name. The page counts them, so
// those that the GameCube game has, too, keep its number, and all others that the file has got numbers from FIRST on.

namespace pce {
namespace flag_names {

const int FIRST = 100000;

/** The name of the flag (which 0) or word (1) that has the number; null when there is none. */
const char* Get(int which, int number);

}  // namespace flag_names
}  // namespace pce

#pragma once
// Paper Mario 64's Star Spirits on the battle's stage (linked_spirits.cpp) and what the Star Beam does (linked_beam.cpp).

namespace linked {

enum { SHOW_STAR_BEAM = 7, SHOW_PEACH_BEAM = 8 };  // below them: the Spirit, 0 to 6
/** So many sixtieths of a second after a show began its power comes, and so long it goes on after that. */
const int SPIRIT_POWER = 130, SPIRIT_LEAVES = 110, BEAM_POWER = 400, BEAM_LEAVES = 180;

void BeginSpiritShow(int show);
/** The beam did nothing to anybody: the Spirits are thrown apart. */
void ScatterSpirits();

/** The icon of a Spirit's move, or of a beam: its face, or all of theirs in a ring. `like`: the game's, for while there is none. */
const char* GetSpiritIcon(int show, const char* like);

/** This battle's Star Beam has become the Peach Beam. */
bool IsPeachBeam();
void MakePeachBeam();
/** The beam's power on all enemies. */
void FireBeam();

}  // namespace linked

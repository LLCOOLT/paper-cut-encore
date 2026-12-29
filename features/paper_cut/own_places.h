#pragma once
// The settings of own_places.cpp: things that neither game has in its rooms, and a flutter that neither has, each with a
// switch of its own.

namespace pce {
namespace paper_cut {

struct OwnPlaces {
    const char *key, *label, *note, *words;
};
enum { OWN_BLOCKS, OWN_PIPES, OWN_STANDS, OWN_FOES, OWN_FLUTTER, OWN_CAVE, OWN_PLACES_COUNT };
constexpr OwnPlaces OWN_PLACES[OWN_PLACES_COUNT] = {
    {"own_blocks", "More Save and Heart Blocks",
     "Some where neither game has one: Boggly Woods, Twilight Trail, Creepy Steeple, Pirate's Grotto, the Excess Express, "
     "Riverside Station, the X-Naut Fortress and the Palace of Shadow.",
     "save heart block more extra rooms"},
    {"own_pipes", "More shortcut pipes",
     "Pipes that neither game has: from Hooktail Castle down to its gate, between Twilight Town and the end of Twilight Trail, "
     "and from the Palace of Shadow's halls to its gate.",
     "shortcut pipe warp chapter palace shadow hooktail castle twilight trail"},
    {"own_jump_stands", "Keelhaul Key: jump stands",
     "Once Bobbery is with Mario, a stand at Skull Rock throws him over to the castaways' camp. From then on one there throws "
     "him back.",
     "keelhaul key jump stand spring shortcut skull rock camp"},
    {"own_foes", "More enemies on the way",
     "A Paragoomba more on the last field before Shhwonk Fortress, and an Ember more in the Pirate's Grotto's water room.",
     "ambush ambushes enemies more extra battle paragoomba ember"},
    {"own_flutter", "Yoshi flutters longer", "Yoshi stays in the air nearly half as long again while {A} is held.",
     "yoshi kid ride flutter longer air jump gap"},
    {"own_sea_cave", "Keelhaul Key: the sea cave",
     "After chapter 5 the way that the Black Skull sailed out by is open: from the hidden dock behind the Pirate's Grotto to "
     "Keelhaul Key's beach and back, by water on Sushie's back (Paper Mario 64 linked).",
     "keelhaul key pirate grotto black skull ship sea cave sushie swim dock beach"},
};

}  // namespace paper_cut
}  // namespace pce

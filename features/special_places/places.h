#pragma once
// The special places (port/special_places.h) in this game: rooms that the story only reaches by a scene.

namespace pce {
namespace special_places {

struct Place {
    const char* name;     // Paper Cut's, in English
    const char* setting;  // the switch that lists it; null: always there
    const char* seen;     // the story has shown it by then; null: this game doesn't have it
    const char* stage;    // where the story stands during the visit; null: where the file has it
    const char* map;
    const char* entrance;
    const char* rooms;    // the rooms that belong to it, by the beginnings of their names; every other way out leads home
    int side;             // pouch::SIDE_*: who walks there
    const char* note;     // said on arrival, in English; null: none
};

/** In Paper Cut's order, whose numbers others count on; places that this game doesn't have are among them. */
const Place& GetPlace(int number);
int CountPlaces();

/** The visit begins as soon as Mario can go. */
void Visit(int number);
/** The place that is visited or on its way, or -1. */
int GetVisited();
/** Back to where Mario came from. */
void Leave();

}  // namespace special_places
}  // namespace pce

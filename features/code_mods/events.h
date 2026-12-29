#pragma once
// What happens in the game, for the mods with code. Most of it is read off the game after each of its frames (events.cpp),
// so that the game needs no call for it; the numbers that a mod may change come from the game itself (encore/code_mods.h).

#include <initializer_list>
#include <string>

namespace pce {
namespace code_mods {

/** One thing an event says. */
struct Value {
    enum Kind { KIND_NUMBER, KIND_SWITCH, KIND_TEXT } kind;
    int number = 0;
    std::string text;

    Value(int value) : kind(KIND_NUMBER), number(value) {}
    Value(bool value) : kind(KIND_SWITCH), number(value) {}
    Value(const std::string& value) : kind(KIND_TEXT), text(value) {}
    Value(const char* value) : kind(KIND_TEXT), text(value) {}
};
typedef std::initializer_list<Value> Values;

/** Tells every mod that listens, the Lua mods first and each kind in the order of the list. */
void Tell(const char* event, Values values = {});
/** The same, and each mod may give back another number, which the next one gets. */
int Change(const char* event, int number, Values values = {});
/** Whether a mod listens at all. */
bool IsHeard(const char* event);

}  // namespace code_mods
}  // namespace pce

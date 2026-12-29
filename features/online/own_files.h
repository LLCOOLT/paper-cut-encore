#pragma once
// "Each in their own game": what keeps a player's own file safe while it is brought together with the others'.

#include <string>

#include "online.h"

namespace pce {
namespace online {

// features/paper_cut/online_copies.cpp
/** Puts a player's own file among the co-op copies, beside those that are there, and reads it back. False: it isn't there whole. */
bool KeepOwnFile(const std::string& title, const std::string& room, const Bytes& file);

// own_rules.cpp
/** Which of two files a flag or a word is taken from when they are joined. */
enum OwnRule {
    OWN_RULE_MORE,     // the higher, a flag if either has it
    OWN_RULE_STORY,    // as the one further in the story has it, also when that is less
    OWN_RULE_TROUBLE,  // all of the Trouble that is taken, from one file
};
OwnRule GetOwnRule(const std::string& name);

// own_share.cpp
/** Sees to it that a copy of this file is kept before anything of another's comes into it. False: there is none, so nothing may. */
bool KeepCopyFirst();
/** Whether this file and the one of the player on this seat are joined: finds and items then go together. */
bool AreFilesJoined(int seat);

// records.cpp
/** Whether this flag was set by another player's log only: this file never had what it stands for. */
bool IsOthersRecord(const std::string& name);
void ForgetOthersRecords();

}  // namespace online
}  // namespace pce

#pragma once
// A friend from another game may come before the partner whose place he takes (features/paper_cut/linked_members.cpp). The place counts
// as joined then, so that the game's menus and battles have him; the partner himself hasn't come yet.

#include "types.h"

/** The partner himself has joined. */
bool pce_HasPartnerHimself(s32 id);

/** The story lets him join now: the place is his own from here on. */
void pce_PartnerJoins(s32 id);

#pragma once
// Trying a badge before it is bought (features/badge_try).

#include "as/handle.h"

/**
 * A was pressed at a badge of the shop. Starts what the feature asks the player first, which also starts the shop's own
 * talk when he wants to buy; an empty handle when the feature is off and the shop goes on by itself.
 */
as::ContextHandle pce_AskBadgeTry(const char* item);

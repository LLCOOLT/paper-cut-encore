#pragma once
// Moves that a mode lends Mario (lent_moves): the paper, tube, plane and boat forms and the Spring Jump, on a file that
// hasn't found them yet. They never go into the pouch, so there is nothing to take back, to save or to count.

/** Mario can do the move of the key item `item`: his own, or lent by a mode. */
bool pce_HasMove(const char* item);
/** Only whether a mode lends it. */
bool pce_LendsMove(const char* item);

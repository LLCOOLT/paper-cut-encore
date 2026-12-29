#pragma once

/** The side of the shadow maps of lamps: the game's 448, twice that with "High-resolution shadows". They are made anew with the others. */
int pce_GetLampShadowSize();
/** How many lamps have just drawn shadows; for testing: TTYD_LAMP_SHADOWS=1 writes the rooms that have any into the log. */
void pce_NoteLampShadows(int count);

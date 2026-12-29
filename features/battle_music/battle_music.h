#pragma once
// Another music for the usual battles: the player's pick for the area, or the shuffle's.

/** What plays instead of the battle music `music`; `music` itself when nothing shall change. */
const char* pce_GetBattleMusic(const char* music);

/** Whether the last answer was another one: then the sound gallery doesn't count it as heard. */
bool pce_IsBattleMusicReplaced();
/** What a battle plays whose music the game doesn't know, so that no fight is silent: the area's own, or a boss's small one. */
const char* pce_GetFallbackBattleMusic(const char* music);

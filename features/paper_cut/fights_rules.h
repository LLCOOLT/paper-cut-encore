#pragma once
// Paper Cut's rules for battles and files, for the features that carry them out in this game's battles: the value of its
// settings, how strong the enemies are, and its notices. The settings, their rows and the sets are Paper Cut's own code.

#include <string>

namespace pce {
namespace fights {

/** The value of one of Paper Cut's settings that changes play ("no_stage_hazards"). */
int GetRule(const char* key);

/** The same of a challenge ("challenge_ohko"): a mode's own rule or a mod's comes before the player's. */
int GetChallenge(const char* key);

/** A challenge for the whole file: it holds while the player's own file is played, not a mode's. */
bool IsRunRule(const char* key);

/** The difficulty Legend applies: it is chosen, and no mode has a scale of its own (portDifficultyOverride). */
bool IsLegend();

/** The enemies' HP and the strength of their hits, in percent. */
int GetEnemyHpPercent();
int GetEnemyAttackPercent();

/** A notice with a title at the top of the picture, as soon as Mario can walk; several come one after another. */
void Notice(const std::string& title, const std::string& body);

/** A partner's name in UTF-8. */
std::string GetPartnerName(int partner);

}  // namespace fights
}  // namespace pce

#pragma once
// The curtain call on the battle stage (stage.cpp).

#include <string>
#include <vector>

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}
}  // namespace btl
}  // namespace wld

namespace pce {
namespace curtain {

/** One of the cast: whose body he has ("PARTY_CHRISTINE", "ENEMY_GESSO") and the name over the stage. */
struct Performer {
    std::string unit;
    std::string name;
    bool isPartner = false;  // comes back for the finale
};

/** The next battle of the mode "curtain_call" is this show; the script "curtain_call::stage" fights it. */
void GoToStage(const std::vector<Performer>& cast);
/** After that battle: whether the show was seen. False: there was no way to the stage. */
bool LeaveStage();

/** For the hooks of the card duels' stage (features/tattle_cards/stage.cpp), which this shares. */
const wld::btl::data::BattleGroupData* FindGroup(const char* id);
bool HoldsBattle();

}  // namespace curtain
}  // namespace pce

// Crowd lists of two battle units' scripts.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "wld/fld/nannpc.h"

namespace wld {
namespace btl {
namespace unit {
namespace enemy {

extern const fld::nannpc::Entry chorogun_ext_entries[] = {
    {"c_chorobon", "N_WaitA1", 0.0f}, {"c_chorobon", "N_WaitA1", 2.0f}, {"c_chorobon", "N_WaitA1", 4.0f},
    {"c_chorobon", "N_WaitA1", 6.0f}, {"c_chorobon", "N_WaitA1", 8.0f}, {"c_chorobon", "N_WaitA1", 1e+01f},
    {"c_chorobon", "N_WaitA1", 12.0f}, {"c_chorobon", "N_WaitA1", 14.0f}, {"c_chorobon", "N_WaitA1", 16.0f},
    {"c_chorobon", "N_WaitA1", 18.0f}, {"c_chorobon", "N_WaitA1", 2e+01f}, {"c_chorobon", "N_WaitA1", 22.0f},
    {"c_chorobon", "N_WaitA1", 24.0f}, {"c_chorobon", "N_WaitA1", 26.0f}, {"c_chorobon", "N_WaitA1", 28.0f},
    {"c_chorobon", "N_WaitA1", 3e+01f}, {"c_chorobon", "N_WaitA1", 32.0f}, {"c_chorobon", "N_WaitA1", 34.0f},
    {"c_chorobon", "N_WaitA1", 36.0f}, {"c_chorobon", "N_WaitA1", 38.0f}, {nullptr, nullptr, 0.0f},
};

extern const fld::nannpc::Entry teresa_ext_entries[] = {
    {"c_teresa", "N_WaitA1", 0.0f}, {"c_teresa", "N_WaitA1", 2.0f}, {"c_teresa", "N_WaitA1", 4.0f},
    {"c_teresa", "N_WaitA1", 6.0f}, {"c_teresa", "N_WaitA1", 8.0f}, {"c_teresa", "N_WaitA1", 1e+01f},
    {"c_teresa", "N_WaitA1", 6.0f}, {"c_teresa", "N_WaitA1", 7.0f}, {"c_teresa", "N_AttackA1", 0.0f},
    {"c_teresa", "N_AttackB1", 6.0f}, {"c_teresa", "N_AttackB1", 7.0f}, {"c_teresa", "N_AttackB1", 8.0f},
    {"c_teresa", "N_AttackB1", 9.0f}, {"c_teresa", "N_AttackB1", 1e+01f}, {"c_teresa", "N_AttackB1", 11.0f},
    {"c_teresa", "N_AttackB1", 12.0f}, {nullptr, nullptr, 0.0f},
};

}  // namespace enemy
}  // namespace unit
}  // namespace btl
}  // namespace wld

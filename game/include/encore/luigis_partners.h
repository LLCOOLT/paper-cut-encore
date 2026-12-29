#pragma once
// Luigi's partners join when Mario talks to them (features/luigis_partners).

namespace wld {
namespace fld {
namespace npc {
class Npc;
}
}  // namespace fld
}  // namespace wld

/** A talk with a field character ended. */
void pce_NpcTalked(wld::fld::npc::Npc* npc);

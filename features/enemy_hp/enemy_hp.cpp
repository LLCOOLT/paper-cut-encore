#include "encore/feature_events.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/linked_items.h"
#include "paper_cut/world_slot.h"

bool pce_ShowsEveryHp() {
    static const pce::paper_cut::Setting s_IsOn("see_enemy_hp");
    return s_IsOn.IsOn() || pce::paper_cut::HasSlotPeekaboo() || linked::CountWornBadge(linked::BADGE_PEEKABOO) > 0;
}

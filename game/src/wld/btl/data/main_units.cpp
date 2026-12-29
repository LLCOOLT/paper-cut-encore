// The battle unit data that is part of the program, added to the battle data module before the unit modules
// load (wld::btl::data::AddMainUnitData).

#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"

namespace wld {
namespace btl {

namespace unit {
// FAKE: hidden declarations: the original reaches the unit tables directly, as from their own file.
#pragma GCC visibility push(hidden)
// The units' tables, each defined in its unit's file.
namespace party { extern data::ENTRYUNIT entry_koura; }
using party::entry_koura;
namespace party { extern data::ENTRYUNIT entry_npc_barrel; }
static data::ENTRYUNIT& partyBarrel_entry_bomzou = party::entry_npc_barrel;
namespace enemy { extern data::BATTLEDATA data_table_kuribo[]; }
using enemy::data_table_kuribo;
namespace boss { extern data::ENTRYUNIT entry_npc_christine; }
using boss::entry_npc_christine;
namespace enemy { extern data::BATTLEDATA nokonoko_data_table[]; }
using enemy::nokonoko_data_table;
namespace boss { extern data::ENTRYUNIT entry_gesso_left_arm_entry_data; }
using boss::entry_gesso_left_arm_entry_data;
namespace boss { extern data::ENTRYUNIT entry_gesso_right_arm_entry_data; }
using boss::entry_gesso_right_arm_entry_data;
namespace enemy { extern data::BATTLEDATA btl_kamec_data_table_sky[]; }
using enemy::btl_kamec_data_table_sky;
namespace enemy { extern data::BATTLEDATA btl_kamec_data_table_sky_bunsin[]; }
using enemy::btl_kamec_data_table_sky_bunsin;
namespace enemy { extern data::ENTRYUNIT btl_kamec_entry_kamec; }
using enemy::btl_kamec_entry_kamec;
namespace enemy { extern data::ENTRYUNIT entry_togenoko; }
using enemy::entry_togenoko;
namespace enemy { extern data::ENTRYUNIT entry_chorogun; }
using enemy::entry_chorogun;
namespace enemy { extern data::UNITPARTSFIXDATA chorobonGundan_parts[]; }
using enemy::chorobonGundan_parts;
namespace enemy { extern data::ENTRYUNIT entry_honenoko; }
using enemy::entry_honenoko;
namespace enemy { extern data::ENTRYUNIT entry_barriern_satellite_normal; }
using enemy::entry_barriern_satellite_normal;
namespace enemy { extern data::ENTRYUNIT entry_barriern_satellite_z; }
using enemy::entry_barriern_satellite_z;
namespace enemy { extern data::ENTRYUNIT entry_barriern_satellite_custom; }
using enemy::entry_barriern_satellite_custom;
namespace boss { extern data::ENTRYUNIT entry_rocket_punch; }
using boss::entry_rocket_punch;
namespace boss { extern data::ENTRYUNIT entry_rocket_punch_Mkii; }
using boss::entry_rocket_punch_Mkii;
namespace boss { extern data::ENTRYUNIT entry_marilyn; }
using boss::entry_marilyn;
namespace boss { extern data::ENTRYUNIT entry_majolyne; }
using boss::entry_majolyne;
namespace enemy { extern data::ENTRYUNIT entry_sambo; }
using enemy::entry_sambo;
namespace enemy { extern data::ENTRYUNIT entry_sambo_mummy; }
using enemy::entry_sambo_mummy;
namespace enemy { extern data::ENTRYUNIT entry_togezo_hyper; }
using enemy::entry_togezo_hyper;
// Kept (possibly original): hidden visibility, here and below: the original reaches it directly, as from its
// own file.
extern __attribute__((visibility("hidden"))) data::BATTLEDATA bomhei_data_table_spark[];  // enemy/bomhei.cpp
namespace enemy { extern data::BATTLEDATA kamecRed_data_table_sky_bunsin[]; }
using enemy::kamecRed_data_table_sky_bunsin;
namespace enemy { extern data::ENTRYUNIT kamecRed_entry_kamec; }
using enemy::kamecRed_entry_kamec;
namespace enemy { extern data::BATTLEDATA kamecWhite_data_table_sky_bunsin[]; }
using enemy::kamecWhite_data_table_sky_bunsin;
namespace enemy { extern data::ENTRYUNIT kamecWhite_entry_kamec; }
using enemy::kamecWhite_entry_kamec;
namespace enemy { extern data::BATTLEDATA kamecGreen_data_table_sky_bunsin[]; }
using enemy::kamecGreen_data_table_sky_bunsin;
namespace enemy { extern data::ENTRYUNIT kamecGreen_entry_kamec; }
using enemy::kamecGreen_entry_kamec;
namespace boss { extern data::ENTRYUNIT entry_kamec_obaba; }
using boss::entry_kamec_obaba;
namespace enemy { extern data::ENTRYUNIT entry_gullible_christine; }
using enemy::entry_gullible_christine;
namespace enemy { extern data::ENTRYUNIT entry_gullible_nokotarou; }
using enemy::entry_gullible_nokotarou;
namespace enemy { extern data::ENTRYUNIT entry_gullible_clauda; }
using enemy::entry_gullible_clauda;
namespace enemy { extern data::ENTRYUNIT entry_gullible_yoshi; }
using enemy::entry_gullible_yoshi;
namespace enemy { extern data::ENTRYUNIT entry_hermos; }
using enemy::entry_hermos;
namespace enemy { extern data::ENTRYUNIT entry_phantom; }
using enemy::entry_phantom;
namespace boss { extern data::ENTRYUNIT entry_kenkyu; }
using boss::entry_kenkyu;
namespace boss { extern data::ENTRYUNIT entry_group1; }
using boss::entry_group1;
namespace boss { extern data::ENTRYUNIT entry_group2; }
using boss::entry_group2;
namespace boss { extern data::ENTRYUNIT entry_group3; }
using boss::entry_group3;
namespace boss { extern data::ENTRYUNIT entry_rapier; }
using boss::entry_rapier;
namespace boss { extern data::ENTRYUNIT entry_sword; }
using boss::entry_sword;
namespace boss { extern data::ENTRYUNIT entry_saber; }
using boss::entry_saber;
namespace enemy { extern data::ENTRYUNIT entry_killer; }
using enemy::entry_killer;
namespace boss { extern data::ENTRYUNIT entry_boss_moamoa_tentacle_a; }
using boss::entry_boss_moamoa_tentacle_a;
namespace boss { extern data::ENTRYUNIT entry_boss_moamoa_tentacle_b; }
using boss::entry_boss_moamoa_tentacle_b;
namespace boss { extern data::ENTRYUNIT entry_boss_moamoa_tentacle_c; }
using boss::entry_boss_moamoa_tentacle_c;
namespace boss { extern data::ENTRYUNIT entry_boss_moamoa_mouth; }
using boss::entry_boss_moamoa_mouth;
namespace enemy { extern data::ENTRYUNIT entry_karon; }
using enemy::entry_karon;
namespace enemy { extern data::ENTRYUNIT entry_killer_super; }
using enemy::entry_killer_super;
namespace enemy { extern data::ENTRYUNIT entry_mahorn_super; }
using enemy::entry_mahorn_super;
namespace enemy { extern data::ENTRYUNIT entry_mahorn_custom; }
using enemy::entry_mahorn_custom;
extern data::ENTRYUNIT entry_batten_satellite;
namespace boss { extern data::ENTRYUNIT entry_shadow_queen; }
using boss::entry_shadow_queen;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_1; }
using boss::entry_shadow_hand_1;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_2; }
using boss::entry_shadow_hand_2;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_small; }
using boss::entry_shadow_hand_small;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_1_muteki; }
using boss::entry_shadow_hand_1_muteki;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_2_muteki; }
using boss::entry_shadow_hand_2_muteki;
namespace boss { extern data::ENTRYUNIT entry_shadow_hand_small_muteki; }
using boss::entry_shadow_hand_small_muteki;
extern data::ENTRYUNIT entry_prince_mash;
namespace boss {
void bossRampellLasAddData();
}  // namespace boss
namespace enemy { extern data::ENTRYUNIT entry_togezo; }
using enemy::entry_togezo;
namespace enemy { extern data::ENTRYUNIT entry_chorobon; }
using enemy::entry_chorobon;
namespace enemy { extern data::BATTLEDATA kamecRed_data_table_sky[]; }
using enemy::kamecRed_data_table_sky;
namespace enemy { extern data::BATTLEDATA kamecWhite_data_table_sky[]; }
using enemy::kamecWhite_data_table_sky;
namespace enemy { extern data::BATTLEDATA kamecGreen_data_table_sky[]; }
using enemy::kamecGreen_data_table_sky;
namespace enemy { extern data::ENTRYUNIT entry_togenoko_ace; }
using enemy::entry_togenoko_ace;
namespace enemy { extern data::ENTRYUNIT entry_bubble; }
using enemy::entry_bubble;
namespace boss { extern data::ENTRYUNIT entry_claw; }
using boss::entry_claw;
/** The actors of the play (enemy::act_mario_entry). */
namespace enemy { extern data::ENTRYUNIT act_mario_entry[]; }
static data::ENTRYUNIT* const act_mario_actors = enemy::act_mario_entry;
namespace enemy { extern data::ENTRYUNIT entry_lecture_frankli; }
using enemy::entry_lecture_frankli;
#pragma GCC visibility pop
namespace boss { extern data::BATTLEDATA bossKanbu3_data_table2[]; }
using boss::bossKanbu3_data_table2;
namespace enemy { extern data::BATTLEDATA togezo_data_table[]; }
using enemy::togezo_data_table;
namespace enemy { extern data::BATTLEDATA met_data_table[]; }
using enemy::met_data_table;
namespace enemy { extern data::BATTLEDATA kamecRed_data_table[]; }
using enemy::kamecRed_data_table;
namespace enemy { extern data::BATTLEDATA kamecWhite_data_table[]; }
using enemy::kamecWhite_data_table;
namespace enemy { extern data::BATTLEDATA kamecGreen_data_table[]; }
using enemy::kamecGreen_data_table;
namespace enemy { extern data::BATTLEDATA togenokoAce_data_table[]; }
using enemy::togenokoAce_data_table;
namespace boss { extern data::BATTLEDATA bossRampell_data_table_fmario[]; }
using boss::bossRampell_data_table_fmario;
namespace enemy { extern data::BATTLEDATA btl_kamec_data_table[]; }
using enemy::btl_kamec_data_table;
namespace enemy { extern data::BATTLEDATA btl_kamec_data_table_bunsin[]; }
using enemy::btl_kamec_data_table_bunsin;
namespace enemy { extern data::BATTLEDATA togenokoNormal_data_table[]; }
using enemy::togenokoNormal_data_table;
namespace enemy { extern data::BATTLEDATA togenokoNormal_data_table_turn[]; }
using enemy::togenokoNormal_data_table_turn;
namespace enemy { extern data::BATTLEDATA togenokoNormal_data_table_guard[]; }
using enemy::togenokoNormal_data_table_guard;
namespace enemy { extern data::BATTLEDATA togezo_data_table_turn[]; }
using enemy::togezo_data_table_turn;
namespace enemy { extern data::BATTLEDATA togezo_data_table_guard[]; }
using enemy::togezo_data_table_guard;
namespace enemy { extern data::BATTLEDATA met_data_table_ceil[]; }
using enemy::met_data_table_ceil;
namespace enemy { extern data::BATTLEDATA togemet_data_table[]; }
using enemy::togemet_data_table;
namespace enemy { extern data::BATTLEDATA togemet_data_table_ceil[]; }
using enemy::togemet_data_table_ceil;
namespace enemy { extern data::BATTLEDATA crimson_met_data_table[]; }
using enemy::crimson_met_data_table;
namespace enemy { extern data::BATTLEDATA crimson_met_data_table_ceil[]; }
using enemy::crimson_met_data_table_ceil;
namespace enemy { extern data::BATTLEDATA crimson_togemet_data_table[]; }
using enemy::crimson_togemet_data_table;
namespace enemy { extern data::BATTLEDATA crimson_togemet_data_table_ceil[]; }
using enemy::crimson_togemet_data_table_ceil;
namespace enemy { extern data::BATTLEDATA kamecRed_data_table_bunsin[]; }
using enemy::kamecRed_data_table_bunsin;
namespace enemy { extern data::BATTLEDATA kamecWhite_data_table_bunsin[]; }
using enemy::kamecWhite_data_table_bunsin;
namespace enemy { extern data::BATTLEDATA kamecGreen_data_table_bunsin[]; }
using enemy::kamecGreen_data_table_bunsin;
namespace enemy { extern data::BATTLEDATA togenokoAce_data_table_turn[]; }
using enemy::togenokoAce_data_table_turn;
namespace enemy { extern data::BATTLEDATA togenokoAce_data_table_guard[]; }
using enemy::togenokoAce_data_table_guard;
}  // namespace unit

/** The partners' entries, by TransPartyId (see src/wld/fld/mobj/mobj.cpp). */
extern data::ENTRYUNIT g_PartyEntryUnits[PARTY_KEEP_MAX];

namespace data {

void AddMainUnitData() {
    AddEntryUnit("entry_koura", &unit::entry_koura);
    AddEntryUnit("partyBarrel_entry_bomzou", &unit::partyBarrel_entry_bomzou);
    AddBattleData("data_table_kuribo", unit::data_table_kuribo);
    AddEntryUnit("entry_npc_christine", &unit::entry_npc_christine);
    AddBattleData("nokonoko_data_table", unit::nokonoko_data_table);
    AddEntryUnit("entry_gesso_left_arm_entry_data", &unit::entry_gesso_left_arm_entry_data);
    AddEntryUnit("entry_gesso_right_arm_entry_data", &unit::entry_gesso_right_arm_entry_data);
    AddBattleData("btl_kamec_data_table", unit::btl_kamec_data_table);
    AddBattleData("btl_kamec_data_table_bunsin", unit::btl_kamec_data_table_bunsin);
    AddBattleData("btl_kamec_data_table_sky", unit::btl_kamec_data_table_sky);
    AddBattleData("btl_kamec_data_table_sky_bunsin", unit::btl_kamec_data_table_sky_bunsin);
    AddEntryUnit("btl_kamec_entry_kamec", &unit::btl_kamec_entry_kamec);
    AddBattleData("togenokoNormal_data_table", unit::togenokoNormal_data_table);
    AddBattleData("togenokoNormal_data_table_turn", unit::togenokoNormal_data_table_turn);
    AddBattleData("togenokoNormal_data_table_guard", unit::togenokoNormal_data_table_guard);
    AddEntryUnit("entry_togenoko", &unit::entry_togenoko);
    AddEntryUnit("entry_chorogun", &unit::entry_chorogun);
    AddUnitPartsFixData("chorobonGundan_parts", unit::chorobonGundan_parts);
    AddEntryUnit("entry_honenoko", &unit::entry_honenoko);
    AddEntryUnit("entry_barriern_satellite_normal", &unit::entry_barriern_satellite_normal);
    AddEntryUnit("entry_barriern_satellite_z", &unit::entry_barriern_satellite_z);
    AddEntryUnit("entry_barriern_satellite_custom", &unit::entry_barriern_satellite_custom);
    AddEntryUnit("entry_rocket_punch", &unit::entry_rocket_punch);
    AddEntryUnit("entry_rocket_punch_Mkii", &unit::entry_rocket_punch_Mkii);
    AddEntryUnit("entry_marilyn", &unit::entry_marilyn);
    AddEntryUnit("entry_majolyne", &unit::entry_majolyne);
    AddEntryUnit("entry_sambo", &unit::entry_sambo);
    AddEntryUnit("entry_sambo_mummy", &unit::entry_sambo_mummy);
    AddBattleData("togezo_data_table", unit::togezo_data_table);
    AddBattleData("togezo_data_table_turn", unit::togezo_data_table_turn);
    AddBattleData("togezo_data_table_guard", unit::togezo_data_table_guard);
    AddEntryUnit("entry_togezo", &unit::entry_togezo);
    AddEntryUnit("entry_togezo_hyper", &unit::entry_togezo_hyper);
    AddBattleData("bomhei_data_table_spark", unit::bomhei_data_table_spark);
    AddEntryUnit("entry_party_christine", &g_PartyEntryUnits[0]);
    AddEntryUnit("entry_party_yoshi", &g_PartyEntryUnits[2]);
    AddBattleData("met_data_table", unit::met_data_table);
    AddBattleData("met_data_table_ceil", unit::met_data_table_ceil);
    AddBattleData("togemet_data_table", unit::togemet_data_table);
    AddBattleData("togemet_data_table_ceil", unit::togemet_data_table_ceil);
    AddBattleData("crimson_met_data_table", unit::crimson_met_data_table);
    AddBattleData("crimson_met_data_table_ceil", unit::crimson_met_data_table_ceil);
    AddBattleData("crimson_togemet_data_table", unit::crimson_togemet_data_table);
    AddBattleData("crimson_togemet_data_table_ceil", unit::crimson_togemet_data_table_ceil);
    AddEntryUnit("entry_chorobon", &unit::entry_chorobon);
    AddBattleData("kamecRed_data_table", unit::kamecRed_data_table);
    AddBattleData("kamecRed_data_table_bunsin", unit::kamecRed_data_table_bunsin);
    AddBattleData("kamecRed_data_table_sky", unit::kamecRed_data_table_sky);
    AddBattleData("kamecRed_data_table_sky_bunsin", unit::kamecRed_data_table_sky_bunsin);
    AddEntryUnit("kamecRed_entry_kamec", &unit::kamecRed_entry_kamec);
    AddBattleData("kamecWhite_data_table", unit::kamecWhite_data_table);
    AddBattleData("kamecWhite_data_table_bunsin", unit::kamecWhite_data_table_bunsin);
    AddBattleData("kamecWhite_data_table_sky", unit::kamecWhite_data_table_sky);
    AddBattleData("kamecWhite_data_table_sky_bunsin", unit::kamecWhite_data_table_sky_bunsin);
    AddEntryUnit("kamecWhite_entry_kamec", &unit::kamecWhite_entry_kamec);
    AddBattleData("kamecGreen_data_table", unit::kamecGreen_data_table);
    AddBattleData("kamecGreen_data_table_bunsin", unit::kamecGreen_data_table_bunsin);
    AddBattleData("kamecGreen_data_table_sky", unit::kamecGreen_data_table_sky);
    AddBattleData("kamecGreen_data_table_sky_bunsin", unit::kamecGreen_data_table_sky_bunsin);
    AddEntryUnit("kamecGreen_entry_kamec", &unit::kamecGreen_entry_kamec);
    AddBattleData("togenokoAce_data_table", unit::togenokoAce_data_table);
    AddBattleData("togenokoAce_data_table_turn", unit::togenokoAce_data_table_turn);
    AddBattleData("togenokoAce_data_table_guard", unit::togenokoAce_data_table_guard);
    AddEntryUnit("entry_togenoko_ace", &unit::entry_togenoko_ace);
    AddEntryUnit("entry_kamec_obaba", &unit::entry_kamec_obaba);
    AddEntryUnit("entry_gullible_christine", &unit::entry_gullible_christine);
    AddEntryUnit("entry_gullible_nokotarou", &unit::entry_gullible_nokotarou);
    AddEntryUnit("entry_gullible_clauda", &unit::entry_gullible_clauda);
    AddEntryUnit("entry_gullible_yoshi", &unit::entry_gullible_yoshi);
    AddEntryUnit("entry_party_vivian", &g_PartyEntryUnits[4]);
    AddBattleData("bossRampell_data_table_fmario", unit::bossRampell_data_table_fmario);
    unit::boss::bossRampellLasAddData();
    AddEntryUnit("entry_bubble", &unit::entry_bubble);
    AddEntryUnit("entry_hermos", &unit::entry_hermos);
    AddEntryUnit("entry_phantom", &unit::entry_phantom);
    AddEntryUnit("entry_kenkyu", &unit::entry_kenkyu);
    AddEntryUnit("entry_group1", &unit::entry_group1);
    AddEntryUnit("entry_group2", &unit::entry_group2);
    AddEntryUnit("entry_group3", &unit::entry_group3);
    AddBattleData("bossKanbu3_data_table2", unit::bossKanbu3_data_table2);
    AddEntryUnit("entry_claw", &unit::entry_claw);
    AddEntryUnit("entry_rapier", &unit::entry_rapier);
    AddEntryUnit("entry_sword", &unit::entry_sword);
    AddEntryUnit("entry_saber", &unit::entry_saber);
    AddEntryUnit("entry_killer", &unit::entry_killer);
    AddEntryUnit("entry_boss_moamoa_tentacle_a", &unit::entry_boss_moamoa_tentacle_a);
    AddEntryUnit("entry_boss_moamoa_tentacle_b", &unit::entry_boss_moamoa_tentacle_b);
    AddEntryUnit("entry_boss_moamoa_tentacle_c", &unit::entry_boss_moamoa_tentacle_c);
    AddEntryUnit("entry_boss_moamoa_mouth", &unit::entry_boss_moamoa_mouth);
    AddEntryUnit("entry_karon", &unit::entry_karon);
    AddEntryUnit("entry_killer_super", &unit::entry_killer_super);
    AddEntryUnit("entry_mahorn_super", &unit::entry_mahorn_super);
    AddEntryUnit("entry_mahorn_custom", &unit::entry_mahorn_custom);
    AddEntryUnit("entry_batten_satellite", &unit::entry_batten_satellite);
    AddEntryUnit("entry_shadow_queen", &unit::entry_shadow_queen);
    AddEntryUnit("entry_shadow_hand_1", &unit::entry_shadow_hand_1);
    AddEntryUnit("entry_shadow_hand_2", &unit::entry_shadow_hand_2);
    AddEntryUnit("entry_shadow_hand_small", &unit::entry_shadow_hand_small);
    AddEntryUnit("entry_shadow_hand_1_muteki", &unit::entry_shadow_hand_1_muteki);
    AddEntryUnit("entry_shadow_hand_2_muteki", &unit::entry_shadow_hand_2_muteki);
    AddEntryUnit("entry_shadow_hand_small_muteki", &unit::entry_shadow_hand_small_muteki);
    AddEntryUnit("entry_prince_mash", &unit::entry_prince_mash);
    AddEntryUnit("act_clauda", &unit::act_mario_actors[0]);
    AddEntryUnit("act_teresa1", &unit::act_mario_actors[1]);
    AddEntryUnit("act_teresa2", &unit::act_mario_actors[2]);
    AddEntryUnit("act_atomic_teresa", &unit::act_mario_actors[3]);
    AddEntryUnit("act_kinopio1", &unit::act_mario_actors[4]);
    AddEntryUnit("act_kinopio2", &unit::act_mario_actors[5]);
    AddEntryUnit("act_kinopiko", &unit::act_mario_actors[6]);
    AddEntryUnit("act_christine", &unit::act_mario_actors[7]);
    AddEntryUnit("entry_lecture_frankli", &unit::entry_lecture_frankli);
}

}  // namespace data

}  // namespace btl
}  // namespace wld

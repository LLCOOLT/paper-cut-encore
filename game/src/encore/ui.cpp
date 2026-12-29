// The HUD's globals and tables.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "pouch/pouch.h"
#include "ui/hud/counter.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/monosiri.h"
#include "ui/hud/win_root.h"
#include "wld/btl/seq_command.h"

namespace wld {
namespace btl {
extern const char* g_SuperActionWeapons[16];
}  // namespace btl
}  // namespace wld

namespace ui {
namespace hud {

/** The draw function of the counter window (selector.cpp). */
void CounterDisp(CounterEntry* entry);

// The types of these three are selector.cpp's own declarations.
bool g_CounterReady;
CounterWork g_CounterWork;
s32 g_CounterSEWait;
CounterEntry* g_CounterEntries;

extern const CounterDesc s_CounterDesc = {2, 0, 8, {-250, -75, 150, 45}, 0xfff0f0f0, nullptr, CounterDisp};

extern const CaptionPlace g_CaptionPlaces[CAPTION_PLACE_COUNT] = {
    {"aaa_00", nullptr, nullptr}, {"aji_00", "Info_Place_aji01", "Info_Place_aji01"},
    {"aji_01", "Info_Place_aji01", "Info_Place_aji01"}, {"aji_02", "Info_Place_aji01", "Info_Place_aji01"},
    {"aji_03", "Info_Place_aji02", "Info_Place_aji02"}, {"aji_04", "Info_Place_aji02", "Info_Place_aji02"},
    {"aji_05", "Info_Place_aji03", "Info_Place_aji03"}, {"aji_06", "Info_Place_aji03", "Info_Place_aji03"},
    {"aji_07", "Info_Place_aji03", "Info_Place_aji03"}, {"aji_08", "Info_Place_aji03", "Info_Place_aji03"},
    {"aji_09", "Info_Place_aji03", "Info_Place_aji03"}, {"aji_10", "Info_Place_aji03", "Info_Place_aji03"},
    {"aji_11", "Info_Place_aji03", "Info_Place_aji03"}, {"aji_12", "Info_Place_aji04", "Info_Place_aji04"},
    {"aji_13", "Info_Place_aji04", "Info_Place_aji04"}, {"aji_14", "Info_Place_aji04", "Info_Place_aji04"},
    {"aji_15", "Info_Place_aji05", "Info_Place_aji05"}, {"aji_16", "Info_Place_aji05", "Info_Place_aji05"},
    {"aji_17", "Info_Place_aji05", "Info_Place_aji05"}, {"aji_18", "Info_Place_aji04", "Info_Place_aji04"},
    {"aji_19", "Info_Place_aji00", "Info_Place_aji00"}, {"bom_00", "Info_Place_bom00", "Info_Place_bom00"},
    {"bom_01", "Info_Place_bom01", "Info_Place_bom01"}, {"bom_02", "Info_Place_bom01", "Info_Place_bom01"},
    {"bom_03", "Info_Place_bom00", "Info_Place_bom00"}, {"bom_04", "Info_Place_bom00", "Info_Place_bom00"},
    {"dig_00", nullptr, nullptr}, {"dmo_00", nullptr, nullptr}, {"dou_00", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_01", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_02", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_03", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_04", "Info_Place_dou00", "Info_Place_dou00"},
    {"dou_05", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_06", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_07", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_08", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_09", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_10", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_11", "Info_Place_dou01", "Info_Place_dou01"}, {"dou_12", "Info_Place_dou01", "Info_Place_dou01"},
    {"dou_13", "Info_Place_dou01", "Info_Place_dou01"}, {"eki_00", "Info_Place_hom00", "Info_Place_hom00"},
    {"eki_01", "Info_Place_hom00", "Info_Place_hom00"},
    {"eki_02", "Info_Place_eki_machine", "Info_Place_eki_machine"},
    {"eki_03", "Info_Place_eki_deck", "Info_Place_eki_deck"}, {"eki_04", "Info_Place_eki_B", "Info_Place_eki_B"},
    {"eki_05", "Info_Place_eki_office", "Info_Place_eki_office"},
    {"eki_06", "Info_Place_eki_library", "Info_Place_eki_library"}, {"end_00", nullptr, nullptr},
    {"gon_00", "Info_Place_gon00", "Info_Place_gon00"}, {"gon_01", "Info_Place_gon00", "Info_Place_gon00"},
    {"gon_02", "Info_Place_gon01", "Info_Place_gon01"}, {"gon_03", "Info_Place_gon01", "Info_Place_gon01"},
    {"gon_04", "Info_Place_gon01", "Info_Place_gon01"},
    {"gon_05", "Info_Place_gon_staircase", "Info_Place_gon_staircase"},
    {"gon_06", "Info_Place_gon01", "Info_Place_gon01"}, {"gon_07", "Info_Place_gon01", "Info_Place_gon01"},
    {"gon_08", "Info_Place_gon02", "Info_Place_gon02"}, {"gon_09", "Info_Place_gon03", "Info_Place_gon03"},
    {"gon_10", "Info_Place_gon04", "Info_Place_gon04"}, {"gon_11", "Info_Place_gon05", "Info_Place_gon05"},
    {"gon_12", "Info_Place_gon03", "Info_Place_gon03"}, {"gon_13", "Info_Place_gon01", "Info_Place_gon01"},
    {"gor_00", "Info_Place_gor00", "Info_Place_gor00"}, {"gor_01", "Info_Place_gor00", "Info_Place_gor00"},
    {"gor_02", "Info_Place_gor02", "Info_Place_gor02"}, {"gor_03", "Info_Place_gor01", "Info_Place_gor01"},
    {"gor_04", "Info_Place_gor01", "Info_Place_gor01"}, {"gor_10", "Info_Place_gor00", "Info_Place_gor00"},
    {"gor_11", "Info_Place_gor00", "Info_Place_gor00"}, {"gor_12", "Info_Place_gor00", "Info_Place_gor00"},
    {"gra_00", "Info_Place_gra00", "Info_Place_gra00"}, {"gra_01", "Info_Place_gra00", "Info_Place_gra00"},
    {"gra_02", "Info_Place_gra00", "Info_Place_gra00"}, {"gra_03", "Info_Place_gra00", "Info_Place_gra00"},
    {"gra_04", "Info_Place_gra00", "Info_Place_gra00"}, {"gra_05", "Info_Place_gra00", "Info_Place_gra00"},
    {"gra_06", "Info_Place_jin00", "Info_Place_jin00"}, {"hei_00", "Info_Place_hei00", "Info_Place_hei00"},
    {"hei_01", "Info_Place_hei00", "Info_Place_hei00"}, {"hei_02", "Info_Place_stn00", "Info_Place_stn00"},
    {"hei_03", "Info_Place_stn01", "Info_Place_stn01"}, {"hei_04", "Info_Place_stn01", "Info_Place_stn01"},
    {"hei_05", "Info_Place_stn01", "Info_Place_stn01"}, {"hei_06", "Info_Place_stn01", "Info_Place_stn01"},
    {"hei_07", "Info_Place_stn01", "Info_Place_stn01"}, {"hei_08", "Info_Place_stn02", "Info_Place_stn02"},
    {"hei_09", "Info_Place_stn02", "Info_Place_stn02"}, {"hei_10", "Info_Place_stn02", "Info_Place_stn02"},
    {"hei_11", "Info_Place_stn02", "Info_Place_stn02"}, {"hei_12", "Info_Place_stn02", "Info_Place_stn02"},
    {"hei_13", "Info_Place_hei00", "Info_Place_hei00"}, {"hom_00", "Info_Place_hom00", "Info_Place_hom00"},
    {"hom_10", "Info_Place_hom00", "Info_Place_hom00"}, {"hom_11", "Info_Place_hom00", "Info_Place_hom00"},
    {"hom_12", "Info_Place_hom00", "Info_Place_hom00"}, {"jin_00", "Info_Place_jin00", "Info_Place_jin00"},
    {"jin_01", "Info_Place_jin_hallway", "Info_Place_jin_hallway"},
    {"jin_02", "Info_Place_jin_hallway", "Info_Place_jin_hallway"},
    {"jin_03", "Info_Place_jin00", "Info_Place_jin00"},
    {"jin_04", "Info_Place_jin_spiralstaircase", "Info_Place_jin_spiralstaircase"},
    {"jin_05", "Info_Place_jin00", "Info_Place_jin00"}, {"jin_06", "Info_Place_jin05", "Info_Place_jin05"},
    {"jin_07", "Info_Place_jin05", "Info_Place_jin05"}, {"jin_08", "Info_Place_jin05", "Info_Place_jin05"},
    {"jin_09", "Info_Place_jin04", "Info_Place_jin04"}, {"jin_10", "Info_Place_jin04", "Info_Place_jin04"},
    {"jin_11", "Info_Place_jin04", "Info_Place_jin04"}, {"jon", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_00", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_01", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_02", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_03", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_04", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_05", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_06", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_100", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_11", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_21", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_31", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_41", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_51", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_61", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_71", "Info_Place_jon00", "Info_Place_jon00"}, {"jon_81", "Info_Place_jon00", "Info_Place_jon00"},
    {"jon_91", "Info_Place_jon00", "Info_Place_jon00"}, {"kpa_00", nullptr, nullptr}, {"kpa_01", nullptr, nullptr},
    {"kpa_02", nullptr, nullptr}, {"kpa_03", nullptr, nullptr}, {"kpa_04", nullptr, nullptr},
    {"kpa_05", nullptr, nullptr}, {"kpa_06", nullptr, nullptr}, {"kpa_07", nullptr, nullptr},
    {"las_00", "Info_Place_las00", "Info_Place_las00"}, {"las_01", "Info_Place_las00", "Info_Place_las00"},
    {"las_02", "Info_Place_las01", "Info_Place_las01"}, {"las_03", "Info_Place_las02", "Info_Place_las02"},
    {"las_04", "Info_Place_las02", "Info_Place_las02"}, {"las_05", "Info_Place_las02", "Info_Place_las02"},
    {"las_06", "Info_Place_las02", "Info_Place_las02"}, {"las_07", "Info_Place_las03", "Info_Place_las03"},
    {"las_08", "Info_Place_las03", "Info_Place_las03"},
    {"las_09", "Info_Place_las03_garden", "Info_Place_las03_garden"},
    {"las_10", "Info_Place_las_tower01", "Info_Place_las_tower01"},
    {"las_11", "Info_Place_las_tower01", "Info_Place_las_tower01"},
    {"las_12", "Info_Place_las_tower01", "Info_Place_las_tower01"},
    {"las_13", "Info_Place_las_tower01", "Info_Place_las_tower01"},
    {"las_14", "Info_Place_las_tower01", "Info_Place_las_tower01"},
    {"las_15", "Info_Place_las_tower02", "Info_Place_las_tower02"},
    {"las_16", "Info_Place_las_tower02", "Info_Place_las_tower02"},
    {"las_17", "Info_Place_las_tower02", "Info_Place_las_tower02"},
    {"las_18", "Info_Place_las_tower02", "Info_Place_las_tower02"},
    {"las_19", "Info_Place_las_secret1", "Info_Place_las_secret1"},
    {"las_20", "Info_Place_las_gear1", "Info_Place_las_gear1"},
    {"las_21", "Info_Place_las_secret2", "Info_Place_las_secret2"},
    {"las_22", "Info_Place_las_gear2", "Info_Place_las_gear2"},
    {"las_23", "Info_Place_las_secret3", "Info_Place_las_secret3"},
    {"las_24", "Info_Place_las_gear3", "Info_Place_las_gear3"},
    {"las_25", "Info_Place_las_secret4", "Info_Place_las_secret4"},
    {"las_26", "Info_Place_las03", "Info_Place_las03"},
    {"las_27", "Info_Place_las_anteroom", "Info_Place_las_anteroom"},
    {"las_28", "Info_Place_las_throne", "Info_Place_las_throne"},
    {"las_29", "Info_Place_las_coffin", "Info_Place_las_coffin"},
    {"las_30", "Info_Place_las_deepest", "Info_Place_las_deepest"},
    {"moo_00", "Info_Place_moo00", "Info_Place_moo00"}, {"moo_01", "Info_Place_moo00", "Info_Place_moo00"},
    {"moo_02", "Info_Place_moo00", "Info_Place_moo00"}, {"moo_03", "Info_Place_moo00", "Info_Place_moo00"},
    {"moo_04", "Info_Place_moo00", "Info_Place_moo00"}, {"moo_05", "Info_Place_moo00", "Info_Place_moo00"},
    {"moo_06", "Info_Place_moo00", "Info_Place_moo00"}, {"moo_07", "Info_Place_moo00", "Info_Place_moo00"},
    {"mri_00", "Info_Place_mri00", "Info_Place_mri00"}, {"mri_01", "Info_Place_mri01", "Info_Place_mri01"},
    {"mri_02", "Info_Place_mri02", "Info_Place_mri02"}, {"mri_03", "Info_Place_mri04", "Info_Place_mri04"},
    {"mri_04", "Info_Place_mri04", "Info_Place_mri04"}, {"mri_05", "Info_Place_mri01", "Info_Place_mri01"},
    {"mri_06", "Info_Place_mri06", "Info_Place_mri06"}, {"mri_07", "Info_Place_mri06", "Info_Place_mri06"},
    {"mri_08", "Info_Place_mri06", "Info_Place_mri06"}, {"mri_09", "Info_Place_mri06", "Info_Place_mri06"},
    {"mri_10", "Info_Place_mri06", "Info_Place_mri06"}, {"mri_11", "Info_Place_mri06", "Info_Place_mri06"},
    {"mri_12", "Info_Place_mri06", "Info_Place_mri06"}, {"mri_13", "Info_Place_mri09", "Info_Place_mri09"},
    {"mri_14", "Info_Place_mri09", "Info_Place_mri09"}, {"mri_15", "Info_Place_mri06", "Info_Place_mri06"},
    {"mri_16", "Info_Place_mri07", "Info_Place_mri07"}, {"mri_17", "Info_Place_mri06", "Info_Place_mri06"},
    {"mri_18", "Info_Place_mri08", "Info_Place_mri08"}, {"mri_19", "Info_Place_mri05", "Info_Place_mri05"},
    {"mri_20", "Info_Place_mri03", "Info_Place_mri03"}, {"muj_00", "Info_Place_muj00", "Info_Place_muj00"},
    {"muj_01", "Info_Place_muj00", "Info_Place_muj00"}, {"muj_02", "Info_Place_muj00", "Info_Place_muj00"},
    {"muj_03", "Info_Place_muj00", "Info_Place_muj00"}, {"muj_04", "Info_Place_muj00", "Info_Place_muj00"},
    {"muj_05", "Info_Place_muj00", "Info_Place_muj00"}, {"muj_10", "Info_Place_dou01", "Info_Place_dou01"},
    {"muj_11", "Info_Place_muj01", "Info_Place_muj01"}, {"muj_12", "Info_Place_muj01", "Info_Place_muj01"},
    {"muj_20", nullptr, nullptr}, {"muj_21", nullptr, nullptr}, {"nok_00", "Info_Place_nok00", "Info_Place_nok00"},
    {"nok_01", "Info_Place_nok00", "Info_Place_nok00"}, {"pik_00", "Info_Place_pik00", "Info_Place_pik00"},
    {"pik_01", "Info_Place_pik00", "Info_Place_pik00"}, {"pik_02", "Info_Place_sin00", "Info_Place_sin00"},
    {"pik_03", "Info_Place_sin00", "Info_Place_sin00"}, {"pik_04", "Info_Place_pik00", "Info_Place_pik00"},
    {"rsh_00", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_01", "Info_Place_rsh01", "Info_Place_rsh01"}, {"rsh_02", "Info_Place_rsh02", "Info_Place_rsh02"},
    {"rsh_03", "Info_Place_rsh03", "Info_Place_rsh03"}, {"rsh_04", "Info_Place_rsh04", "Info_Place_rsh04"},
    {"rsh_05", "Info_Place_rsh_freight", "Info_Place_rsh_freight"},
    {"rsh_06", "Info_Place_rsh_roof", "Info_Place_rsh_roof"},
    {"rsh_07", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_08", "Info_Place_rsh_freight", "Info_Place_rsh_freight"},
    {"rsh_00_a", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_01_a", "Info_Place_rsh01", "Info_Place_rsh01"}, {"rsh_02_a", "Info_Place_rsh02", "Info_Place_rsh02"},
    {"rsh_03_a", "Info_Place_rsh03", "Info_Place_rsh03"}, {"rsh_04_a", "Info_Place_rsh04", "Info_Place_rsh04"},
    {"rsh_05_a", "Info_Place_rsh_freight", "Info_Place_rsh_freight"},
    {"rsh_06_a", "Info_Place_rsh_roof", "Info_Place_rsh_roof"},
    {"rsh_07_a", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_08_a", "Info_Place_rsh_freight", "Info_Place_rsh_freight"},
    {"rsh_00_b", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_01_b", "Info_Place_rsh01", "Info_Place_rsh01"}, {"rsh_02_b", "Info_Place_rsh02", "Info_Place_rsh02"},
    {"rsh_03_b", "Info_Place_rsh03", "Info_Place_rsh03"}, {"rsh_04_b", "Info_Place_rsh04", "Info_Place_rsh04"},
    {"rsh_07_b", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_00_c", "Info_Place_rsh_driver", "Info_Place_rsh_driver"},
    {"rsh_01_c", "Info_Place_rsh01", "Info_Place_rsh01"}, {"rsh_02_c", "Info_Place_rsh02", "Info_Place_rsh02"},
    {"rsh_03_c", "Info_Place_rsh03", "Info_Place_rsh03"}, {"rsh_04_c", "Info_Place_rsh04", "Info_Place_rsh04"},
    {"rsh_07_c", "Info_Place_rsh_driver", "Info_Place_rsh_driver"}, {"sys_00", nullptr, nullptr},
    {"sys_01", nullptr, nullptr}, {"tik_00", "Info_Place_tik00", "Info_Place_tik00"},
    {"tik_01", "Info_Place_tik00", "Info_Place_tik00"}, {"tik_02", "Info_Place_tik00", "Info_Place_tik00"},
    {"tik_03", "Info_Place_tik02", "Info_Place_tik02"}, {"tik_04", "Info_Place_tik02", "Info_Place_tik02"},
    {"tik_05", "Info_Place_tik02", "Info_Place_tik02"}, {"tik_06", "Info_Place_tik02", "Info_Place_tik02"},
    {"tik_07", "Info_Place_tik00", "Info_Place_tik00"}, {"tik_08", "Info_Place_tik00", "Info_Place_tik00"},
    {"tik_11", "Info_Place_tik00", "Info_Place_tik00"}, {"tik_12", "Info_Place_tik00", "Info_Place_tik00"},
    {"tik_13", "Info_Place_tik00", "Info_Place_tik00"}, {"tik_15", "Info_Place_tik01", "Info_Place_tik01"},
    {"tik_16", "Info_Place_tik01", "Info_Place_tik01"}, {"tik_17", "Info_Place_tik01", "Info_Place_tik01"},
    {"tik_18", "Info_Place_tik01", "Info_Place_tik01"}, {"tik_19", "Info_Place_tik02", "Info_Place_tik02"},
    {"tik_20", "Info_Place_tik01", "Info_Place_tik01"}, {"tik_21", "Info_Place_tik01", "Info_Place_tik01"},
    {"tik_22", "Info_Place_tik01", "Info_Place_tik01"}, {"tou_00", "Info_Place_tou00", "Info_Place_tou00"},
    {"tou_01", "Info_Place_tou00", "Info_Place_tou00"}, {"tou_02", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_03", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_04", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_05", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_06", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_07", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_08", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_09", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_10", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_11", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_12", "Info_Place_tou01", "Info_Place_tou01"},
    {"tou_13", "Info_Place_tou01", "Info_Place_tou01"}, {"tou_20", "Info_Place_tou00", "Info_Place_tou00"},
    {"tou_main", "Info_Place_tou00", "Info_Place_tou00"}, {"usu_00", "Info_Place_usu00", "Info_Place_usu00"},
    {"usu_01", "Info_Place_usu00", "Info_Place_usu00"}, {"win_00", "Info_Place_win00", "Info_Place_win00"},
    {"win_01", "Info_Place_win00", "Info_Place_win00"}, {"win_02", "Info_Place_win00", "Info_Place_win00"},
    {"win_03", "Info_Place_win00", "Info_Place_win00"}, {"win_04", "Info_Place_hou00", "Info_Place_hou00"},
    {"win_05", "Info_Place_hou00", "Info_Place_hou00"}, {"win_06", "Info_Place_win00", "Info_Place_win00"},
    {"yuu_00", nullptr, nullptr}, {"yuu_01", nullptr, nullptr}, {"yuu_02", nullptr, nullptr},
    {"yuu_03", nullptr, nullptr},
};

extern const MonosiriMapArea g_MonosiriMapAreas[] = {
    {"tou_01", "uro"}, {"hei_02", "stnroad"}, {"hei_03", "stn"}, {"hei_04", "stn"}, {"hei_05", "stn"},
    {"hei_06", "stn"}, {"hei_07", "stn"}, {"hei_08", "stn"}, {"hei_09", "stn"}, {"hei_10", "stn"},
    {"hei_11", "stn"}, {"hei_12", "stn"}, {"pik_02", "sin"}, {"pik_03", "sin"}, {"bom_00", "bom1"},
    {"bom_03", "bom1"}, {"bom_04", "bom1"},
};

extern const MonosiriPlace g_MonosiriPlaces[] = {
    {nullptr, nullptr}, {"gor", "menu_monosiri_gor"}, {"tik", "menu_monosiri_tik"}, {"gon", "menu_monosiri_gon"},
    {"hei", "menu_monosiri_hei"}, {"nok", "menu_monosiri_nok"}, {"stn", "menu_monosiri_stn"},
    {"stnroad", "menu_monosiri_stnroad"}, {"win", "menu_monosiri_win"}, {"hou", "menu_monosiri_hou"},
    {"mri", "menu_monosiri_mri"}, {"uro", "menu_monosiri_uro"}, {"tou", "menu_monosiri_tou"},
    {"usu", "menu_monosiri_usu"}, {"gra", "menu_monosiri_gra"}, {"jin", "menu_monosiri_jin"},
    {"muj", "menu_monosiri_muj"}, {"dou", "menu_monosiri_dou"}, {"rsh", "menu_monosiri_rsh"},
    {"hom", "menu_monosiri_hom"}, {"eki", "menu_monosiri_eki"}, {"pik", "menu_monosiri_pik"},
    {"sin", "menu_monosiri_sin"}, {"bom1", "menu_monosiri_bom1"}, {"bom", "menu_monosiri_bom"},
    {"moo", "menu_monosiri_moo"}, {"aji", "menu_monosiri_aji"}, {"las", "menu_monosiri_las"},
    {"jon", "menu_monosiri_shiga"},
};

// The original's entries also hold a message label and a pointer in the bytes the type leaves unnamed.
UseItemParty g_UseItemParties[7] = {
    {1, "name_party0"}, {2, "name_party1"}, {5, "name_party4"}, {4, "name_party3_naming"}, {6, "name_party5"},
    {3, "name_party2"}, {7, "name_party6"},
};

// The unnamed bytes of the original's entries are left zero: no code reads them.
extern const WinMarioCursor g_WinMarioCursors[] = {
    {1, "Txt_Lv", {}, nullptr, "msg_menu_mario_lv", {0x10, 0x11, 0x0b, 0x01}},
    {1, "Lct_C_Rank", {}, nullptr, "msg_menu_mario_star_r", {0x90, 0x04, 0x11, 0x0b}},
    {1, "Lct_Rank", {}, "ITEM_KEY_HAMMER_LV1", nullptr, {0x01, 0x03, 0x0b, 0x07}},
    {1, "Lct_Rank", {}, "ITEM_KEY_BOOTS_LV1", nullptr, {0x02, 0x04, 0x0b, 0x08}},
    {2, "Lct_C_Hp", {}, nullptr, "msg_menu_mario_hp", {0x01, 0x05, 0x11, 0x12}},
    {3, "Lct_C_Fp", {}, nullptr, "msg_menu_mario_fp", {0x04, 0x06, 0x11, 0x13}},
    {4, "Lct_C_Bp", {}, nullptr, "msg_menu_mario_bp", {0x05, 0x0d, 0x11, 0x14}},
    {1, "Lct_Rank", {}, "ITEM_KEY_SLIT", "msg_slit", {0x09, 0x0a, 0x02, 0x09}},
    {1, "Lct_Rank", {}, "ITEM_KEY_PLANE", "msg_plane", {0x0a, 0x04, 0x03, 0x0a}},
    {1, "Lct_Rank", {}, "ITEM_KEY_SHIP", "msg_ship", {0x00, 0x07, 0x00, 0x0b}},
    {1, "Lct_Rank", {}, "ITEM_KEY_ROLL", "msg_roll", {0x07, 0x08, 0x08, 0x12}},
    {9, "Lct_C_SpSkill", {}, nullptr, "msg_menu_star_power", {0x99, 0x12, 0x01, 0x91}},
    {1, "Lct_Sp_Skill1", {}, nullptr, "msg_menu_mario_waza", {0x0b, 0x0b, 0x05, 0x05}},
    {5, "Lct_C_StarPoint", {}, nullptr, "msg_menu_mario_star_p", {0x11, 0x0e, 0x96, 0x16}},
    {6, "Lct_C_Coin", {}, nullptr, "msg_menu_mario_coin", {0x0d, 0x0f, 0x97, 0x17}},
    {7, "Lct_C_StarPiece", {}, nullptr, "msg_menu_mario_kakera", {0x0e, 0x10, 0x98, 0x18}},
    {8, "Lct_C_Shine", {}, nullptr, "msg_menu_mario_scoin", {0x0f, 0x81, 0x99, 0x19}},
    {0, "Lct_Btn/Lct_C_", {}, nullptr, "msg_menu_mario_lv", {0x06, 0x0d, 0x94, 0x06}},
    {0, "Lct_Sp_Skill1/Lct_C_", {}, nullptr, "msg_genkigenki", {0x0b, 0x13, 0x04, 0x91}},
    {0, "Lct_Sp_Skill2/Lct_C_", {}, nullptr, "msg_dekkaku_dokkan", {0x12, 0x14, 0x05, 0x91}},
    {0, "Lct_Sp_Skill3/Lct_C_", {}, nullptr, "msg_bakugame", {0x13, 0x15, 0x06, 0x91}},
    {0, "Lct_Sp_Skill4/Lct_C_", {}, nullptr, "msg_mukimuki_body", {0x14, 0x16, 0x06, 0x91}},
    {0, "Lct_Sp_Skill5/Lct_C_", {}, nullptr, "msg_scissor", {0x15, 0x17, 0x0d, 0x8d}},
    {0, "Lct_Sp_Skill6/Lct_C_", {}, nullptr, "msg_super_genki", {0x16, 0x18, 0x0e, 0x8e}},
    {0, "Lct_Sp_Skill7/Lct_C_", {}, nullptr, "msg_sukkari_sukkiri", {0x17, 0x19, 0x0f, 0x8f}},
    {0, "Lct_Sp_Skill8/Lct_C_", {}, nullptr, "msg_zubastar", {0x18, 0x8b, 0x10, 0x90}},
};

// The special moves are the first half of the battle's table of them.
const char* (&g_MarioSkillWeapons)[WIN_MARIO_SKILL_COUNT] =
    reinterpret_cast<const char* (&)[WIN_MARIO_SKILL_COUNT]>(wld::btl::g_SuperActionWeapons);

}  // namespace hud
}  // namespace ui

namespace pouch {

// The coins' cap flag is the status bar's own.
bool& g_CoinOverflow = ui::hud::g_StatusWork.coinMaxed;

}  // namespace pouch

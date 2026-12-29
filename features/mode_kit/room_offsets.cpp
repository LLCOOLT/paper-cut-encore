// Where a place of the GameCube version is in this game. Lengths are a tenth of that version's, and most rooms were moved
// as well when they were built anew: the game's own scripts add an offset to every place they took over ("OFFSET_gor_01").
// The table holds those. The rooms whose scripts need none were compared by their floors and walls, to about half a unit.
// A room that isn't listed stands where it stood.
#include "kit.h"
#include "mods/new_rooms.h"

namespace pce {
namespace modes {
namespace {

const f32 UNITS = 10.0f;

const struct Offset {
    const char* map;
    f32 x, y, z;
} OFFSETS[] = {
    {"aji_00", 24.0f, 0.0f, 0.0f}, {"aji_01", 94.0f, -300.0f, 0.0f}, {"aji_02", 14.0f, -1.0f, 0.0f},
    {"aji_03", -23.5f, 0.0f, 0.0f}, {"aji_04", 14.0f, 0.0f, 0.0f}, {"aji_05", -23.0f, -1.0f, 0.0f},
    {"aji_06", 0.0f, 0.0f, -9.5f}, {"aji_07", 0.0f, 0.0f, -9.0f}, {"aji_08", 0.0f, 0.0f, -9.5f},
    {"aji_09", 0.0f, 0.0f, -9.0f}, {"aji_10", 34.0f, 0.0f, 0.0f}, {"aji_11", 14.0f, 0.0f, 0.0f},
    {"aji_12", -34.0f, -1.0f, 0.0f}, {"aji_13", 64.0f, 0.0f, -10.0f}, {"aji_14", 44.0f, 0.0f, 0.0f},
    {"aji_15", -6.0f, 0.0f, 0.0f}, {"aji_16", -14.0f, 0.0f, 0.0f}, {"aji_17", 14.0f, 0.0f, 0.0f},
    {"aji_18", 8.5f, 0.0f, 0.0f}, {"aji_19", 44.0f, -1.0f, 0.0f}, {"bom_00", 17.5f, -0.5f, 0.0f},
    {"bom_01", 44.5f, 0.0f, 0.0f}, {"bom_02", 44.5f, 0.0f, 0.0f}, {"bom_03", 54.0f, 0.0f, 0.0f},
    {"bom_04", 54.0f, 0.0f, -1.0f}, {"dou_00", 18.5f, 0.0f, 0.0f}, {"dou_01", 10.5f, -80.0f, 0.0f},
    {"dou_02", 54.5f, -2.5f, 0.0f}, {"dou_03", 45.0f, -5.0f, 10.0f}, {"dou_04", -14.5f, -1.0f, 0.0f},
    {"dou_05", 4.5f, 0.0f, 0.0f}, {"dou_06", 3.5f, 0.0f, 0.0f}, {"dou_07", -10.5f, 0.0f, -10.0f},
    {"dou_08", -54.5f, -6.0f, 0.0f}, {"dou_09", -54.5f, -5.0f, 10.0f}, {"dou_10", 5.0f, -5.0f, 10.5f},
    {"dou_11", -40.0f, -1.5f, 0.0f}, {"dou_12", 45.0f, -5.0f, 10.0f}, {"dou_13", -54.0f, -5.0f, 0.0f},
    {"eki_00", 17.5f, 0.0f, -4.0f}, {"eki_01", 34.5f, 0.0f, -3.5f}, {"eki_02", 48.5f, 1.5f, -4.5f},
    {"eki_03", 55.0f, -38.0f, 8.5f}, {"eki_04", -32.0f, -78.0f, 4.5f}, {"eki_05", -10.5f, 0.0f, 4.0f},
    {"eki_06", -24.0f, 0.0f, -5.0f}, {"end_00", 0.0f, 16.5f, 60.5f}, {"gon_00", 16.0f, 0.0f, 0.0f},
    {"gon_01", 32.0f, 0.0f, 0.0f}, {"gon_02", 55.0f, 0.0f, 0.0f}, {"gon_03", 35.0f, 0.0f, 0.0f},
    {"gon_04", 55.0f, 0.0f, 0.0f}, {"gon_05", 20.0f, 0.0f, 0.0f}, {"gon_06", 55.5f, 0.0f, 0.0f},
    {"gon_07", 35.0f, 0.0f, 0.0f}, {"gon_08", -20.0f, 0.0f, 0.0f}, {"gon_09", 55.0f, 0.0f, 0.0f},
    {"gon_10", -117.0f, 0.0f, 0.0f}, {"gon_11", 52.0f, -1.0f, 0.0f}, {"gon_12", -14.75f, 0.0f, 0.0f},
    {"gon_13", 15.0f, 0.0f, 1.0f}, {"gor_00", 0.0f, -1.5f, -22.5f}, {"gor_01", 0.0f, 0.0f, -55.0f},
    {"gor_02", 52.5f, 0.0f, 0.0f}, {"gor_03", -52.5f, 0.5f, -5.0f}, {"gor_04", -14.0f, 0.0f, -14.5f},
    {"gra_00", 24.5f, 0.0f, 0.0f}, {"gra_01", 54.5f, 0.0f, 0.0f}, {"gra_02", 34.5f, 0.0f, 0.0f},
    {"gra_03", -44.5f, 0.0f, 0.0f}, {"gra_04", -44.5f, 0.0f, 0.0f}, {"gra_05", 74.5f, 0.0f, 0.0f},
    {"gra_06", 31.0f, 0.0f, -32.0f}, {"hei_00", 31.0f, -7.5f, 0.0f}, {"hei_01", 55.0f, 0.0f, 1.0f},
    {"hei_02", 75.0f, -5.0f, 0.0f}, {"hei_03", 13.0f, 0.0f, 0.0f}, {"hei_04", 43.0f, 0.0f, 0.0f},
    {"hei_05", 13.0f, 0.0f, 0.0f}, {"hei_06", 41.5f, 0.0f, 0.0f}, {"hei_07", 14.0f, 0.0f, 0.0f},
    {"hei_08", -20.0f, 1.5f, 0.0f}, {"hei_09", -45.0f, 1.5f, 0.0f}, {"hei_10", 0.0f, 1.5f, 0.0f},
    {"hei_11", 45.0f, 1.5f, 0.0f}, {"hei_12", 20.0f, 1.5f, 0.0f}, {"hei_13", 55.0f, 0.0f, 0.0f},
    {"hom_00", 81.0f, -8.0f, -12.5f}, {"hom_11", 3.5f, 0.0f, 0.0f}, {"hom_12", 3.5f, 0.0f, 0.0f},
    {"jin_00", 53.5f, 0.0f, 0.0f}, {"jin_01", 46.5f, 0.0f, 1.5f}, {"jin_02", 46.5f, 0.0f, -1.5f},
    {"jin_03", -12.5f, 0.0f, 26.0f}, {"jin_04", -0.5f, 0.0f, -12.0f}, {"jin_05", -1.0f, 0.0f, -13.0f},
    {"jin_07", -24.0f, 0.0f, -5.5f}, {"jin_08", -14.5f, 0.0f, 4.0f}, {"jin_10", 7.5f, 0.0f, 0.0f},
    {"jin_11", 0.0f, 0.0f, -8.0f}, {"jon_06", 30.0f, 0.0f, 0.0f}, {"kpa_01", 65.0f, 0.0f, 0.0f},
    {"kpa_02", 145.0f, 0.0f, 0.0f}, {"kpa_03", 140.0f, 0.14f, 0.0f}, {"kpa_04", 40.0f, 0.0f, 0.0f},
    {"kpa_05", 150.0f, -15.0f, 0.0f}, {"kpa_06", 40.0f, 0.0f, 0.0f}, {"las_00", 34.5f, -1.0f, 0.0f},
    {"las_01", 70.0f, -51.5f, 0.0f}, {"las_02", 54.0f, -41.5f, 10.0f}, {"las_03", 54.0f, 0.0f, -1.0f},
    {"las_04", 94.0f, -8.0f, 0.0f}, {"las_05", 54.0f, 0.0f, 0.0f}, {"las_06", 54.0f, -41.5f, 10.0f},
    {"las_07", 34.0f, 0.0f, -1.0f}, {"las_08", 34.0f, 0.0f, 0.0f}, {"las_09", 94.0f, 0.0f, 0.0f},
    {"las_10", 0.0f, 0.0f, -35.0f}, {"las_11", -24.0f, 0.0f, 0.0f}, {"las_12", 24.0f, 0.0f, 0.0f},
    {"las_13", -24.0f, 0.0f, 0.0f}, {"las_14", 24.0f, 0.0f, 0.0f}, {"las_15", -23.5f, 0.0f, 0.0f},
    {"las_16", 24.0f, 0.0f, 0.0f}, {"las_17", -24.0f, 0.0f, 0.0f}, {"las_18", 23.5f, 0.0f, 0.0f},
    {"las_19", 64.0f, 0.0f, 0.0f}, {"las_20", 43.5f, 28.5f, -7.5f}, {"las_21", 64.0f, 0.0f, 0.0f},
    {"las_22", -53.5f, 50.0f, -7.5f}, {"las_23", 64.0f, 0.0f, 0.0f}, {"las_24", 64.0f, -10.0f, 0.0f},
    {"las_25", 64.0f, 0.0f, 0.0f}, {"las_26", 50.0f, 0.0f, 0.0f}, {"las_27", 54.0f, 0.0f, 0.0f},
    {"las_28", 54.0f, 12.5f, 0.0f}, {"las_29", 34.0f, 0.0f, 0.0f}, {"las_30", 114.0f, -80.0f, 0.0f},
    {"moo_00", 54.5f, 0.0f, 0.0f}, {"moo_01", 54.0f, 0.0f, 0.0f}, {"moo_02", 54.0f, 0.0f, 0.0f},
    {"moo_05", 54.5f, 0.0f, 0.0f}, {"moo_06", 54.5f, 0.0f, 0.0f}, {"moo_07", 55.0f, 0.0f, 0.0f},
    {"mri_00", 65.0f, 0.0f, 0.0f}, {"mri_01", 33.0f, 0.0f, -4.0f}, {"mri_02", 24.6f, 0.0f, 2.5f},
    {"mri_03", -24.0f, 0.0f, -1.0f}, {"mri_04", -15.0f, 0.0f, 0.0f}, {"mri_05", 21.0f, 14.0f, 13.0f},
    {"mri_06", -30.0f, 0.0f, 12.0f}, {"mri_07", -25.0f, 0.0f, 0.0f}, {"mri_08", 34.5f, 0.0f, 4.0f},
    {"mri_09", 27.0f, -10.0f, -7.7f}, {"mri_10", 11.5f, 0.0f, -10.0f}, {"mri_11", -34.5f, 0.0f, 4.5f},
    {"mri_12", -14.0f, 0.0f, 0.0f}, {"mri_13", 33.0f, 0.0f, -0.7f}, {"mri_14", 35.0f, 0.0f, 0.0f},
    {"mri_15", -3.5f, 0.0f, -2.5f}, {"mri_16", 25.0f, -8.0f, 12.5f}, {"mri_17", 14.0f, 0.0f, 0.0f},
    {"mri_18", 25.0f, 9.0f, 12.5f}, {"mri_19", -33.0f, -11.0f, 11.5f}, {"mri_20", -23.0f, 32.0f, 13.0f},
    {"muj_00", -141.0f, -3.5f, 0.0f}, {"muj_01", 44.5f, 0.0f, 0.0f}, {"muj_02", 55.0f, 0.0f, 0.0f},
    {"muj_03", 55.0f, 0.0f, 0.0f}, {"muj_04", 47.0f, -15.0f, 0.0f}, {"muj_05", 55.0f, -2.5f, 0.0f},
    {"muj_10", 45.0f, -2.5f, 0.0f}, {"muj_11", 4.5f, 0.0f, 1.0f}, {"muj_12", 13.0f, 0.0f, 0.0f},
    {"nok_00", 45.0f, 0.0f, 0.0f}, {"nok_01", 45.0f, 0.0f, 0.0f}, {"pik_00", 22.0f, -6.0f, 32.0f},
    {"pik_01", 31.5f, 0.5f, 31.5f}, {"pik_02", 0.0f, 0.0f, -57.0f}, {"pik_03", 0.0f, 0.0f, -57.0f},
    {"pik_04", 31.5f, 0.0f, 31.5f}, {"rsh_00", 20.0f, 0.0f, 10.0f}, {"rsh_01", 35.0f, 0.0f, 10.5f},
    {"rsh_02", 35.0f, 0.0f, 10.0f}, {"rsh_03", -44.5f, 0.0f, 10.0f}, {"rsh_04", -35.0f, 0.0f, 10.0f},
    {"rsh_05", -24.0f, 0.0f, 10.0f}, {"rsh_06", 190.0f, -14.0f, 2.0f}, {"rsh_07", -20.0f, 0.0f, 10.0f},
    {"tik_00", -54.5f, 0.0f, -5.0f}, {"tik_01", 40.0f, -7.5f, 12.5f}, {"tik_02", 54.5f, 0.0f, -5.0f},
    {"tik_03", -2.0f, 15.0f, -3.5f}, {"tik_04", 34.5f, -2.5f, 13.0f}, {"tik_05", -54.5f, -8.0f, -3.0f},
    {"tik_06", -24.5f, 0.0f, 0.0f}, {"tik_07", -9.5f, -10.0f, -1.0f}, {"tik_08", 2.0f, 0.0f, -9.0f},
    {"tik_11", 4.5f, 0.0f, -9.5f}, {"tik_12", -7.5f, 0.0f, 0.0f}, {"tik_13", -7.5f, 0.0f, -1.0f},
    {"tik_15", 40.5f, -12.5f, 12.5f}, {"tik_18", -40.5f, -12.5f, 12.5f}, {"tik_19", -9.0f, 0.0f, -4.5f},
    {"tik_20", -14.5f, 0.0f, 0.0f}, {"tik_21", 14.0f, 0.0f, -10.0f}, {"tou_01", 0.0f, 0.0f, -40.0f},
    {"tou_02", 0.0f, 0.0f, -14.5f}, {"tou_03", 0.0f, 0.0f, -44.0f}, {"tou_04", -55.0f, 0.0f, -49.0f},
    {"tou_05", 0.0f, 0.0f, 8.5f}, {"tou_06", 0.0f, 0.0f, 8.5f}, {"tou_07", 0.0f, 0.0f, 8.5f},
    {"tou_08", 0.0f, 0.0f, 8.5f}, {"tou_09", 0.0f, 0.0f, 8.0f}, {"tou_10", 0.0f, 0.0f, 8.5f},
    {"tou_11", 0.0f, 0.0f, 8.5f}, {"tou_12", 13.5f, 0.0f, 1.0f}, {"tou_13", 13.5f, 0.0f, 0.0f},
    {"usu_00", 25.0f, 0.0f, -13.0f}, {"usu_01", 44.5f, 0.0f, 0.0f}, {"win_00", 75.0f, 0.0f, 0.0f},
    {"win_01", 45.0f, 0.0f, 0.0f}, {"win_02", 45.0f, 0.0f, 0.0f}, {"win_03", 45.0f, 0.0f, 0.0f},
    {"win_04", 15.0f, 0.0f, 0.0f}, {"win_05", 9.0f, 0.0f, 0.0f}, {"win_06", -6.0f, 0.0f, 0.0f},
    {"yuu_00", 135.0f, -40.0f, 0.0f}, {"yuu_01", -41.5f, 0.0f, -20.5f}, {"yuu_02", -30.5f, 0.0f, -30.0f},
    {"yuu_03", 152.0f, 0.0f, 0.0f},
};

/** The offset of the map; the GameCube version's trains ("rsh_00_a") are one room here, and a mod's room has that of its model. */
Offset GetOffset(const std::string& name) {
    const std::string map = mods::GetModelRoom(name);
    for (const Offset& offset : OFFSETS) {
        if (map.compare(0, 6, offset.map) == 0) {
            return offset;
        }
    }
    return {"", 0.0f, 0.0f, 0.0f};
}

}  // namespace

math::Vec3 ToRoom(const std::string& map, f32 x, f32 y, f32 z) {
    const Offset offset = GetOffset(map);
    return math::Vec3(x / UNITS + offset.x, y / UNITS + offset.y, z / UNITS + offset.z);
}

math::Vec3 FromRoom(const std::string& map, const math::Vec3& place) {
    const Offset offset = GetOffset(map);
    return math::Vec3((place.get_x() - offset.x) * UNITS, (place.get_y() - offset.y) * UNITS, (place.get_z() - offset.z) * UNITS);
}

}  // namespace modes
}  // namespace pce

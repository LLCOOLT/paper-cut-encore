#pragma once
// Where the scenery of this game's rooms ends in a picture wider than 16:9: the widest one that shows no empty space beside it.
// Measured where Mario comes in, in a picture of 32:9, and in some rooms at their far ends too.
// A room that isn't listed fills that, or has not been measured.
// None is narrower than the game's own 16:9, whose empty corners are the game's.

#include "types.h"

namespace {

const f32 NARROWEST = 16.0f / 9.0f;
const f32 BATTLE_LIMIT = NARROWEST;  // the stage ends at its side walls; 0: no limit

const struct SceneEnd {
    const char* map;
    f32 widest;
} SCENE_ENDS[] = {
    {"aji_00", 2.46f}, {"aji_01", NARROWEST}, {"aji_02", 1.87f}, {"aji_03", 1.94f}, {"aji_04", 1.87f}, {"aji_05", 1.90f},
    {"aji_06", 2.21f}, {"aji_07", 2.21f}, {"aji_08", 2.19f}, {"aji_09", 2.19f}, {"aji_10", 1.96f}, {"aji_11", 1.85f},
    {"aji_12", 1.90f}, {"aji_13", 1.90f}, {"aji_14", 2.17f}, {"aji_15", NARROWEST}, {"aji_16", 1.90f}, {"aji_17", 1.89f},
    {"aji_18", 1.84f}, {"bom_00", 2.31f}, {"bom_01", 2.15f}, {"bom_02", 2.10f}, {"bom_03", 2.73f}, {"bom_04", 2.76f},
    {"dou_00", NARROWEST}, {"dou_01", NARROWEST}, {"dou_02", 1.89f}, {"dou_03", 2.54f}, {"dou_04", 1.90f},
    {"dou_05", 1.89f}, {"dou_06", 1.90f}, {"dou_07", NARROWEST}, {"dou_08", 1.88f}, {"dou_09", 1.90f}, {"dou_11", 1.87f},
    {"dou_12", 1.97f}, {"dou_13", 1.88f}, {"eki_00", 1.87f}, {"eki_01", 1.89f}, {"eki_02", 3.02f}, {"eki_03", 2.25f},
    {"eki_04", 1.90f}, {"eki_05", 1.90f}, {"eki_06", 1.90f}, {"gon_00", NARROWEST}, {"gon_02", 2.13f}, {"gon_03", 1.93f},
    {"gon_04", 1.93f}, {"gon_05", 2.33f}, {"gon_06", 1.90f}, {"gon_07", 2.76f}, {"gon_08", 2.06f}, {"gon_09", 1.92f},
    {"gon_10", 2.44f}, {"gon_11", 2.27f}, {"gon_12", 1.92f}, {"gon_13", 1.90f}, {"gor_01", NARROWEST}, {"gor_02", 2.93f},
    {"gor_03", 2.50f}, {"gra_00", 2.56f}, {"gra_01", 2.00f}, {"gra_02", 2.59f}, {"gra_03", 1.96f}, {"gra_04", 2.06f},
    {"gra_05", 1.99f}, {"gra_06", 2.85f}, {"hei_01", 3.30f}, {"hei_02", 2.85f}, {"hei_03", NARROWEST}, {"hei_04", 3.20f},
    {"hei_05", NARROWEST}, {"hei_06", 2.85f}, {"hei_07", 2.20f}, {"hei_08", 2.24f}, {"hei_09", 2.24f}, {"hei_10", 2.23f},
    {"hei_11", 2.21f}, {"hei_12", 2.23f}, {"hei_13", 3.05f}, {"jin_01", 1.85f}, {"jin_02", 2.20f}, {"jin_04", 1.84f},
    {"jin_05", NARROWEST}, {"jin_06", 1.94f}, {"jin_07", 1.87f}, {"jin_08", 1.90f}, {"jin_09", 1.87f},
    {"jin_10", NARROWEST}, {"jin_11", NARROWEST}, {"jon_00", 1.90f}, {"jon_01", 1.90f}, {"jon_02", 1.90f},
    {"jon_03", 1.91f}, {"jon_04", 1.90f}, {"jon_05", 1.90f}, {"jon_06", NARROWEST}, {"kpa_01", 1.90f}, {"kpa_07", 2.25f},
    {"las_00", 1.90f}, {"las_01", 1.83f}, {"las_02", 1.89f}, {"las_03", 1.89f}, {"las_04", 2.19f}, {"las_05", 2.61f},
    {"las_06", 1.89f}, {"las_07", 1.90f}, {"las_08", 1.90f}, {"las_10", 2.78f}, {"las_11", 1.90f}, {"las_13", 1.90f},
    {"las_14", 1.89f}, {"las_15", 1.90f}, {"las_16", 1.87f}, {"las_17", 1.90f}, {"las_18", 1.90f}, {"las_19", 1.89f},
    {"las_20", 2.36f}, {"las_21", 1.90f}, {"las_22", 2.06f}, {"las_23", 1.96f}, {"las_24", 1.90f}, {"las_25", 1.90f},
    {"las_26", 2.13f}, {"las_27", 1.88f}, {"las_28", 2.54f}, {"las_29", 1.84f}, {"las_30", 1.88f}, {"moo_04", 2.96f},
    {"mri_00", 2.67f}, {"mri_01", 1.85f}, {"mri_02", 1.85f}, {"mri_03", 1.85f}, {"mri_04", 1.90f}, {"mri_05", NARROWEST},
    {"mri_06", NARROWEST}, {"mri_07", 1.85f}, {"mri_09", NARROWEST}, {"mri_10", 1.90f}, {"muj_03", 3.08f},
    {"muj_05", 3.44f}, {"muj_11", 1.90f}, {"muj_12", 1.84f}, {"pik_02", 2.06f}, {"pik_03", 1.84f}, {"rsh_00", 1.93f},
    {"rsh_01", 1.93f}, {"rsh_02", 1.90f}, {"rsh_03", 1.93f}, {"rsh_04", 1.90f}, {"rsh_05", 1.92f}, {"rsh_07", 1.94f},
    {"tik_00", 2.25f}, {"tik_01", 3.39f}, {"tik_02", 1.91f}, {"tik_03", 2.02f}, {"tik_04", 2.88f}, {"tik_05", 2.13f},
    {"tik_06", NARROWEST}, {"tik_07", 3.01f}, {"tik_08", NARROWEST}, {"tik_11", NARROWEST}, {"tik_12", NARROWEST},
    {"tik_13", NARROWEST}, {"tik_15", 1.92f}, {"tik_18", 1.92f}, {"tik_19", 1.90f}, {"tik_20", 1.90f}, {"tik_21", 1.92f},
};

}  // namespace

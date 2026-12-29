#include "rigs.h"

#include <string.h>

#include <string>
#include <utility>

#include "recipes.h"

namespace pce {
namespace play_as_anims {
namespace {

#define COUNT(LIST) static_cast<int>(sizeof(LIST) / sizeof((LIST)[0]))

// --- Luigi ---
const Part kLuigiParts[] = {
    {22, -1, "Base", 0.0f, 0.0f, true},                     // 0 all of him
    {21, 0, "Base", 0.0f, 0.75f, true},                     // 1 the hips: body, head and arms
    {20, 1, "Base", 0.05f, 0.85f, true},                    // 2 body
    {15, 1, "Lct_PrBaseY_Face", 0.0f, 0.0f, true},          // 3 head
    {11, 3, "B_EyeL", -0.17f, 0.1f, true},                  // 4 eyes
    {8, 3, "Lct_PrBaseY_Face", 0.0f, 0.4f, false},          // 5 open mouth
    {19, 2, "Lct_PrBaseZ_ArmL", 0.0f, 0.0f, true},          // 6 front arm
    {18, 6, "B_HandL", 0.0f, 0.0f, true},                   // 7 front hand
    {17, 2, "Lct_PrBaseZ_ArmR", 0.0f, 0.0f, true},          // 8 back arm
    {16, 8, "B_HandR", 0.0f, 0.0f, true},                   // 9 back hand
    {3, 0, "Base", 0.18f, 1.26f, true},                     // 10 front leg
    {1, 0, "Base", 0.0f, 1.36f, true},                      // 11 back leg
};
const Follow kLuigiFollows[] = {
    {"B_Body", 2},           {"B_FootL", 10}, {"B_FootR", 11}, {"Lct_PrBaseY_Face", 3},
    {"Lct_PrBaseZ_ArmL", 6}, {"B_HandL", 7},  {"Lct_PrBaseZ_ArmR", 8}, {"B_HandR", 9},
};
const Drawing kLuigiDrawings[] = {
    {Drawing::SHOWN, 8, 0, "Mt_Face", "Face.003"},
    {Drawing::SQUASHED, 11, 50, "Mt_EyeL", "EyeL.002"},
    {Drawing::SQUASHED, 11, 50, "Mt_EyeR", "EyeR.002"},
};
const Rig kLuigi = {"luigi", 5.5f, kLuigiParts, COUNT(kLuigiParts), kLuigiFollows, COUNT(kLuigiFollows),
                    kLuigiDrawings, COUNT(kLuigiDrawings), {24, 18, 7, "B_HandL", -0.06f, -0.6f, 1.0f}, 25, 19};

// --- Peach ---
const Part kPeachParts[] = {
    {47, -1, "Base", 0.0f, 0.0f, true},                     // 0 all of her
    {25, 0, "B_Body", 0.0f, 0.1f, true},                    // 1 torso, from the waist up
    {46, 0, "Lct_PrBase_Face_NO", 0.0f, 0.0f, true},        // 2 head
    {30, 2, "B_Hair_D", 0.0f, 0.0f, true},                  // 3 the hair behind her
    {22, 1, "B_ShoulderL", 0.0f, 0.0f, true},               // 4 front sleeve
    {20, 4, "B_HandL", 0.0f, 0.0f, true},                   // 5 front glove
    {19, 1, "B_ShoulderR", 0.0f, 0.0f, true},               // 6 back sleeve
    {17, 6, "B_HandR", 0.0f, 0.0f, true},                   // 7 back glove
    {16, 0, "B_Skirt", 0.0f, 0.0f, true},                   // 8 skirt
};
const Follow kPeachFollows[] = {
    {"B_Body", 1},      {"Lct_PrBase_Face_NO", 2}, {"B_Hair_D", 3}, {"B_ShoulderL", 4}, {"B_HandL", 5},
    {"B_ShoulderR", 6}, {"B_HandR", 7},            {"B_Skirt", 8},  {"B_Lace", 8},      {"B_FootL", 0}, {"B_FootR", 0},
};
const Drawing kPeachDrawings[] = {
    {Drawing::PICTURE, 32, 3, "Mt_EyeL", "EyeL.004"},   {Drawing::PICTURE, 32, 5, "Mt_EyeL", "EyeL.007"},
    {Drawing::PICTURE, 31, 3, "Mt_EyeR", "EyeR.004"},   {Drawing::PICTURE, 31, 5, "Mt_EyeR", "EyeR.007"},
    {Drawing::PICTURE, 30, 1, "Mt_Mouth", "Mouth.002"}, {Drawing::PICTURE, 30, 2, "Mt_Mouth", "Mouth.003"},
    {Drawing::PICTURE, 30, 3, "Mt_Mouth", "Mouth.004"}, {Drawing::PICTURE, 30, 4, "Mt_Mouth", "Mouth.005"},
    {Drawing::PICTURE, 30, 5, "Mt_Mouth", "Mouth.006"}, {Drawing::PICTURE, 17, 1, "Mt_HandL", "HandL.002"},
    {Drawing::PICTURE, 17, 8, "Mt_HandL", "HandL.009"}, {Drawing::PICTURE, 14, 1, "Mt_HandR", "HandR.002"},
    {Drawing::PICTURE, 14, 12, "Mt_HandR", "HandR.014"},
};
const Rig kPeach = {"peach", 5.35f, kPeachParts, COUNT(kPeachParts), kPeachFollows, COUNT(kPeachFollows),
                    kPeachDrawings, COUNT(kPeachDrawings), {49, 38, 5, "B_HandL", -0.42f, -0.6f, 1.0f}, 50, 39};

// Her back, with the recipes made for it
const Part kPeachBackParts[] = {
    {28, -1, "Base", 0.0f, 0.0f, true},
    {13, 0, "B_Body_Back", 0.0f, 0.0f, true},
    {27, 0, "Lct_PrBase_Face_Back_NO", 0.0f, -0.1f, true},
    {10, 1, "B_ShoulderL_Back", 0.0f, 0.0f, true},
    {9, 3, "B_ArmL_Back", 0.0f, 0.0f, true},
    {8, 4, "B_HandL_Back", 0.0f, 0.0f, true},
    {7, 1, "B_ShoulderR_Back", 0.0f, 0.0f, true},
    {6, 6, "B_ArmR_Back", 0.0f, 0.0f, true},
    {5, 7, "B_HandR_Back", 0.0f, 0.0f, true},
    {4, 0, "B_Skirt_Back", 0.0f, 0.0f, true},
};
const Follow kPeachBackFollows[] = {
    {"B_Body_Back", 1},      {"Lct_PrBase_Face_Back_NO", 2}, {"B_ShoulderL_Back", 3}, {"B_ArmL_Back", 4}, {"B_HandL_Back", 5},
    {"B_ShoulderR_Back", 6}, {"B_ArmR_Back", 7},             {"B_HandR_Back", 8},     {"B_Skirt_Back", 9},
};
const Rig kPeachBack = {"peach_r", 5.35f, kPeachBackParts, COUNT(kPeachBackParts), kPeachBackFollows, COUNT(kPeachBackFollows),
                        nullptr, 0, {30, 24, 5, "B_HandL_Back", 0.15f, -0.6f, 1.0f}, 31, 25};

// Her back, with the recipes of her front: from behind, too, she faces a little to the left.
const Part kPeachTurnedParts[] = {
    {47, -1, "Base", 0.0f, 0.0f, true},
    {25, 0, "B_Body_Back", 0.0f, 0.0f, true},
    {46, 0, "Lct_PrBase_Face_Back_NO", 0.0f, 0.0f, true},
    {22, 1, "B_ShoulderL_Back", 0.0f, 0.0f, true},
    {20, 3, "B_HandL_Back", 0.0f, 0.0f, true},
    {19, 1, "B_ShoulderR_Back", 0.0f, 0.0f, true},
    {17, 5, "B_HandR_Back", 0.0f, 0.0f, true},
    {16, 0, "B_Skirt_Back", 0.0f, 0.0f, true},
};
const Follow kPeachTurnedFollows[] = {
    {"B_Body_Back", 1},      {"Lct_PrBase_Face_Back_NO", 2}, {"B_ShoulderL_Back", 3}, {"B_ArmL_Back", 3}, {"B_HandL_Back", 4},
    {"B_ShoulderR_Back", 5}, {"B_ArmR_Back", 5},             {"B_HandR_Back", 6},     {"B_Skirt_Back", 7},
};
const Rig kPeachTurned = {"peach", 5.35f, kPeachTurnedParts, COUNT(kPeachTurnedParts), kPeachTurnedFollows,
                          COUNT(kPeachTurnedFollows), nullptr, 0, {49, 38, 4, "B_HandL_Back", 0.15f, -0.6f, 1.0f}, 50, 39};

// --- Bowser ---
// (His animations draw him half again as big as his bones at rest are.)
const Part kBowserParts[] = {
    {43, -1, "Base", 0.0f, 3.2f, true},           // 0 all of him
    {42, 0, "Base", 0.0f, 2.6f, true},            // 1 body and shell
    {21, 1, "B_Face_A", 0.0f, 0.0f, true},        // 2 head
    {7, 2, "B_Face_A", 0.0f, 0.0f, true},         // 3 jaw
    {25, 1, "B_ArmL", 0.0f, 0.0f, true},          // 4 front shoulder
    {23, 4, "B_HandL_B", 0.0f, 0.0f, true},       // 5 front hand
    {28, 1, "B_ArmR", 0.0f, 0.0f, true},          // 6 back shoulder
    {1, 0, "B_FootL", 0.0f, 0.0f, true},          // 7 front foot
    {2, 0, "B_FootR", 0.0f, 0.0f, true},          // 8 back foot
};
const Follow kBowserFollows[] = {
    {"B_Body", 1},  {"B_Body_front", 1}, {"B_Shell", 1}, {"B_Hand_A", 1},         {"Lct_PrBaseZ_Face", 2},
    {"Lct_PrBaseZ_ArmL", 4}, {"Lct_PrBaseZ_ArmR", 6}, {"B_FootL", 7}, {"B_FootR", 8},
};
const Drawing kBowserDrawings[] = {
    {Drawing::PICTURE, 8, 1, "Mt_Eye_A", "Eye_A.002"},      {Drawing::PICTURE, 8, 2, "Mt_Eye_A", "Eye_A.003"},
    {Drawing::PICTURE, 8, 3, "Mt_Eye_A", "Eye_A.008"},      {Drawing::PICTURE, 8, 4, "Mt_Eye_A", "Eye_A.006"},
    {Drawing::PICTURE, 10, 1, "Mt_HandL_B", "HandL_B.002"}, {Drawing::PICTURE, 10, 2, "Mt_HandL_B", "HandL_B.003"},
    {Drawing::PICTURE, 10, 3, "Mt_HandL_B", "HandL_B.004"}, {Drawing::PICTURE, 12, 1, "Mt_HandR_B", "HandR_B.003"},
    {Drawing::TURNED, 7, 0, "Mt_Face_A", "Face_A.001"},     {Drawing::TURNED, 7, -4, "Mt_Face_A", "Face_A.008"},
    {Drawing::TURNED, 7, -9, "Mt_Face_A", "Face_A.003"},    {Drawing::TURNED, 7, -15, "Mt_Face_A", "Face_A.004"},
    {Drawing::TURNED, 7, -20, "Mt_Face_A", "Face_A.007"},
};
const Grip kBowserGrip = {45, 15, 5, "B_HandL_B", -0.95f, -0.38f, 1.5f};
const Rig kBowser = {"bowser", 5.2f, kBowserParts, COUNT(kBowserParts), kBowserFollows, COUNT(kBowserFollows),
                     kBowserDrawings, COUNT(kBowserDrawings), kBowserGrip, 46, 16};

const Part kBowserBackParts[] = {
    {43, -1, "Base", 0.0f, 3.2f, true},
    {42, 0, "Base", 0.0f, 2.6f, true},
    {21, 1, "B_Face_Back", 0.0f, 0.0f, true},
    {25, 1, "B_ArmL_Back", 0.0f, 0.0f, true},
    {23, 3, "B_HandL_Back", 0.0f, 0.0f, true},
    {1, 0, "B_FootL_Back", 0.0f, 0.0f, true},
    {2, 0, "B_FootR_Back", 0.0f, 0.0f, true},
};
const Follow kBowserBackFollows[] = {
    {"B_Body_Back_A", 1}, {"B_Body_Back_B", 1}, {"B_Shell_Back", 1}, {"Lct_PrBaseZ_Face_Back", 2}, {"Lct_PrBaseZ_ArmL_Back", 3},
    {"B_FootL_Back", 5},  {"B_FootR_Back", 6},
};
const Grip kBowserBackGrip = {45, 15, 4, "B_HandL_Back", -0.7f, -0.38f, 1.5f};
const Rig kBowserBack = {"bowser_r", 5.2f, kBowserBackParts, COUNT(kBowserBackParts), kBowserBackFollows, COUNT(kBowserBackFollows),
                         nullptr, 0, kBowserBackGrip, 46, 16};
const Rig kBowserTurned = {"bowser", 5.2f, kBowserBackParts, COUNT(kBowserBackParts), kBowserBackFollows, COUNT(kBowserBackFollows),
                           nullptr, 0, kBowserBackGrip, 46, 16};

// --- Luigi's partners ---
// The names of their recipes are the same for all: "W_1" walks, "J_1A" and "J_1B" rise and fall, "A_.." are the attacks.

// Blooey is one drawing.
const Part kBlooeyParts[] = {{2, -1, "Base", 0.0f, 0.0f, true}, {3, 0, "Base", 0.0f, 0.1f, true}};
const Follow kBlooeyFollows[] = {{"B_Body", 1}};
const Drawing kBlooeyDrawings[] = {{Drawing::PICTURE, 0, 1, "Mt_Body", "Body.003"}};
const Sheet::Point kBlooeyPoints[] = {
    {62, -5.0f, 2.7f},   {65, 0.0f, 2.7f},   {68, 5.0f, 2.7f},   {95, -5.0f, 7.0f},  {98, 0.0f, 7.0f},   {101, 5.0f, 7.0f},
    {150, -5.0f, 11.4f}, {153, 0.0f, 11.4f}, {156, 5.0f, 11.4f}, {183, -5.0f, 15.6f}, {186, 0.0f, 15.6f}, {189, 5.0f, 15.6f},
};
const Sheet kBlooeySheets[] = {{3, kBlooeyPoints, COUNT(kBlooeyPoints), 0.0f, 0.0f}};
const Rig kBlooey = {"c_lp_gesso", 5.1f, kBlooeyParts, COUNT(kBlooeyParts), kBlooeyFollows, COUNT(kBlooeyFollows),
                     kBlooeyDrawings, COUNT(kBlooeyDrawings), {0, 0, 0, "B_Body", 0.0f, 0.0f, 1.0f}, 4, 1, kBlooeySheets, COUNT(kBlooeySheets)};

const Part kJerryParts[] = {
    {8, -1, "Base", 0.0f, 0.0f, true},            // 0 all of him
    {7, 0, "B_Body", 0.0f, 0.0f, true},           // 1 body, eyes and fuse
    {6, 1, "Lct_PrBaseZ_Stem", 0.0f, 0.0f, true}, // 2 fuse
    {1, 0, "B_FootR", 0.0f, 0.0f, true},          // 3 back leg
    {0, 3, "B_FootR", 0.0f, 0.0f, true},          // 4 back foot
    {3, 0, "B_FootL", 0.0f, 0.0f, true},          // 5 front leg
    {2, 5, "B_FootL", 0.0f, 0.0f, true},          // 6 front foot
};
const Follow kJerryFollows[] = {{"Lct_PrBaseY_Body", 1}, {"Lct_PrBaseZ_Stem", 2}, {"B_FootR", 4}, {"B_FootL", 6}};
const Rig kJerry = {"c_lp_bom", 5.2f, kJerryParts, COUNT(kJerryParts), kJerryFollows, COUNT(kJerryFollows),
                    nullptr, 0, {0, 0, 0, "B_Body", 0.0f, 0.0f, 1.0f}, 10, 4};

const Part kTorqueParts[] = {
    {11, -1, "Base", 0.0f, 0.0f, true},      // 0 all of him
    {10, 0, "B_Body_A", 0.0f, 0.0f, true},   // 1 the engine, with shell, wrench and head
    {9, 1, "B_Body_B", 0.0f, 0.0f, true},    // 2 shell
    {8, 2, "B_Wrench", 0.0f, 0.0f, true},    // 3 wrench
    {7, 1, "B_Face", 0.0f, 0.0f, true},      // 4 head
    {2, 0, "Base", 0.0f, 0.0f, true},        // 5 the two feet behind
    {5, 0, "Base", 0.0f, 0.0f, true},        // 6 the two in front
    {4, 6, "B_Hand_A", 0.0f, 0.0f, true},    // 7
    {3, 6, "B_Hand_B", 0.0f, 0.0f, true},    // 8
    {1, 5, "B_Hand_C", 0.0f, 0.0f, true},    // 9
    {0, 5, "B_Hand_D", 0.0f, 0.0f, true},    // 10
};
const Follow kTorqueFollows[] = {
    {"B_Body_A", 1}, {"B_Body_B", 2}, {"B_Wrench", 3}, {"B_Face", 4},   {"B_Eye_A", 4},
    {"B_Eye_B", 4},  {"B_Hand_A", 7}, {"B_Hand_B", 8}, {"B_Hand_C", 9}, {"B_Hand_D", 10},
};
const Rig kTorque = {"c_lp_met", 5.0f, kTorqueParts, COUNT(kTorqueParts), kTorqueFollows, COUNT(kTorqueFollows),
                     nullptr, 0, {0, 0, 0, "B_Hand_A", 0.0f, 0.0f, 1.0f}, 13, 6, nullptr, 0, true};

const Part kHayzeeParts[] = {
    {7, -1, "Base", 0.0f, 0.0f, true},                // 0 all of him
    {6, 0, "B_Body", 0.0f, -0.6f, true},              // 1 body, head and arms
    {3, 1, "Lct_PrBaseY_Face", 0.0f, 0.0f, true},     // 2 head
    {4, 1, "B_HandR", 0.0f, 0.0f, true},              // 3 back arm
    {5, 1, "B_HandL", 0.0f, 0.0f, true},              // 4 front arm
    {0, 0, "B_FootR", 0.15f, 0.14f, true},            // 5 back foot
    {1, 0, "B_FootL", 0.17f, 0.15f, true},            // 6 front foot
};
const Follow kHayzeeFollows[] = {
    {"B_Body", 1}, {"Lct_PrBaseY_Face", 2}, {"B_HandR", 3}, {"B_HandL", 4}, {"B_FootR", 5}, {"B_FootL", 6},
};
const Drawing kHayzeeDrawings[] = {{Drawing::PICTURE, 1, 1, "Mt_Mouth", "Mouth.002"}};
const Rig kHayzee = {"c_lp_pansy", 5.2f, kHayzeeParts, COUNT(kHayzeeParts), kHayzeeFollows, COUNT(kHayzeeFollows),
                     kHayzeeDrawings, COUNT(kHayzeeDrawings), {0, 0, 0, "B_HandL", 0.0f, 0.0f, 1.0f}, 9, 6};

const Part kScreamyParts[] = {
    {12, -1, "Base", 0.0f, 0.0f, true},      // 0 all of him
    {11, 0, "B_Body", 0.0f, 0.08f, true},    // 1 all but the feet, from below
    {10, 1, "B_Body", 0.0f, 1.2f, true},     // 2 the same, from the middle
    {9, 2, "Base", 0.0f, 0.0f, true},        // 3 the eyes
    {7, 3, "B_EyeR", 0.0f, 0.0f, true},      // 4
    {8, 3, "B_EyeL", 0.0f, 0.0f, true},      // 5
    {6, 2, "B_Nose_A", 0.0f, 0.0f, true},    // 6 nose
    {3, 0, "B_FootR", 0.0f, 0.0f, true},     // 7 back foot
    {5, 0, "B_FootL", 0.0f, 0.0f, true},     // 8 front foot
    // The drawings on them
    {14, 7, "B_FootR", -0.41f, -0.21f, true},  // 9
    {15, 8, "B_FootL", 0.48f, -0.26f, true},   // 10
    {16, 6, "B_Nose_A", -0.26f, 0.14f, true},  // 11
    {17, 4, "B_EyeR", 0.0f, 0.0f, true},       // 12
    {18, 5, "B_EyeL", 0.0f, 0.0f, true},       // 13
    {19, 2, "B_Body", 0.0f, 0.0f, true},       // 14
};
const Follow kScreamyFollows[] = {
    {"B_Body", 14}, {"B_EyeR", 12}, {"B_EyeL", 13}, {"B_Nose_A", 11}, {"B_Nose_B", 11}, {"B_FootR", 9}, {"B_FootL", 10},
};
const Sheet::Point kScreamyBackFoot[] = {{8, -5.68f, 0.31f}, {9, -0.68f, 0.31f}, {10, -5.68f, 3.31f}, {11, -0.68f, 3.31f}};
const Sheet::Point kScreamyFrontFoot[] = {{12, 0.62f, 0.02f}, {13, 5.62f, 0.02f}, {14, 0.62f, 3.02f}, {15, 5.62f, 3.02f}};
const Sheet::Point kScreamyNose[] = {{16, -3.3f, 2.99f}, {17, -0.3f, 2.99f}, {18, -3.3f, 5.99f}, {19, -0.3f, 5.99f}};
const Sheet::Point kScreamyBackEye[] = {{20, -4.23f, 4.2f}, {21, -1.23f, 4.2f}, {22, -4.23f, 7.2f}, {23, -1.23f, 7.2f}};
const Sheet::Point kScreamyFrontEye[] = {{24, -0.41f, 3.98f}, {25, 3.59f, 3.98f}, {26, -0.41f, 6.98f}, {27, 3.59f, 6.98f}};
const Sheet::Point kScreamyBody[] = {{28, -6.03f, 0.77f}, {29, 5.97f, 0.77f}, {30, -6.03f, 13.77f}, {31, 5.97f, 13.77f}};
const Sheet kScreamySheets[] = {
    {14, kScreamyBackFoot, 4, -3.18f, 1.81f},
    {15, kScreamyFrontFoot, 4, 3.12f, 1.52f},
    {16, kScreamyNose, 4, -1.8f, 4.49f},
    {17, kScreamyBackEye, 4, -2.73f, 5.7f},
    {18, kScreamyFrontEye, 4, 1.59f, 5.48f},
    {19, kScreamyBody, 4, -0.03f, 0.77f},
};
const Rig kScreamy = {"c_lp_moa", 5.1f, kScreamyParts, COUNT(kScreamyParts), kScreamyFollows, COUNT(kScreamyFollows),
                      nullptr, 0, {0, 0, 0, "B_Body", 0.0f, 0.0f, 1.0f}, 20, 6, kScreamySheets, COUNT(kScreamySheets)};

// --- Mario's animations ---

/**
 * An animation of Mario's in this game and the recipe of Paper Cut's that is the same motion, by the name it has there. In
 * battles a recipe with "@b" behind its name goes before the one without; `battle`: another one there.
 */
struct Row {
    const char* clip;
    const char* recipe;
    Choice::How how = Choice::PLAY;
    const char* battle = nullptr;
    Choice::Carry carry = Choice::STANDS;
};
const Row kRows[] = {
    // Standing, walking, jumping
    {"FightA1", "M_J_1A"}, {"FightA2", "M_C_3@b"}, {"JumpA1", "M_J_1B"}, {"JumpA2", "M_J_1C"}, {"JumpB1", "M_F_2"}, {"JumpC1", "M_J_5A"},
    {"KururinA1", "M_A_1A", Choice::PLAY, nullptr, Choice::TUCKED}, {"KururinA2", "M_A_1A", Choice::END}, {"KururinA3", "M_N_11"}, {"TramplingA1", "M_J_1D@b"},
    {"SpinA1", "M_J_5A"}, {"SACPoseA1", "M_P_1"}, {"ChangeposeA1", "M_P_2"},
    {"PushA1", "M_O_1"}, {"PushB1", "M_O_2"}, {"TiredA1", "M_S_3"}, {"DeadA1", "M_I_S"},
    {"WalkC1", "M_W_4A"}, {"WalkD1", "M_W_5"}, {"LookA1", "M_W_4B"}, {"LookA2", "M_W_4C"},
    // Hanging, riding, carrying, Flurrie's wind
    {"RodA1", "M_J_5B", Choice::PLAY, nullptr, Choice::HANGS}, {"RodA2", "M_J_5B", Choice::PLAY, nullptr, Choice::HANGS}, {"RodA3", "M_S_4", Choice::PLAY, nullptr, Choice::HANGS},
    {"RodA4", "M_W_6", Choice::PLAY, nullptr, Choice::HANGS}, {"RodB4", "M_W_6", Choice::PLAY, nullptr, Choice::HANGS}, {"RodStart", "M_S_4", Choice::PLAY, nullptr, Choice::HANGS},
    {"GetonA1", "M_Y_1"}, {"GetonA2", "M_Y_2"}, {"GetonA3", "M_Y_3"},
    {"ThrowA1", "M_U_2"}, {"ThrowA2", "M_C_1"}, {"ThrowA3", "M_U_2", Choice::END}, {"WalkB1", "M_W_7"}, {"WalkB2", "M_W_7"}, {"PutA1", "M_P_1"},
    {"WindA1", "M_A_2A", Choice::FIT}, {"WindA2", "M_A_2B"}, {"WindA3", "M_A_2C", Choice::FIT},
    // Items
    {"ItemA1", "M_I_1"}, {"ItemA2", "M_I_1", Choice::END}, {"ItemB1", "M_I_1"}, {"ItemB2", "M_I_1", Choice::END}, {"GetA1", "M_I_U"},
    {"StoneGetA1", "M_I_1", Choice::END}, {"ReceiveItemA1", "M_C_3", Choice::PLAY, "M_C_4"},
    {"RaiseHand_A1", "M_I_1"}, {"RaiseHand_A2", "M_I_1", Choice::END},
    {"AppealB1", "M_I_1"}, {"AppealB2", "M_I_1", Choice::END}, {"AppealB3", "M_I_1", Choice::BACK},
    {"Belt_AppealB1", "M_I_1"}, {"Belt_AppealB2", "M_I_1", Choice::END}, {"Belt_AppealB3", "M_I_1", Choice::BACK},
    // Being hit
    {"DamageA1", "M_D_1"}, {"DamageA2", "M_Z_10@b"}, {"DamageB1", "M_D_6"}, {"DamageC1", "M_D_7"}, {"DamageD1", "M_D_7B"}, {"DamageE1", "M_D_7"},
    {"DownA1", "M_D_2"}, {"DownA2", "M_Z_11@b"}, {"DownB1", "M_D_8"}, {"CrashA1", "M_D_2", Choice::END}, {"GetupA1", "M_U_3"},
    {"BoundA1", "M_N_5B"}, {"BoundB1", "M_N_5B", Choice::FIT}, {"ConfusionA1", "M_X_1"},
    {"GuardA1", "M_B_1"}, {"GuardA2", "M_B_2"}, {"GrabA1", "M_B_3"},
    // The field's hammer: the swing, and stopped halfway by a wall
    {"HammerA1_A4", "M_H_1", Choice::PLAY}, {"SP_HammerA1_A4", "M_H_4"}, {"ULT_HammerA1_A4", "M_H_7"},
    {"HammerA2", "M_H_2", Choice::MIDDLE}, {"HammerA25", "M_H_2", Choice::END}, {"HammerA3", "M_H_1", Choice::END}, {"HammerA4", "M_H_1", Choice::END},
    {"SP_HammerA2", "M_H_5", Choice::MIDDLE}, {"SP_HammerA25", "M_H_5", Choice::END}, {"SP_HammerA3", "M_H_4", Choice::END}, {"SP_HammerA4", "M_H_4", Choice::END},
    {"ULT_HammerA2", "M_H_8", Choice::MIDDLE}, {"ULT_HammerA25", "M_H_8", Choice::END}, {"ULT_HammerA3", "M_H_7", Choice::END}, {"ULT_HammerA4", "M_H_7", Choice::END},
    {"HammerA1_A4Rot", "M_H_2"}, {"HammerB1", "M_H_4"}, {"HammerB2", "M_H_5"}, {"HammerC1", "M_H_7"}, {"HammerC2", "M_H_8"},
    // ("HammerFront.." and "HammerBack.." are the same two, towards the camera and away from it.)
    {"HammerFrontA1_A4", "M_H_1"}, {"HammerFrontB1_B4", "M_H_4"}, {"HammerFrontC1_C4", "M_H_7"},
    {"HammerFrontA2", "M_H_2", Choice::MIDDLE}, {"HammerFrontA25", "M_H_2", Choice::END}, {"HammerFrontA3", "M_H_1", Choice::END}, {"HammerFrontA4", "M_H_1", Choice::END},
    {"HammerFrontB2", "M_H_5", Choice::MIDDLE}, {"HammerFrontB25", "M_H_5", Choice::END}, {"HammerFrontB3", "M_H_4", Choice::END}, {"HammerFrontB4", "M_H_4", Choice::END},
    {"HammerFrontC2", "M_H_8", Choice::MIDDLE}, {"HammerFrontC25", "M_H_8", Choice::END}, {"HammerFrontC3", "M_H_7", Choice::END}, {"HammerFrontC4", "M_H_7", Choice::END},
    {"HammerFrontA1_A4Rot", "M_H_2"},
    {"HammerBackA1_A4", "M_H_1R"}, {"HammerBackB1_B4", "M_H_4R"}, {"HammerBackC1_C4", "M_H_7R"},
    {"HammerBackA2", "M_H_2R", Choice::MIDDLE}, {"HammerBackA25", "M_H_2R", Choice::END}, {"HammerBackA3", "M_H_1R", Choice::END}, {"HammerBackA4", "M_H_1R", Choice::END},
    {"HammerBackB2", "M_H_5R", Choice::MIDDLE}, {"HammerBackB25", "M_H_5R", Choice::END}, {"HammerBackB3", "M_H_4R", Choice::END}, {"HammerBackB4", "M_H_4R", Choice::END},
    {"HammerBackC2", "M_H_8R", Choice::MIDDLE}, {"HammerBackC25", "M_H_8R", Choice::END}, {"HammerBackC3", "M_H_7R", Choice::END}, {"HammerBackC4", "M_H_7R", Choice::END},
    {"HammerBackA1_A4Rot", "M_H_2R"},
    // The spin hammer (SPIN): low behind him, held up as the paper whirls, and out before him at the blow
    {"SpinHammerA1", "M_H_3"}, {"SpinHammerA2", "M_H_3A"}, {"SpinHammerA3", "M_H_3A"}, {"SpinHammerE1", "M_H_3A"},
    {"SpinHammerE2", "M_H_3A"}, {"SpinHammerE3", "M_H_3A"}, {"SpinHammerF1", "M_H_3A"}, {"SpinHammerF2", "M_H_3A"},
    {"SpinHammerF3", "M_H_3A"}, {"SpinHammerA4", "M_H_3B"}, {"SpinHammerK1", "M_H_3B"},
    {"SpinHammerB1", "M_H_6"}, {"SpinHammerB2", "M_H_6A"}, {"SpinHammerB3", "M_H_6A"}, {"SpinHammerG1", "M_H_6A"},
    {"SpinHammerG2", "M_H_6A"}, {"SpinHammerG3", "M_H_6A"}, {"SpinHammerH1", "M_H_6A"}, {"SpinHammerH2", "M_H_6A"},
    {"SpinHammerH3", "M_H_6A"}, {"SpinHammerB4", "M_H_6B"}, {"SpinHammerL1", "M_H_6B"},
    {"SpinHammerC1", "M_H_9"}, {"SpinHammerC2", "M_H_9A"}, {"SpinHammerC3", "M_H_9A"}, {"SpinHammerI1", "M_H_9A"},
    {"SpinHammerI2", "M_H_9A"}, {"SpinHammerI3", "M_H_9A"}, {"SpinHammerJ1", "M_H_9A"}, {"SpinHammerJ2", "M_H_9A"},
    {"SpinHammerJ3", "M_H_9A"}, {"SpinHammerD1", "M_H_9A"}, {"SpinHammerC4", "M_H_9B"}, {"SpinHammerM1", "M_H_9B"},
    {"SpinHammerD2", "M_H_9B"},
    // The battle's hammers: wound up, held, the blow; the shake; the fire; the throw
    {"HammerSwingA1", "M_H_1A@b"}, {"HammerSwingA2", "M_H_1B@b"}, {"HammerSwingA3", "M_H_1C@b"},
    {"HammerSwingB1", "M_H_5A@b"}, {"HammerSwingB2", "M_H_5B@b"}, {"HammerSwingB3", "M_H_5C@b"},
    {"HammerSwingC1", "M_H_9A@b"}, {"HammerSwingC2", "M_H_9B@b"}, {"HammerSwingC3", "M_H_9C@b"},
    {"HammerFireA1", "M_H_17A@b"}, {"HammerFireA2", "M_H_17B@b"}, {"HammerFireA3", "M_H_17C@b"},
    {"HammerFireB1", "M_H_18A@b"}, {"HammerFireB2", "M_H_18B@b"}, {"HammerFireB3", "M_H_18C@b"},
    {"HammerFireC1", "M_H_19A@b"}, {"HammerFireC2", "M_H_19B@b"}, {"HammerFireC3", "M_H_19C@b"},
    {"HammerShakeA1", "M_H_13@b"}, {"HammerShakeA2", "M_H_16@b"}, {"HammerShakeB1", "M_H_14@b"}, {"HammerShakeC1", "M_H_15@b"},
    {"HammerShakeA1_S", "M_H_13@b"}, {"HammerShakeB1_S", "M_H_14@b"}, {"HammerShakeC1_S", "M_H_15@b"},
    // (once it is thrown his hands are empty)
    {"HammerThrowA1", "M_C_1", Choice::FIT}, {"HammerThrowB1", "M_C_1", Choice::FIT}, {"HammerThrowC1", "M_C_1", Choice::FIT},
    {"HammerACA1", "M_A_3A@b"}, {"HammerACA2", "M_A_3B@b"}, {"JumpACA1", "M_A_4@b"}, {"JumpACA2", "M_A_5@b"}, {"JumpACA3", "M_A_6@b"},
    // (Of the thrown hammer only the hammer is drawn: Mario's own picture.)
    {"HammerStopA1", nullptr}, {"HammerStopB1", nullptr}, {"HammerStopC1", nullptr},
    // Feelings and talks
    {"ThumbsUpA1", "M_V_2"}, {"GreetingA1", "M_V_1@b", Choice::FIT}, {"GreetingB1", "M_V_1@b", Choice::FIT}, {"AppealA1", "M_N_8@b", Choice::FIT},
    {"GreetA1", "M_N_8@b", Choice::FIT}, {"ThrowB1", "M_C_2", Choice::FIT, "M_C_2C"}, {"ThrowC1", "M_C_2A@b"}, {"ThrowC2", "M_C_2B@b"},
    {"NodA1", "M_N_2"}, {"NodB1", "M_N_2", Choice::FIT}, {"NodC1", "M_N_2", Choice::FIT}, {"RefuseA1", "M_N_C"}, {"RefuseB1", "M_N_B"}, {"RefuseC1", "M_N_B"},
    {"WhyA1", "M_N_B", Choice::FIT}, {"QuestionA1", "M_I_Z", Choice::FIT},
    {"SurpriseA1", "M_N_7"}, {"SurpriseB1", "M_N_3", Choice::FIT}, {"SurpriseC1", "M_N_7"}, {"SurpriseD1", "M_N_H", Choice::END},
    {"PanicA1", "M_I_O"}, {"PanicB1", "M_F_1"}, {"ShakeA1", "M_I_O"}, {"OpenMouthA1", "M_N_3"}, {"OpenMouthB1", "M_N_3"},
    {"LookUpA1", "M_N_3"}, {"LookUpA2", "M_N_3", Choice::END}, {"LookUp_A1", "M_N_3"}, {"LookUp_A2", "M_N_3", Choice::END},
    {"GazeA1", "M_I_Y"}, {"WaitC1", "M_I_Y", Choice::END}, {"ThinkA1", "M_C_3@b"}, {"ThinkB1", "M_I_Z"}, {"PointToA1", "M_I_G"}, {"BlinkA1", "M_I_N"},
    {"YawnA1", "M_I_5"}, {"SleepA1", "M_N_5A", Choice::PLAY, "M_N_5"}, {"SleepB1", "M_I_7"}, {"SleepC1", "M_N_5A"}, {"SleepD1", "M_D_2", Choice::END},
    {"SitA1", "M_N_11"}, {"SitB1", "M_S_5"},
    {"LetterA1", "M_L_1"}, {"LetterA2", "M_L_2"}, {"LetterB2", "M_L_3"}, {"LetterB3", "M_L_4"}, {"LetterC2", "M_L_2"}, {"LetterD2", "M_L_2"},
    {"ReceiveMailA1", "M_N_9"}, {"ReceiveMailA2", "M_N_10"}, {"ReceiveMailA3", "M_L_2"}, {"ReceiveMailA4", "M_L_2"}, {"ReceiveMailB4", "M_L_2"},
    {"ReceiveMailC4", "M_L_2"}, {"ReceiveMailA5", "M_N_10", Choice::BACK}, {"ReceiveMailA6", "M_N_3", Choice::FIT}, {"ReceiveMailA7", "M_N_2", Choice::FIT},
    // This game's own, which the GameCube game had no motion for: the nearest one
    {"OpenBoxA1", "M_O_1"}, {"OpenBoxB1", "M_O_1"}, {"PhotoA1", "M_V_2"}, {"OpenKeyA1", "M_C_3", Choice::FIT}, {"TurnHandleA1", "M_O_1"},
    {"CloseA1", "M_O_1"}, {"ElevatorA1", "M_P_1"}, {"ButtonA1", "M_O_2"}, {"StaggerA1", "M_D_6"}, {"StaggerB1", "M_D_6"},
};

/** Luigi and Bowser have the spin hammer's poses without a hammer, as Mario had them; the swing's have one. */
const Row kSwingRows[] = {
    {"SpinHammerA1", "M_H_2", Choice::BEGIN}, {"SpinHammerA2", "M_H_2", Choice::END}, {"SpinHammerA3", "M_H_2", Choice::END}, {"SpinHammerE1", "M_H_2", Choice::END},
    {"SpinHammerE2", "M_H_2", Choice::END}, {"SpinHammerE3", "M_H_2", Choice::END}, {"SpinHammerF1", "M_H_2", Choice::END}, {"SpinHammerF2", "M_H_2", Choice::END},
    {"SpinHammerF3", "M_H_2", Choice::END}, {"SpinHammerA4", "M_H_1", Choice::END}, {"SpinHammerK1", "M_H_1", Choice::END},
    {"SpinHammerB1", "M_H_5", Choice::BEGIN}, {"SpinHammerB2", "M_H_5", Choice::END}, {"SpinHammerB3", "M_H_5", Choice::END}, {"SpinHammerG1", "M_H_5", Choice::END},
    {"SpinHammerG2", "M_H_5", Choice::END}, {"SpinHammerG3", "M_H_5", Choice::END}, {"SpinHammerH1", "M_H_5", Choice::END}, {"SpinHammerH2", "M_H_5", Choice::END},
    {"SpinHammerH3", "M_H_5", Choice::END}, {"SpinHammerB4", "M_H_4", Choice::END}, {"SpinHammerL1", "M_H_4", Choice::END},
    {"SpinHammerC1", "M_H_8", Choice::BEGIN}, {"SpinHammerC2", "M_H_8", Choice::END}, {"SpinHammerC3", "M_H_8", Choice::END}, {"SpinHammerI1", "M_H_8", Choice::END},
    {"SpinHammerI2", "M_H_8", Choice::END}, {"SpinHammerI3", "M_H_8", Choice::END}, {"SpinHammerJ1", "M_H_8", Choice::END}, {"SpinHammerJ2", "M_H_8", Choice::END},
    {"SpinHammerJ3", "M_H_8", Choice::END}, {"SpinHammerD1", "M_H_8", Choice::END}, {"SpinHammerC4", "M_H_7", Choice::END}, {"SpinHammerM1", "M_H_7", Choice::END},
    {"SpinHammerD2", "M_H_7", Choice::END},
};

/** An animation of the character's own that is better than a recipe: the motion as this game's artists drew it. */
struct Own {
    const char* clip;  // ends with '*': the clips that begin like this
    const char* own;
};
const Own kLuigiOwn[] = {
    {"Belt_WaitA1", "WaitA1"}, {"WaitC1", nullptr}, {"Wait*", "WaitA1"}, {"Stop*", "StopA1"}, {"Title*", "Title_StopA1"}, {"Ending*", "Ending_StopA1"},
    {"WalkA1", "WalkA1"}, {"WalkE1", "WalkA1"}, {"Run*", "RunA1"}, {"JumpA1", "JumpA1"}, {"JumpA2", "JumpB1"}, {"DamageA1", "DamageA1"},
    {"SurpriseA1", "SurpriseA1"}, {"SurpriseB1", "SurpriseB1"}, {"SurpriseC1", "SurpriseA1"}, {"LookUp*", "SurpriseB1"}, {"WhyA1", "SurpriseB1"}, {"Stagger*", "SurpriseB1"},
    {"FightA1", "JumpA1"}, {"ShakeA1", "ScaredA1"}, {"Letter*", "Letter_ReadA1"}, {"ReceiveMailA3", "Letter_ReadA1"}, {"ReceiveMailA4", "Letter_ReadA1"},
    {"ReceiveMailB4", "Letter_ReadA1"}, {"ReceiveMailC4", "Letter_ReadA1"}, {"SitB1", "Sit_WaitA1"}, {"Photo*", "PhotoA1"}, {"Explain*", "TalkA1"},
};
const Own kPeachOwn[] = {
    {"Belt_WaitA1", "WaitA1"}, {"WaitC1", nullptr}, {"WaitD1", "WaitF1"}, {"Wait*", "WaitA1"}, {"Stop*", "StopA1"}, {"Title*", "Title_StopA1"},
    {"Ending*", "Ending_StopA1"}, {"WalkA1", "WalkA1"}, {"WalkE1", "WalkH1"}, {"RunB1", "RunF1"}, {"Run*", "RunA1"}, {"DamageA1", "DamageA1"},
    {"SurpriseA1", "SurpriseA1"}, {"SurpriseB1", "SurpriseA1"}, {"SurpriseC1", "SurpriseC1"}, {"LookUp*", "SurpriseA1"}, {"Stagger*", "PanicA1"},
    {"ShakeA1", "PanicA1"}, {"ItemA1", "ItemA1"}, {"ItemA2", "ItemA2"}, {"SleepA1", "SleepA1"}, {"SitB1", "Sit_WaitA1"}, {"YawnA1", "StretchA1"},
    {"Photo*", nullptr}, {"Explain*", "TalkA1"},
};
const Own kBowserOwn[] = {
    {"Belt_WaitA1", "WaitA1"}, {"WaitC1", nullptr}, {"WaitD1", "WaitD1"}, {"Wait*", "WaitA1"}, {"Stop*", "StopA1"}, {"Title*", "StopA1"},
    {"Ending*", "StopA1"}, {"WalkA1", "WalkA1"}, {"WalkE1", "WalkA1"}, {"Run*", "RunA1"}, {"JumpA1", "JumpA1"}, {"JumpA2", "JumpA2"},
    {"DamageA1", "DamageA1"}, {"SurpriseA1", "SurpriseA1"}, {"SurpriseB1", "SurpriseB1"}, {"SurpriseC1", "SurpriseC1"}, {"LookUp*", "SurpriseB1"},
    {"Stagger*", "DamageF1"}, {"ShakeA1", "DamageF1"}, {"ItemA1", "ItemA1"}, {"ItemA2", "ItemA2"}, {"SleepA1", "SleepA1"}, {"TiredA1", "TiredA1"},
    {"ConfusionA1", "ConfuseB1"}, {"PointToA1", "PointingA1"}, {"DamageA2", "DamageE1"}, {"DamageC1", "DamageD1"}, {"DamageE1", "DamageD1"},
    {"DownA1", "DamageB1"}, {"DownA2", "SleepB1"}, {"DownB1", "DamageB1"}, {"GetupA1", "ChangeA1"},
    {"Greeting*", "SmileA1"}, {"HammerShakeA2", "AttackB3"}, {"FightA1", "FightingA2"}, {"Photo*", nullptr}, {"WhyA1", "SurpriseB1"}, {"CrashA1", "DamageB1"}, {"SleepD1", "SleepB1"}, {"Explain*", "TalkA1"},
};
// What their backs have themselves
const Own kPeachBackOwn[] = {
    {"Wait*", "WaitA1"}, {"Stop*", "StopA1"}, {"WalkA1", "WalkA1"}, {"WalkB1", nullptr}, {"Run*", "RunA1"}, {"PushA1", "PushA1"},
    {"Sleep*", "SleepA1"}, {"Stagger*", "PanicA1"}, {"ShakeA1", "PanicB1"}, {"PanicB1", "PanicB1"}, {"YawnA1", "StretchA1"},
};
const Own kBowserBackOwn[] = {
    {"Wait*", "WaitA1"}, {"Stop*", "StopA1"}, {"WalkA1", "WalkA1"}, {"Run*", "RunA1"}, {"JumpA1", "JumpA1"}, {"JumpA2", "JumpA2"},
    {"Sleep*", "SleepA1"}, {"BoundA1", "BoundA1"}, {"BoundB1", "BoundA1"},
    {"TiredA1", "TiredA1"}, {"DamageA1", "DamageA1"}, {"DownA1", "DamageA1"}, {"GetupA1", "BoundA1"},
};

/** What the partners of this game play, and Luigi's in their places. */
const Row kFriendRows[] = {
    {"Walk*", "W_1"}, {"Run*", "R_1"}, {"JumpA1", "J_1A"}, {"JumpB1", "J_1A"}, {"JumpC1", "J_1A"}, {"Jump*", "J_1B"}, {"Fall*", "J_1B"},
    {"Sleep*", "N_1"}, {"Tired*", "D_2"}, {"Dead*", "D_3"}, {"Down*", "D_3"}, {"Overturn*", "D_3"}, {"Crash*", "D_3"},
    {"GuardA2", "G_2"}, {"Guard*", "G_1"}, {"ShellGuard*", "G_1"}, {"Item*", "I_1"}, {"ReceiveItem*", "I_1"}, {"Handover*", "I_1"},
    {"Command*", "C_1"}, {"AppealA2", "O_2"}, {"Appeal*", "O_1"}, {"Kiss*", "O_1"}, {"Amazed*", "Q_1"}, {"Panic*", "X_1"},
    // Goombella's book, the shell, the bombs and the acrobatics
    {"DictionaryA1", "A_4A"}, {"Dictionary*", "A_4B"}, {"ShellDamage*", "D_1"}, {"ShellA1", "F_3"}, {"Shell*", "F_3", Choice::END},
    {"AcrobatA1", "A_1A"}, {"Acrobat*", "A_1B"}, {"Letter*", "I_1", Choice::END}, {"BombA1", "A_2A"}, {"BombA2", "A_2B"}, {"Bomb*", "A_3A"},
    {"Juggling*", "A_2A"}, {"Throw*", "A_2B"},
    // The attacks
    {"AttackA1", "A_1A"}, {"AttackA*", "A_1B"}, {"AttackB1", "A_2A"}, {"AttackB*", "A_2B"}, {"AttackC1", "A_3A"}, {"AttackC*", "A_3B"},
    {"AttackD1", "A_2A"}, {"Attack*", "A_2B"},
};
/** These show what they feel, which the game has drawings of its own for: GLAD, CROSS and WORRIED. */
#define FRIEND_OWN(GLAD, CROSS, WORRIED)                                                                                              \
    {"Stop*", "StopA1"}, {"Title*", "StopA1"}, {"Wait*", "WaitA1"}, {"Talk*", "TalkA1"}, {"Damage*", "DamageA1"}, {"Bound*", "DamageA1"}, \
        {"Joy*", GLAD}, {"Fun*", GLAD}, {"Happy*", GLAD}, {"Photo*", GLAD}, {"Anger*", CROSS}, {"Fighting*", CROSS}, {"Shy*", WORRIED},    \
        {"Anxiety*", WORRIED}, {"Trouble*", WORRIED}, {"Sorrow*", WORRIED}, {"Tears*", WORRIED}, {"Surprise*", WORRIED}
const Own kBlooeyOwn[] = {FRIEND_OWN("HappyA1", "AngryA1", "AngryA1")};
const Own kJerryOwn[] = {FRIEND_OWN("DetermineA1", "DetermineA1", "FearA1")};
const Own kTorqueOwn[] = {FRIEND_OWN("StubbornA1", "AngryA1", "StubbornA1")};
const Own kHayzeeOwn[] = {FRIEND_OWN("HappyA1", "SmileA1", "SmileA1")};
const Own kScreamyOwn[] = {FRIEND_OWN("MustA1", "MustA1", "ThinkA1")};
#undef FRIEND_OWN

struct Cast {
    const char* file;
    const char* pack;
    const char* backPack;  // null: no back
    const Own* own;
    int ownCount;
    const Own* backOwn;
    int backOwnCount;
    const Row* rows;  // before those of all
    int rowCount;
    bool isFriend = false;  // a partner of Luigi's: only these rows, and what has none waits
};
const Cast kCasts[] = {
    {"LUG", "luigi", nullptr, kLuigiOwn, COUNT(kLuigiOwn), nullptr, 0, kSwingRows, COUNT(kSwingRows)},
    {"PCH", "peach", "peach_r", kPeachOwn, COUNT(kPeachOwn), kPeachBackOwn, COUNT(kPeachBackOwn), nullptr, 0},
    {"KPA", "bowser", "bowser_r", kBowserOwn, COUNT(kBowserOwn), kBowserBackOwn, COUNT(kBowserBackOwn), kSwingRows, COUNT(kSwingRows)},
    {"GESK", "c_lp_gesso", nullptr, kBlooeyOwn, COUNT(kBlooeyOwn), nullptr, 0, kFriendRows, COUNT(kFriendRows), true},
    {"BOMC", "c_lp_bom", nullptr, kJerryOwn, COUNT(kJerryOwn), nullptr, 0, kFriendRows, COUNT(kFriendRows), true},
    {"METT", "c_lp_met", nullptr, kTorqueOwn, COUNT(kTorqueOwn), nullptr, 0, kFriendRows, COUNT(kFriendRows), true},
    {"RKG", "c_lp_pansy", nullptr, kHayzeeOwn, COUNT(kHayzeeOwn), nullptr, 0, kFriendRows, COUNT(kFriendRows), true},
    {"SKR", "c_lp_moa", nullptr, kScreamyOwn, COUNT(kScreamyOwn), nullptr, 0, kFriendRows, COUNT(kFriendRows), true},
};

/** `pattern` can end with "*". */
bool Fits(const char* pattern, const char* clip) {
    const size_t length = strlen(pattern);
    return length > 0 && pattern[length - 1] == '*' ? strncmp(pattern, clip, length - 1) == 0 : strcmp(pattern, clip) == 0;
}

const Own* FindOwn(const Own* list, int count, const char* clip) {
    for (int i = 0; i < count; i++) {
        if (Fits(list[i].clip, clip)) {
            return &list[i];
        }
    }
    return nullptr;
}

const Row* FindRow(const Row* list, int count, const char* clip) {
    for (int i = 0; i < count; i++) {
        if (Fits(list[i].clip, clip)) {
            return &list[i];
        }
    }
    return nullptr;
}

/** The name of `recipe`, or of its battle form, that `pack` has; null for none. */
const char* FindRecipe(const Pack& pack, const char* recipe, bool isBattle) {
    static std::map<std::string, std::string> s_Names;  // (so that they stay)
    const std::string name = recipe;
    for (const std::string& tried : {name + "@b", name}) {
        // (The hammer's have other meanings in battles: those are asked for by their whole names.)
        if ((isBattle || tried == name) && (tried == name || name.compare(0, 4, "M_H_") != 0) && pack.find(tried) != nullptr) {
            return (s_Names[tried] = tried).c_str();
        }
    }
    return nullptr;
}

}  // namespace

const Rig* GetRig(const char* file, bool backRecipe) {
    if (strcmp(file, "LUG") == 0) {
        return &kLuigi;
    }
    static const std::pair<const char*, const Rig*> s_Friends[] = {
        {"GESK", &kBlooey}, {"BOMC", &kJerry}, {"METT", &kTorque}, {"RKG", &kHayzee}, {"SKR", &kScreamy},
    };
    for (const auto& [name, rig] : s_Friends) {
        if (strcmp(file, name) == 0) {
            return rig;
        }
    }
    if (strcmp(file, "PCH") == 0) {
        return &kPeach;
    }
    if (strcmp(file, "PCH_Back") == 0) {
        return backRecipe ? &kPeachBack : &kPeachTurned;
    }
    if (strcmp(file, "KPA") == 0) {
        return &kBowser;
    }
    if (strcmp(file, "KPA_Back") == 0) {
        return backRecipe ? &kBowserBack : &kBowserTurned;
    }
    return nullptr;
}

bool Choose(const char* file, bool isBack, bool isBattle, const char* clip, Choice* out) {
    *out = {nullptr, nullptr, Choice::PLAY, Choice::STANDS};
    for (const Cast& cast : kCasts) {
        if (strcmp(cast.file, file) != 0) {
            continue;
        }
        const Own* own = isBack ? FindOwn(cast.backOwn, cast.backOwnCount, clip) : FindOwn(cast.own, cast.ownCount, clip);
        if (own != nullptr && own->own != nullptr) {
            out->own = own->own;
            return true;
        }
        const Row* row = FindRow(cast.rows, cast.rowCount, clip);
        if (cast.isFriend) {
            out->recipe = row != nullptr ? FindRecipe(GetPack(cast.pack), row->recipe, false) : nullptr;
            out->own = out->recipe == nullptr ? "WaitA1" : nullptr;
            out->how = row != nullptr ? row->how : Choice::PLAY;
            return true;
        }
        row = row != nullptr ? row : FindRow(kRows, COUNT(kRows), clip);
        if (row == nullptr || row->recipe == nullptr) {
            return false;
        }
        out->how = row->how;
        out->carry = row->carry;
        std::string name = isBattle && row->battle != nullptr ? row->battle : row->recipe;
        if (isBack && name.back() != 'R' && name.find('@') == std::string::npos) {
            out->recipe = FindRecipe(GetPack(cast.backPack), (name + "R").c_str(), false);
        }
        if (out->recipe == nullptr && isBack) {
            out->recipe = FindRecipe(GetPack(cast.backPack), name.c_str(), false);
        }
        if (out->recipe == nullptr) {
            out->recipe = FindRecipe(GetPack(cast.pack), name.c_str(), isBattle);
        }
        if (out->recipe == nullptr && name.back() == 'R') {
            name.pop_back();
            out->recipe = FindRecipe(GetPack(cast.pack), name.c_str(), isBattle);
        }
        return out->recipe != nullptr;
    }
    return false;
}

}  // namespace play_as_anims
}  // namespace pce

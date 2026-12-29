// The battle's globals and tables.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/break_slot.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/sac/sac.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "snd/snd.h"

namespace wld {
namespace btl {

namespace ac {
s32 TimingWideMain();
s32 TimingWideResult();
void TimingWideStop();
s32 KeepLeftMain();
s32 KeepLeftResult();
void KeepLeftStop();
s32 RepeatDlyMain();
s32 RepeatDlyResult();
void RepeatDlyStop();
s32 RepeatDlyLvMain();
s32 RepeatDlyLvResult();
void RepeatDlyLvStop();
s32 GaugeTimingMain();
s32 GaugeTimingResult();
void GaugeTimingStop();
s32 GaugeTiming2Main();
s32 GaugeTiming2Result();
void GaugeTiming2Stop();
s32 PendulumCraneTimingMain();
s32 PendulumCraneTimingResult();
void PendulumCraneTimingStop();
s32 AirGaugeMain();
s32 AirGaugeResult();
void AirGaugeStop();
s32 ButtonDownMain();
s32 ButtonDownResult();
void ButtonDownStop();
s32 PowerGaugeMain();
s32 PowerGaugeResult();
void PowerGaugeStop();
s32 PowerGaugeLv2Main();
s32 PowerGaugeLv2Result();
void PowerGaugeLv2Stop();
s32 SignalTimingMain();
s32 SignalTimingResult();
void SignalTimingStop();
s32 ShotMain();
s32 ShotResult();
void ShotStop();
s32 ShotTargetMain();
s32 ShotTargetResult();
void ShotTargetStop();
s32 MonosiriTargetMain();
s32 MonosiriTargetResult();
void MonosiriTargetStop();
}  // namespace ac

ACEntry g_ACTable[] = {
    {1, ac::TimingASetup, ac::TimingAMain, ac::TimingAResult, nullptr, ac::TimingAStop},
    {2, nullptr, ac::TimingWideMain, ac::TimingWideResult, nullptr, ac::TimingWideStop},
    {3, nullptr, ac::KeepLeftMain, ac::KeepLeftResult, nullptr, ac::KeepLeftStop},
    {4, nullptr, ac::RepeatDlyMain, ac::RepeatDlyResult, nullptr, ac::RepeatDlyStop},
    {5, nullptr, ac::RepeatDlyLvMain, ac::RepeatDlyLvResult, nullptr, ac::RepeatDlyLvStop},
    {6, nullptr, ac::GaugeTimingMain, ac::GaugeTimingResult, nullptr, ac::GaugeTimingStop},
    {7, nullptr, ac::GaugeTiming2Main, ac::GaugeTiming2Result, nullptr, ac::GaugeTiming2Stop},
    {8, nullptr, ac::PendulumCraneTimingMain, ac::PendulumCraneTimingResult, nullptr, ac::PendulumCraneTimingStop},
    {9, nullptr, ac::AirGaugeMain, ac::AirGaugeResult, nullptr, ac::AirGaugeStop},
    {10, nullptr, ac::ButtonDownMain, ac::ButtonDownResult, nullptr, ac::ButtonDownStop},
    {11, nullptr, ac::PowerGaugeMain, ac::PowerGaugeResult, nullptr, ac::PowerGaugeStop},
    {12, nullptr, ac::PowerGaugeLv2Main, ac::PowerGaugeLv2Result, nullptr, ac::PowerGaugeLv2Stop},
    {13, nullptr, ac::SignalTimingMain, ac::SignalTimingResult, nullptr, ac::SignalTimingStop},
    {14, nullptr, ac::ShotMain, ac::ShotResult, nullptr, ac::ShotStop},
    {15, nullptr, ac::ShotTargetMain, ac::ShotTargetResult, nullptr, ac::ShotTargetStop},
    {16, nullptr, ac::MonosiriTargetMain, ac::MonosiriTargetResult, nullptr, ac::MonosiriTargetStop},
    {0, nullptr, nullptr, nullptr, nullptr, nullptr},
};

nn::mem::StandardAllocator g_BattleAllocator;
__attribute__((visibility("hidden"))) void* g_BattleHeap;

ACHelpDisp g_ACHelpDisp;
bool g_ACHelpOpen;
WeaponTargetWork g_WeaponTargetWork;
BtlPad g_BtlPads[BTL_PAD_MAX];
s32 g_BtlPadStickThreshold = 30;

// The audience's fade time is the sound system's normal fade time.
s32& g_AudienceNoizeFadeTime = snd::SND_FADE_NORMAL;

AudienceKindParam g_AudienceKindParams[AUDIENCE_KIND_NUM] = {
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 3.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 3.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 3.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 0.0f, 3e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 2e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 1e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 2e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{1u}, nullptr, nullptr, 0.0f, 5e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 0.0f, 2e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 0.0f, 4e+01f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
    {{0u}, nullptr, nullptr, 1e+01f, 25.0f, 1.0f, nullptr, nullptr},
};

BreakSlotWork g_BreakSlotWork;

u8 g_RainbowStep;
u8 g_RainbowR = 255;
u8 g_RainbowG = 192;
u8 g_RainbowB = 192;

extern const char* g_ItemWeaponCookingItem = "ITEM_WEAPON_COOKING_ITEM";
extern const char* g_WeaponNormalCharge = "OTHER_WEAPON_NORMAL_CHARGE";
extern const char* g_WeaponNormalChargeP = "OTHER_WEAPON_NORMAL_CHARGE_P";
extern const char* g_WeaponSuperCharge = "OTHER_WEAPON_SUPER_CHARGE";
extern const char* g_WeaponSuperChargeP = "OTHER_WEAPON_SUPER_CHARGE_P";
extern const char* g_Weapon2kaiItem = "OTHER_WEAPON_2KAI_ITEM";
extern const char* g_Weapon3kaiItem = "OTHER_WEAPON_3KAI_ITEM";

extern const char* g_MarioWeaponJump[3] = {"MARIO_WEAPON_NORMAL_JUMP", "MARIO_WEAPON_KURURIN_JUMP", "MARIO_WEAPON_JYABARA_JUMP"};
// The first strikes with the hammer: spin, ultra, normal (which has no weapon of its own).
extern const char* g_MarioWeaponFirstHammer[3] = {"MARIO_WEAPON_FIRST_KAITEN_HAMMER", "MARIO_WEAPON_FIRST_ULTRA_HAMMER", "MARIO_WEAPON_NORMAL_HAMMER"};
extern const char* g_MarioWeaponHammer[3] = {"MARIO_WEAPON_NORMAL_HAMMER", "MARIO_WEAPON_KAITEN_HAMMER", "MARIO_WEAPON_ULTRA_HAMMER"};
extern const char* g_SuperActionWeapons[16] = {
    "MARIO_WEAPON_GENKI0", "MARIO_WEAPON_DEKA", "MARIO_WEAPON_BAKUGAME", "MARIO_WEAPON_MUKI",
    "MARIO_WEAPON_SCISSOR", "MARIO_WEAPON_GENKI1", "MARIO_WEAPON_SUKI", "MARIO_WEAPON_ZUBASTAR",
};

extern const char* PARTY_WEAPON_PNK_FIRST_ATTACK = "PARTY_WEAPON_PNK_FIRST_ATTACK";
extern const char* PARTY_WEAPON_PBM_FIRST = "PARTY_WEAPON_PBM_FIRST";

// The partners' entries, by TransPartyId.
data::ENTRYUNIT g_PartyEntryUnits[PARTY_KEEP_MAX] = {
    {"クリスチーヌ", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"ノコタロウ", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"チビヨッシー", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"クラウダ", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"ビビアン", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"バレル", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
    {"チュチュリーナ", 0, 0x04000002, math::Vec3(1e+03f, 0.0f, 1e+03f)},
};

namespace sac {

extern const char* const g_StarModelNames[] = {
    "ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
    "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR",
};

}  // namespace sac

namespace ui {

// The break slot's state is the first members of g_BreakSlotWork.
s32& g_BreakSlotFlags = reinterpret_cast<s32&>(g_BreakSlotWork.m_Flags);
s32& g_BreakSlotBreakTurn = g_BreakSlotWork.m_BreakTurn;
bool& g_BreakSlotBingoIn = reinterpret_cast<bool&>(g_BreakSlotWork.m_BingoIn);

}  // namespace ui

namespace weapon {

// The partners' weapons by name (win_party.cpp lists them).
extern const char* PARTY_WEAPON_PKR_NORMAL_JUMP = "PARTY_WEAPON_PKR_NORMAL_JUMP";
extern const char* PARTY_WEAPON_PKR_MONOSIRI = "PARTY_WEAPON_PKR_MONOSIRI";
extern const char* PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI = "PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI";
extern const char* PARTY_WEAPON_PKR_KISS = "PARTY_WEAPON_PKR_KISS";
extern const char* PARTY_WEAPON_PNK_NORMAL_ATTACK = "PARTY_WEAPON_PNK_NORMAL_ATTACK";
extern const char* PARTY_WEAPON_PNK_SYUBIBIN_KOURA = "PARTY_WEAPON_PNK_SYUBIBIN_KOURA";
extern const char* PARTY_WEAPON_PNK_LV2 = "PARTY_WEAPON_PNK_LV2";
extern const char* PARTY_WEAPON_PNK_LV3_TSURANUKI = "PARTY_WEAPON_PNK_LV3_TSURANUKI";
extern const char* PARTY_WEAPON_PWD_NORMAL = "PARTY_WEAPON_PWD_NORMAL";
extern const char* PARTY_WEAPON_PWD_LV1 = "PARTY_WEAPON_PWD_LV1";
extern const char* PARTY_WEAPON_PWD_LV2 = "PARTY_WEAPON_PWD_LV2";
extern const char* PARTY_WEAPON_PWD_LV3_KUMO = "PARTY_WEAPON_PWD_LV3_KUMO";
extern const char* PARTY_WEAPON_PYS_NORMAL = "PARTY_WEAPON_PYS_NORMAL";
extern const char* PARTY_WEAPON_PYS_LV1_SHOT = "PARTY_WEAPON_PYS_LV1_SHOT";
extern const char* PARTY_WEAPON_PYS_LV2_MINIMINI = "PARTY_WEAPON_PYS_LV2_MINIMINI";
extern const char* PARTY_WEAPON_PYS_LV3 = "PARTY_WEAPON_PYS_LV3";
extern const char* PARTY_WEAPON_PTR_NORMAL = "PARTY_WEAPON_PTR_NORMAL";
extern const char* PARTY_WEAPON_PTR_LV1 = "PARTY_WEAPON_PTR_LV1";
extern const char* PARTY_WEAPON_PTR_LV2 = "PARTY_WEAPON_PTR_LV2";
extern const char* PARTY_WEAPON_PTR_LV3 = "PARTY_WEAPON_PTR_LV3";
extern const char* PARTY_WEAPON_PBM_NORMAL = "PARTY_WEAPON_PBM_NORMAL";
extern const char* PARTY_WEAPON_PBM_LV1 = "PARTY_WEAPON_PBM_LV1";
extern const char* PARTY_WEAPON_PBM_LV2 = "PARTY_WEAPON_PBM_LV2";
extern const char* PARTY_WEAPON_PBM_LV3 = "PARTY_WEAPON_PBM_LV3";
extern const char* PARTY_WEAPON_PCR_NORMAL_L = "PARTY_WEAPON_PCR_NORMAL_L";
extern const char* PARTY_WEAPON_PCR_STEAL = "PARTY_WEAPON_PCR_STEAL";
extern const char* PARTY_WEAPON_PCR_MADOWASE = "PARTY_WEAPON_PCR_MADOWASE";
extern const char* PARTY_WEAPON_PCR_KISS = "PARTY_WEAPON_PCR_KISS";

}  // namespace weapon

namespace data {

res::ResHandle& g_DropDataRes = g_HeartParamDataRes;

}  // namespace data

namespace unit {

res::ResHandle g_SubScript;
res::ResHandle g_ItemScript;

namespace enemy {
extern data::BATTLEDATA togezo_data_table[];
}  // namespace enemy

// The hyper togezo's fixed data; its events are the togezo's.
data::UNITFIXDATA unit_hyper_togezo("ENEMY_HYPER_TOGEZO_BASIC_PARAM", 0, "ENEMY_HYPER_TOGEZO_REGIST_STATUS", 1, "hyperTogezo_parts", "hyperTogezo_init_event", enemy::togezo_data_table);

}  // namespace unit
}  // namespace btl
}  // namespace wld

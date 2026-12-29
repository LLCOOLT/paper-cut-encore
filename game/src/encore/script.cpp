// The script modules' globals.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "script/gor_Irai.h"
#include "script/tou_main.h"
#include "script/uranaisi.h"

namespace bom_01 {
struct Bom;
Bom* g_Bom;
}  // namespace bom_01

namespace dou_10 {
struct EntryMgr;
EntryMgr* g_EntryMgr;
}  // namespace dou_10

namespace eki_00 {

struct Moamoa;
Moamoa* g_Moamoa;

// The layout of eki_00.cpp's type, which only that file declares.
struct KindAnime {
    const char* chr;
    const char* anime;
};
// The third entry is the first bytes of the table after the original's two, where a kind of 2 reads.
extern const KindAnime s_KindAnimes[] = {
    {"モアモア", "N_WaitA1"}, {"モアモア", "N_DamageA1"}, {"カロン", "N_RunA1"},
};

}  // namespace eki_00

namespace gor_Irai {
IraiWork* g_Work;
s32 g_Wrk00;
s32 g_Wrk11;
}  // namespace gor_Irai

namespace inn {
struct InnInfo;
InnInfo* g_Inn;
}  // namespace inn

namespace jin_07 {
s32 g_OutBoxNum;
s32 g_EndProcNum;
}  // namespace jin_07

namespace muj_00 {
struct TobiWork;
s32 g_ActionMode;
s32 g_Dai3Anime;
const u16* g_Dai3AnimeOverride[12];
const u16* g_SuifuAnimeOverride[12];
bool g_AvoidCamera;
f32 g_AvoidRadius;
f32 g_AdjustRates[5];
TobiWork* g_TobiWork;
}  // namespace muj_00

namespace muj_20 {
s32 g_BodyAttackHits;
s32 g_BodyAttackCount;
f32 g_LeaveDistance;
}  // namespace muj_20

namespace rsh_00 {
struct MoamoaWork;
MoamoaWork* g_MoamoaWork;
}  // namespace rsh_00

namespace tou_main {
Ranking g_Ranking;
}  // namespace tou_main

namespace uranaisi {
// The price of a reading by its kind (kind 0 is worked out from Mario's level instead).
extern const s32 g_Prices[] = {5, 5, 10};
}  // namespace uranaisi

namespace yuu_03 {

struct RunnerData;
// The layout of yuu_03.cpp's type, which only that file declares.
struct Runners {
    s32 m_Kino;
    s32 m_Chu;
    s32 m_Bom;
    s32 m_L;
    s32 m_N;
    s32 m_J;
};

bool g_RacePlaying;
u8 g_RaceFinished;
const RunnerData* g_RunnerData[6];
Runners g_Runners;
s16 g_Course[6][78];
s32 g_TouchCount;

}  // namespace yuu_03

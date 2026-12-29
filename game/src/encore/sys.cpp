// Globals of the system, scene, fade, graphics and debug parts.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "collision/hit/shape_obj_manager.h"
#include "dbg/draw_manager.h"
#include "dbg/mobj_key.h"
#include "fade/fade.h"
#include "fs/gfx_file.h"
#include "gfx/manager.h"
#include "gfx/srt.h"
#include "gfx/task.h"
#include "scene/scene.h"
#include "scene/startup_data.h"
#include "script/game.h"
#include "ui/hud/hud.h"
#include "ui/software_keyboard.h"
#include "wld/btl/data/blend_mm.h"
#include "wld/fld/item/manager.h"

fs::BntxFile* g_BattleIconFile;
fs::BntxFile* g_Icon3dFile;

__attribute__((visibility("hidden"))) char g_HelpText[0xa00];
namespace wld {
namespace btl {
namespace data {
extern res::ResHandle s_BlendMMDataRes;
}  // namespace data
}  // namespace btl
}  // namespace wld
wld::res::ResHandle& g_BlendMMDataRes = wld::btl::data::s_BlendMMDataRes;

extern "C" const f32 g_AtanOctantTable[91] = {
    1.0f, 1.273187f, 1.27303f, 1.272768f, 1.272402f, 1.271932f, 1.271358f, 1.270681f, 1.269902f, 1.269021f,
    1.268038f, 1.266956f, 1.265774f, 1.264494f, 1.263116f, 1.261643f, 1.260075f, 1.258413f, 1.256659f, 1.254815f,
    1.252881f, 1.250859f, 1.248752f, 1.24656f, 1.244285f, 1.241929f, 1.239494f, 1.236981f, 1.234393f, 1.231731f,
    1.228997f, 1.226192f, 1.22332f, 1.220382f, 1.217379f, 1.214315f, 1.211189f, 1.208006f, 1.204766f, 1.201471f,
    1.198124f, 1.194727f, 1.191281f, 1.187787f, 1.18425f, 1.180669f, 1.177047f, 1.173386f, 1.169687f, 1.165952f,
    1.162184f, 1.158384f, 1.154553f, 1.150693f, 1.146806f, 1.142893f, 1.138957f, 1.134998f, 1.131018f, 1.127019f,
    1.123002f, 1.118969f, 1.11492f, 1.110858f, 1.106783f, 1.102697f, 1.098601f, 1.094496f, 1.090384f, 1.086266f,
    1.082142f, 1.078014f, 1.073883f, 1.06975f, 1.065616f, 1.061482f, 1.057348f, 1.053216f, 1.049087f, 1.04496f,
    1.040838f, 1.036721f, 1.03261f, 1.028504f, 1.024406f, 1.020316f, 1.016234f, 1.01216f, 1.008097f, 1.004043f,
    1.0f,
};

namespace sys {

nn::settings::Language g_Language;
nn::settings::LanguageCode g_LanguageCode;

// The layout of main_loop.cpp's type, which only that file declares.
struct StartText {
    bool m_IsSet;
    u32 pad_04;
    s32 m_Code;
    void* m_Data;
    s32 m_Length;
    char* m_Text;
    char m_Buffer[0x200];
};
static_assert(sizeof(StartText) == 0x228, "StartText layout");
StartText g_StartText;

}  // namespace sys

// The keyboard's language is the game's language.
s32& s_KeyboardLanguage = reinterpret_cast<s32&>(sys::g_Language);

namespace scene {

s32 g_SceneEntryCount;
// Room for the registered scenes and the closing null (seven scenes register themselves).
const SceneEntry* g_SceneEntries[16];
StartupData* g_StartupData = &g_StartupDataInstance;
bool g_IsBootStarted;

}  // namespace scene

namespace fade {

s32 FADE_TIME_SLOW = 1000;
s32 FADE_TIME_NORMAL = 500;
s32 FADE_TIME_FAST = 266;
s32 FADE_TIME_VERY_FAST = 100;
s32 FADE_TIME_IMMEDIATE = 0;

}  // namespace fade

namespace gfx {

Manager* g_Manager;
TaskManager* g_TaskManager;
bool g_SrtAlwaysDirty;


}  // namespace gfx

namespace dbg {

DrawManager* g_DrawManager;

namespace mobj {

// The same pointer as the field items' manager: collect() uses no data.
CollectedManager*& g_CollectedManager = reinterpret_cast<CollectedManager*&>(wld::fld::item::g_Manager);

}  // namespace mobj
}  // namespace dbg

namespace collision {
namespace hit {

ShapeObjManager* g_ShapeObjManager;

}  // namespace hit
}  // namespace collision

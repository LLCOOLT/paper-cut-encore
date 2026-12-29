// The world's globals and tables.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "wld/chr/manager.h"
#include "wld/cam/road_camera.h"
#include "wld/chr/chr.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/col/manager.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"
#include "wld/fld/sentai/puni/manager.h"
#include "wld/manager.h"
#include "wld/res/manager.h"

namespace wld {

GfxObj* g_GfxObj;

namespace res {
Manager* g_Manager;
}  // namespace res

namespace cam {

f32 g_RoadProbeRadius = 0.5f;

bool g_DefaultDisableShiftX;
f32 g_DefaultShiftXRate = 0.1f;
f32 g_DefaultShiftXViewRate = 1e+01f;
f32 g_DefaultShiftReserveCount = 3e+02f;
f32 g_DefaultShiftMaxSpeed = 2.0f;
f32 g_DefaultShiftMaxAccel = 0.001f;
bool g_DefaultDisableShiftY = true;
f32 g_DefaultShiftYRate = 0.15f;
f32 g_DefaultShiftYViewRate = 5.0f;

}  // namespace cam

namespace chr {

extern const char* const g_MaterialNames[MATERIAL_NAME_COUNT] = {
    "Plain", "Turf", "Grass", "Grass2", "Stone", "Wood", "WoodPlate", "Metal", "MetalPlate", "Sand", "Water",
    "Ice", "Snow", "ClothThick", "Gravel", "ConcreteTube", "Flower", "Leaf", "Soil", "Glass", "PaperTape", "Hole",
    "Tatami", "Pottery", "Lava", "RealSoil", "RealIce", "RealWater", "Oil", "WaterShallow", "Tree", "TreeSlim",
    "PampasGrass", "SquidInk", "TreeBig", "Bush", "Wire", "StoneProcess", "Cloth", "Gold", "Mud", "Thorn",
    "MagicCircle", "SoilHard", "Plastic", "Cardboard", "MetalChain", "ClothHard", "ClothSoft", "Paper",
    "PaperThick", "PotteryBig", "Rubber", "MetalFence", "HighGrass", "Brick", "GenericHard", "GenericSoft",
    "JungleGrass", "Ash", "RoofingTile", "SpecialUsage1", "SpecialUsage2", "SpecialUsage3", "SpecialUsage4",
    "RealOil", "Rope", "MagicCircleIce", "Momiji", "Vinyl", "LeafFallen", "Replicate", "Bamboo", "Straw",
    "RoofingTileWood", "MetalCan", "MetalCanSmall", "ClothExtraThick", "WetLand", "WaterRunning", "HighGrass2",
    "MarioObject", "GlassBroken", "IceNoSlip", "StonePlate", "MetalHollow", "MetalHollowBig", "MetalHollowSmall",
    "MetalPipe", "MetalPipeBig", "MetalPipeSmall", "WoodRattle", "StoneRattle", "ClothThickHard",
    "LeafFallenWater", "ClothExtraThickHard", "PotteryRattle", "Plant", "BrickRattle", "WaterDeep", "SoilSoft",
    "MetalPlateThin", "WaterSoap", "FlowerCarpet", "Asparagus", "VineWonder", "Hologram", "Melon", "ConcretePlate",
    "SoilLittleSoft", "Tile", "Concrete", "GoldCoin", "LiquidSticky", "AnotherDimension", "PotteryBigHollow",
    "PlasticRattle", "PaintRed", "PaintBlue", "Nothing", "MetalWire", "Bone", "WaterShallowThick",
    "MetalPlateThick", "MetalFrame", "Ivy", "AcrylicPlate", "MetalPlatePunched", "MetalLump", "GoldCoinPile",
    "WaterShallowNoEffect", "Shell",
};

// footprints.cpp declares this table as words and reads it as these.
extern const Footprints::Data s_FootprintsData[] = {

    {"contents:/mobj/bom/Mobj_FootprintsA_R.bfres", "contents:/mobj/bom/Mobj_FootprintsA_L.bfres", 1e+01f, 0.2f, 3e+03f, 1.0f, 2.4f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsA_R.bfres", "contents:/mobj/bom/Mobj_FootprintsA_L.bfres", 11.0f, 0.4f, 3e+03f, 1.0f, 2.4f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsA_R.bfres", "contents:/mobj/bom/Mobj_FootprintsA_L.bfres", 8.5f, 0.2f, 3e+03f, 1.0f, 1.1f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsB_R.bfres", "contents:/mobj/bom/Mobj_FootprintsB_L.bfres", 8.0f, 0.5f, 3e+03f, 1.0f, 1.5f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsB_R.bfres", "contents:/mobj/bom/Mobj_FootprintsB_L.bfres", 1e+01f, 0.5f, 3e+03f, 1.0f, 1.9f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsC_R.bfres", "contents:/mobj/bom/Mobj_FootprintsC_L.bfres", 1e+01f, 0.3f, 3e+03f, 1.0f, 1.4f, 500},
    {"contents:/mobj/bom/Mobj_FootprintsA_R.bfres", "contents:/mobj/bom/Mobj_FootprintsA_L.bfres", 8.5f, 0.2f, 3e+03f, 1.0f, 1.4f, 500},
};

}  // namespace chr

namespace fld {

Manager* g_Instance;

namespace cases {
Manager* g_Manager;
}  // namespace cases
namespace col {
Manager* g_Manager;
}  // namespace col
namespace gmap {
Manager* g_Manager;
}  // namespace gmap
namespace item {
Manager* g_Manager;
}  // namespace item
namespace maplink {
Manager* g_Instance;
}  // namespace maplink
namespace mobj {
Manager*& g_Manager = reinterpret_cast<Manager*&>(chr::g_Manager);
}  // namespace mobj
namespace npc {
Manager* g_Manager;
}  // namespace npc
namespace sentai {
namespace puni {
Manager* g_Manager;
}  // namespace puni
}  // namespace sentai

namespace party {

Manager* g_Manager;

extern const char* const g_PartyNames[pouch::PARTY_COUNT] = {
    "なし", "クリスチーヌ", "ノコタロウ", "バレル", "チビヨッシー", "クラウダ", "ビビアン", "チュチュリーナ",
};

extern const char* const g_ExPartyNames[EX_PARTY_NAME_COUNT] = {
    "なし", "タマゴ", "EXPARTY_MARCO", "EXPARTY_GUIDE", "フランクリ", "盗賊段子分", "EXPARTY_CHRISTINE", "EXPARTY_NOKOTARO",
    "EXPARTY_BARREL", "EXPARTY_YOSHI", "EXPARTY_CLOUD", "EXPARTY_VIVIAN", "EXPARTY_CHUCHULINA",
};

}  // namespace party

namespace player {

Manager* g_Manager;

extern const ActionParam g_ActionParam = {
    {0x00, 0x00, 0x00, 0xbe}, 2.0f, 3.0f, 2.0f, 5.0f, {0x00, 0x00, 0x80, 0x3f}, 8, 1.5f, 8.0f, 8, 8, 1e+02f, 0.75f,
    {0x0c, 0x00, 0x00, 0x00}, 4.0f, 0.0f, 3e+01f,
    {0x00, 0x00, 0xa0, 0x3f, 0x00, 0x00, 0x70, 0x41, 0x00, 0x00, 0x00, 0x00},
};

}  // namespace player
}  // namespace fld
}  // namespace wld

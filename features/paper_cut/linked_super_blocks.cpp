// Super Blocks for Paper Mario 64's partners, and their Ultra Stone (Paper Cut's rank_blocks_pc.c and rank_blocks_aurora.c).
//
// Sixteen rooms have one, each from a point of the story on: the game's own block with a Shine Sprite, at the height the game hangs
// them. Mario hits it and picks a partner of the other game, who goes up a rank; the block is gone for good. The second rank needs the
// Ultra Stone, which lies on Keelhaul Key, or Merlon's. Which blocks were used and the stone are in the save (port/save_words.h).
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "linked_health.h"
#include "linked_members.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "pages/pages.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pm64_music.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "text_tags.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"

namespace {

using namespace pce;

/** The rooms, the story's point in the GameCube version's numbers (modes::GetStory), and the floor of this game's own room. */
struct Block {
    const char* map;
    int story;
    f32 x, y, z;
};
const Block BLOCKS[] = {
    {"tik_01", 7, -16, 0, 10},      {"tik_02", 126, 3, 0, 7.2f}, {"hei_00", 23, 13, -5, 3.8f},      {"nok_00", 70, 11, 0, 11},
    {"win_00", 71, 12, 0, 1},       {"win_04", 126, 17, 4, 11.4f},   {"tou_01", 127, -11, 0, 12.8f},    {"tou_02", 172, 11.8f, 0, 4.8f},
    {"usu_00", 178, -13.9f, 0, 9.2f}, {"jin_00", 229, 6.3f, 0, 1.6f}, {"muj_00", 239, -11, -5, 12.9f},   {"muj_01", 281, 11, 0, 4.6f},
    {"eki_00", 282, -4, 0, 2.4f},   {"pik_00", 338, -7.3f, 0, 2.7f}, {"bom_01", 353, 12, 0, 3},        {"moo_00", 358, 8.2f, 0.2f, 8.2f},
};
const int BLOCK_COUNT = sizeof(BLOCKS) / sizeof(BLOCKS[0]);
const f32 HEIGHT = 6.0f;  // over the floor
const Block STONE = {"muj_01", 239, 18, 0, 4};
const char* const STONE_ITEM = "ITEM_KEY_MIRACLEORB";

int s_Here = -1;       // the block of this room
int s_Picked = 0;      // the member who was picked, 0: none
std::string s_Map;
int s_StonesBefore = -1;  // how many of the item Mario has while ours lies in the room, -1: it doesn't

const as::ScriptHandle& GetScript() {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/linked_super_blocks.as");
    }
    return s_Script;
}

int GetMember(int partner) { return PORT_MEMBER_PM64_FIRST + partner - 1; }

bool HasStone() { return portSaveFlag(PORT_GSWF_ULTRA_STONE_FIRST) != 0 || pouch::g_Switch->getGswf("GSWF_GOR_01_POWERUPYA_USTONE"); }

bool CanGrow(int member) {
    const int rank = linked::GetRank(member);
    return linked::IsAvailable(member) && (rank == 0 || (rank == 1 && HasStone()));
}

bool IsOneBelowUltra() {
    for (int partner = 1; partner < PM64_PARTNER_COUNT; partner++) {
        if (linked::GetRank(GetMember(partner)) < 2) {
            return true;
        }
    }
    return false;
}

bool IsThere(int block) {
    return portSaveFlag(PORT_GSWF_SUPER_BLOCKS_FIRST + block) == 0 && modes::HasReached(BLOCKS[block].story) && IsOneBelowUltra();
}

std::u16string GetWord(const char* english) { return paper_cut::ToGameText(portTr(english)); }

/** Runs a function of the script under a name of its own: a room can have the block and the stone, and a name runs once at a time. */
void Run(const char* name, const char* declaration) {
    if (GetScript().get() != nullptr) {
        as::g_Manager->createNamedContext(name, GetScript(), declaration, 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

features::EachFrame s_Frame([] {
    if (s_StonesBefore >= 0 && features::IsInGame() && features::IsFieldFree() && pouch::g_PouchData->checkItem(STONE_ITEM) > s_StonesBefore) {
        // It isn't the story's: every partner of the other game may use it, and it doesn't stay in the bag.
        s_StonesBefore = -1;
        pouch::g_PouchData->removeItem(STONE_ITEM);
        portSaveFlagPut(PORT_GSWF_ULTRA_STONE_FIRST, 1);
        fprintf(stderr, "[super block] the Ultra Stone is found\n");
        pages::OpenText(GetWord("With it, the Super Blocks can raise your Paper Mario 64 partners to Ultra rank."));
        Run("linked_stone_said", "void super_blocks::SayWhatFor()");
        return;
    }
    if (!features::IsInGame() || wld::fld::g_Manager->m_MaplinkManager == nullptr) {
        s_Map.clear();
        return;
    }
    if (wld::fld::g_Manager->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD) {
        s_Map.clear();
        return;
    }
    if (!features::IsFieldFree() || features::IsModeOn() || s_Map == pouch::g_PouchData->mapName || !portSaveOpen() ||
        !linked::HasPm64Partners()) {
        return;
    }
    s_Map = pouch::g_PouchData->mapName;
    s_Here = s_StonesBefore = -1;
    for (int i = 0; i < BLOCK_COUNT; i++) {
        if (s_Map == BLOCKS[i].map && IsThere(i)) {
            s_Here = i;
            fprintf(stderr, "[super block] %d is in %s\n", i, s_Map.c_str());
            Run("linked_super_block", "void super_blocks::EnterBlock()");
        }
    }
    if (s_Map == STONE.map && !HasStone() && modes::HasReached(STONE.story)) {
        fprintf(stderr, "[super block] the Ultra Stone is in %s\n", s_Map.c_str());
        s_StonesBefore = pouch::g_PouchData->checkItem(STONE_ITEM);
        Run("linked_ultra_stone", "void super_blocks::EnterStone()");
    }
});

/** Who grows: the partners of the other game who have joined, with their ranks. */
void OpenPick() {
    pages::Page page;
    page.text = [] { return GetWord("With this, you can upgrade one of your party members. Which party member do you want to upgrade?"); };
    page.rows = [] {
        std::vector<pages::Row> rows;
        for (int partner = 1; partner < PM64_PARTNER_COUNT; partner++) {
            const int member = GetMember(partner);
            if (!linked::IsAvailable(member)) {
                continue;
            }
            const int rank = linked::GetRank(member);
            const std::u16string name = features::ToWide(linked::GetName(member));
            if (!CanGrow(member)) {
                const char* const why = rank >= 2 ? "Ultra Rank" : "Needs an Ultra Stone to reach Ultra rank.";
                rows.push_back({name + u": " + GetWord(why), nullptr});
                continue;
            }
            rows.push_back({name + u": " + GetWord(rank == 0 ? "Super Rank" : "Ultra Rank"), [member] {
                                pages::Page ask;
                                ask.text = [] { return GetWord("Do you want to upgrade this member?"); };
                                ask.rows = [member] {
                                    return std::vector<pages::Row>{{GetWord("Yes"),
                                                                    [member] {
                                                                        s_Picked = member;
                                                                        pages::CloseAll();
                                                                    }},
                                                                   {GetWord("No"), [] { pages::Close(); }}};
                                };
                                pages::Open(ask);
                            }});
        }
        return rows;
    };
    pages::Open(page);
}

// ----- The script functions, in the namespace "super_blocks" -----

math::Vec3 ToPlace(const Block& block, f32 height) { return math::Vec3(block.x, block.y + height, block.z); }

math::Vec3 GetStonePlace() {
    as::Context::current()->done();
    return ToPlace(STONE, 1.0f);
}
as::string GetStoneItem() {
    as::Context::current()->done();
    return as::string(STONE_ITEM);
}
/** The game's block with a Shine Sprite, as a map's own list would have it; hitting it runs our function instead of its own. */
void AddBlock() {
    as::Context::current()->done();
    if (s_Here < 0) {
        return;
    }
    static wld::fld::data::DisposMobj s_Record = {};  // (the block keeps a pointer to it)
    s_Record.mapId = BLOCKS[s_Here].map;
    s_Record.disposId = "linked_super_block";
    s_Record.kind = "シャインブロック";
    s_Record.flagGroupId = "";  // (none of the game's own flags)
    s_Record.shadowDarkness = -1.0f;
    const math::Vec3 place = ToPlace(BLOCKS[s_Here], HEIGHT);
    wld::fld::mobj::EntryParam param = {};
    param.name = s_Record.disposId;
    param.kind = s_Record.kind;
    param.pos[0] = s_Record.pos[0] = place.get_x();
    param.pos[1] = s_Record.pos[1] = place.get_y();
    param.pos[2] = s_Record.pos[2] = place.get_z();
    param.index = -1;
    param.dispos = &s_Record;
    param.isAobj = true;
    if (wld::fld::data::FindAobjData(param.kind) == nullptr) {
        fprintf(stderr, "[super block] the game has no such block\n");
        return;
    }
    wld::fld::mobj::Manager* const manager = wld::fld::g_Manager->m_MobjManager;
    auto* const block = new (manager->m_MobjAlloc.Alloc()) wld::fld::mobj::Mobj(manager);
    block->init(param);
    manager->m_ChrList.push_back(*block);
    block->m_ScriptFuncs[2].m_Script = GetScript();
    block->setSwitchAction("super_blocks::Hit");
}
int s_Jingle = 0;  // frames in which the fanfare is still the other game's, if it is asked for
features::EachFrame s_LetGo([] {
    if (s_Jingle > 0 && --s_Jingle == 0) {
        portPm64MusicJingleHold(-1);
    }
});

void BeginPick() {
    as::Context::current()->done();
    s_Picked = 0;
    for (int partner = 1; partner < PM64_PARTNER_COUNT; partner++) {
        if (CanGrow(GetMember(partner))) {
            OpenPick();
            return;
        }
    }
    pages::OpenText(GetWord("You have no member you can upgrade now."));
}
bool IsPicked() {
    as::Context::current()->done();
    if (s_Picked == 0 || s_Here < 0) {
        return false;
    }
    const int rank = linked::GetRank(s_Picked) + 1;
    linked::SetRank(s_Picked, rank);
    portSaveFlagPut(PORT_GSWF_SUPER_BLOCKS_FIRST + s_Here, 1);
    fprintf(stderr, "[super block] %d: member %d has rank %d\n", s_Here, s_Picked, rank);
    std::string said = portTr(rank == 1 ? "%s is upgraded to Super-rank!" : "%s is upgraded to Ultra-rank!");
    const size_t at = said.find("%s");
    if (at != std::string::npos) {
        said.replace(at, 2, linked::GetName(s_Picked));
    }
    pages::OpenText(paper_cut::ToGameText(said.c_str()));
    const int ITEM_UPGRADE = 0x42;  // Paper Mario 64's number for the jingle, which the script now begins (linked_music.cpp)
    portPm64MusicJingleHold(ITEM_UPGRADE);
    s_Jingle = 120;
    return true;
}
bool IsPickedOut() {
    as::Context::current()->done();
    return s_Picked != 0 && linked::GetWorn(linked::GetPlace(s_Picked)) == s_Picked &&
           pouch::g_PouchData->followingParty == linked::GetPlace(s_Picked);
}

as::RegisterNamespace s_Namespace("super_blocks");
as::RegisterGlobalFunction s_GetStonePlace("super_blocks", asFUNCTION(GetStonePlace), "math::Vec3 GetStonePlace()");
as::RegisterGlobalFunction s_GetStoneItem("super_blocks", asFUNCTION(GetStoneItem), "string GetStoneItem()");
as::RegisterGlobalFunction s_AddBlock("super_blocks", asFUNCTION(AddBlock), "void AddBlock()");
as::RegisterGlobalFunction s_BeginPick("super_blocks", asFUNCTION(BeginPick), "void BeginPick()");
as::RegisterGlobalFunction s_IsPicked("super_blocks", asFUNCTION(IsPicked), "bool IsPicked()");
as::RegisterGlobalFunction s_IsPickedOut("super_blocks", asFUNCTION(IsPickedOut), "bool IsPickedOut()");

}  // namespace

// The objects and people of the map and level editors, as Paper Cut's runtime makes them (port/src/common/map_edits_pc.c): each is
// one of this game's own kinds with the game's own behaviour, and has a record as the ones in a room's data do. What the
// GameCube game's scripts add around it (where a pipe leads, what a sign says, what a switch shows, a shop) is done here.
#include "world_map_things.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <map>
#include <memory>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/script.h"
#include "as/string.h"
#include "dbg/mobj_key.h"
#include "encore/item_lists.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "fs/elf_file.h"
#include "gfx/exponential_fog.h"
#include "gfx/model_component.h"
#include "gfx/models/default_obj.h"
#include "mode_kit/kit.h"
#include "port/map_edits_store.h"
#include "port/save_access.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "story_extras/people.h"
#include "text_tags.h"
#include "travel/travel.h"
#include "wld/fld/data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "world_numbers.h"

namespace pce {
namespace paper_cut {
namespace map_things {
namespace {

namespace fld = wld::fld;
using fld::item::ItemLotData;

const char LIST_PREFIX[] = "pce_item ";
const char COIN_LIST[] = "即取得コイン";  // a coin that is Mario's as it comes out, as the game's own blocks give it
const int THROWN_FRAMES = 27;           // from a spring to the way out: Paper Cut's 450 ms
const float SPRING_HEIGHT = 130.0f;     // of a spring that names no power, in Paper Cut's units
const float UNITS = 10.0f;              // Paper Cut's to one of this game's

struct Placed {
    PortMapThing thing;
    int number = 0;
    std::string name, room, flag, list;
    std::unique_ptr<fld::data::DisposMobj> record;  // the object keeps a pointer to it
    fld::mobj::MobjHandle object;
    math::Vec3 at;
    bool isReady = false, wasSet = false, isWaiting = false;  // (a character's turn to come)
    int thrown = 0;
    u64 plate = 0;
};
std::map<int, std::unique_ptr<Placed>> s_Placed;
int s_Light = PORT_MT_LIGHT_OWN;
bool s_HasFog = false;
int s_PlatePrice = 0;
as::ContextHandle s_Entering;

const as::ScriptHandle& GetScript() {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    static bool s_IsTried = false;
    if (s_Script.get() == nullptr && !s_IsTried) {
        s_IsTried = true;
        s_Script = features::LoadScript("paper_cut/world_map_things.as");
    }
    return s_Script;
}

as::ContextHandle Run(const char* name, const char* declaration) {
    return GetScript().get() != nullptr
               ? as::g_Manager->createNamedContext(name, GetScript(), declaration, 0, 0, as::CONTEXT_MAIN_THREAD)
               : as::ContextHandle();
}

bool IsRunning(const as::ContextHandle& handle) {
    const as::Context* const context = handle.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

/** The game still reads an object's record, and the texts it points to, until the object has gone: they are kept for a while. */
void Retire(std::unique_ptr<Placed> placed) {
    static std::deque<std::unique_ptr<Placed>> s_Old;
    s_Old.push_back(std::move(placed));
    if (s_Old.size() > 512) {
        s_Old.pop_front();
    }
}

Placed* Find(int number) {
    const auto found = s_Placed.find(number);
    return found != s_Placed.end() ? found->second.get() : nullptr;
}
Placed* Find(const std::string& name) {
    for (const auto& placed : s_Placed) {
        if (placed.second->name == name) {
            return placed.second.get();
        }
    }
    return nullptr;
}

/**
 * The thing's name in the room, made of what it is and where. The game writes how often a block gave something under it, so it is the
 * same at each visit.
 */
std::string MakeName(const PortMapThing& thing) {
    char text[160];
    snprintf(text, sizeof(text), "%d %.0f %.0f %.0f %d %s", thing.type, thing.pos[0], thing.pos[1], thing.pos[2], thing.arg, thing.id);
    u32 hash = 0x811c9dc5;
    for (const char* c = text; *c != '\0'; c++) {
        hash = (hash ^ static_cast<u8>(*c)) * 0x01000193;
    }
    snprintf(text, sizeof(text), "pce_thing_%08x", hash);
    std::string name = text;
    for (int twin = 2; Find(name) != nullptr; twin++) {
        name = std::string(text) + "_" + std::to_string(twin);
    }
    return name;
}

// --- objects ---------------------------------------------------------------------------------------------------------

/** The kind of the game's Heart Block whose price is nearest; the price itself is written over it afterwards. */
const char* const HEART_KIND = "回復ブロック１０";
const int HEART_PRICE = 10;

const char* GetKind(const PortMapThing& thing) {
    switch (thing.type) {
    case PORT_MT_PIPE:
        // (a golden one is painted, see Paint)
        return thing.tint == PORT_MT_TINT_BLUE ? "Mobj_Dokan_Blue" : "Mobj_Dokan_Green";
    case PORT_MT_SAVE_BLOCK:
        return "セーブブロック";
    case PORT_MT_HEART_BLOCK:
        return HEART_KIND;
    case PORT_MT_JUMP_STAND:
        return "ジャンプスタンド青";
    case PORT_MT_BLOCK:
        return "ハテナブロック";
    case PORT_MT_BADGE_BLOCK:
        return "バッジブロック";
    case PORT_MT_BRICK:
        return "レンガブロック";
    case PORT_MT_HIDDEN_BLOCK:
        return "隠→ハテナ";
    case PORT_MT_SWITCH:
        return "スイッチ青";
    case PORT_MT_SIGN:
        return "看板A";
    default:
        return nullptr;
    }
}

void Paint(fld::mobj::Mobj* object) {
    wld::base::Model* const model = object->m_ModelLoads.m_Model.get();
    gfx::models::DefaultObj* const body = model != nullptr ? model->getCurrentObj() : nullptr;
    if (body != nullptr) {
        gfx::OverWriteColorComponent* const colour = body->getComponent<gfx::OverWriteColorComponent>();
        colour->m_Enable = true;
        colour->m_Albedo = math::Vec3(1.0f, 0.72f, 0.16f);
        colour->m_Alpha = 0.8f;
        colour->m_EmissionAlpha = 0.0f;
    }
}

/** The way down the pipe: one of the game's own kind. Each pipe of a room has one, used again when the pipe is placed anew. */
void OpenWay(const Placed& placed) {
    fld::maplink::Manager* const ways = fld::g_Manager->m_MaplinkManager;
    const std::string locate = placed.name + "/Dokan";  // the part of it that one stands on
    if (fld::maplink::LinkNode* const known = ways->find(placed.name.c_str())) {
        known->m_NextMap = placed.thing.to;
        known->m_NextName = placed.thing.entrance;
        return;
    }
    if (ways->m_Count >= sizeof(ways->m_Links) / sizeof(ways->m_Links[0]) - 8) {
        fprintf(stderr, "[map editor] the room has no place for another way\n");
        return;
    }
    fld::maplink::LinkData way = {};
    way.m_Map = placed.room.c_str();
    way.m_Name = placed.name.c_str();
    way.m_NextMap = placed.thing.to;
    way.m_NextName = placed.thing.entrance;
    way.m_PlayerKind = "マリオ";
    way.m_Kind = "土管：下";
    way.m_Locate = locate.c_str();
    way.m_Dir = "右";
    way.m_ExitFadeOut = way.m_NextFadeIn = way.m_DirSub = way.m_DokanLobj = way.m_DokanAnim = way.m_DokanCamera = "";
    way.m_GoalLocate = way.m_EnterLocate = way.m_EnterFunc = way.m_ExitFunc = "none";
    way.m_OnOff = "ON";
    ways->addLink(way);
    if (fld::maplink::LinkNode* const node = ways->m_Links[ways->m_Count - 1]) {
        ways->m_Ctrls[node->getType()]->entry(node);  // the map's own ways got theirs when it was opened
    }
}

/** A Heart Block's script knows one price plate: with a copy of the script for each, a room can have several. */
void GiveOwnScript(fld::mobj::Mobj* object) {
    // The manager gives the loaded one for its name and path, so that one has others for a moment, and the copy has its own.
    as::Script* const known = object->m_ScriptFuncs[0].m_Script.get();
    if (known == nullptr || known->m_Path[0] == '\0') {
        return;
    }
    static int s_Count = 0;
    const std::string path = known->m_Path, name = known->m_Name;
    known->m_Path[0] = known->m_Name[0] = '\1';
    const as::ScriptHandle own = as::g_Manager->loadPrecompiledScript(path.c_str(), false, false);
    known->m_Path[0] = path[0];
    known->m_Name[0] = name[0];
    if (own.get() == nullptr || own.get() == known) {
        return;
    }
    snprintf(own->m_Name, sizeof(own->m_Name), "pce_heart_%d", ++s_Count);
    snprintf(own->m_Path, sizeof(own->m_Path), "pce_heart_%d", s_Count);
    if (!as::g_Manager->buildScript(own, true)) {
        fprintf(stderr, "[map editor] a Heart Block shares its script\n");
        as::g_Manager->releaseScript(own);
        return;
    }
    object->m_OwnScript = own;
    for (wld::chr::ScriptFunc& function : object->m_ScriptFuncs) {
        function.m_Script = own;
    }
}

const char* PutObject(Placed* placed) {
    const PortMapThing& thing = placed->thing;
    const char* const kind = GetKind(thing);
    const bool isAobj = thing.type != PORT_MT_PIPE;
    const fld::mobj::MobjData* const data = isAobj ? fld::data::FindAobjData(kind) : fld::data::FindMobjData(kind);
    if (data == nullptr || fld::data::FindModelMobj(data->model, isAobj) == nullptr) {
        return "this game has no such object";
    }
    const bool hasItem = thing.type == PORT_MT_BLOCK || thing.type == PORT_MT_BADGE_BLOCK || thing.type == PORT_MT_HIDDEN_BLOCK ||
                         (thing.type == PORT_MT_BRICK && thing.arg != 0);
    if (hasItem) {
        const char* const item = thing.arg != 0 ? FindItem(thing.arg) : "ITEM_USE_COIN";
        if (item == nullptr || fld::item::GetData(item) == nullptr) {
            return "item: no such item";
        }
        placed->list = GetListName(item);
    }
    // Paper Cut's flags have numbers and the game's objects ask for names, so each has a flag for this visit, and Update carries it over.
    placed->flag = thing.flagKind == PORT_MT_FLAG_LSWF ? "LSWF_PCE_THING_" + std::to_string(thing.flagId) : "LSWF_PCE_" + placed->name;
    if (thing.flagKind != PORT_MT_FLAG_LSWF) {
        pouch::g_Switch->setLswf("COURCE", placed->flag.c_str(), thing.flagKind == PORT_MT_FLAG_GSWF && portSaveFlag(thing.flagId) != 0);
    }

    placed->record.reset(new fld::data::DisposMobj());
    fld::data::DisposMobj& record = *placed->record;
    record.mapId = placed->room.c_str();
    record.disposId = placed->name.c_str();
    record.kind = kind;
    record.flagGroupId = placed->flag.c_str();
    record.shadowDarkness = -1.0f;
    record.itemSpd = 0.1f;
    record.itemSets[0].id = hasItem ? placed->list.c_str() : nullptr;
    fld::mobj::EntryParam param = {};
    param.name = record.disposId;
    param.kind = kind;
    param.pos[0] = record.pos[0] = placed->at.get_x();
    param.pos[1] = record.pos[1] = placed->at.get_y();
    param.pos[2] = record.pos[2] = placed->at.get_z();
    param.index = -1;
    param.dispos = &record;
    param.isAobj = isAobj;
    fld::mobj::Manager* const manager = fld::g_Manager->m_MobjManager;
    fld::mobj::Mobj* const object = new (manager->m_MobjAlloc.Alloc()) fld::mobj::Mobj(manager);
    object->init(param);
    manager->m_ChrList.push_back(*object);
    placed->object = fld::mobj::MobjHandle(object);
    placed->wasSet = dbg::mobj::GetFlag(&record);
    if (thing.type == PORT_MT_PIPE) {
        OpenWay(*placed);
    } else if (thing.type == PORT_MT_HEART_BLOCK) {
        GiveOwnScript(object);
    } else if (thing.type == PORT_MT_SIGN) {
        object->m_ScriptFuncs[2].m_Script = GetScript();
        object->setSwitchAction("map_things::Read");
    }
    return nullptr;
}

/** The game has made the object ready: what its kind doesn't tell is set now. */
void Finish(Placed* placed, fld::mobj::Mobj* object) {
    const PortMapThing& thing = placed->thing;
    if (thing.type == PORT_MT_JUMP_STAND) {
        object->m_Works[0]->setFloat((thing.arg > 0 ? thing.arg : SPRING_HEIGHT) / UNITS);
    } else if (thing.type == PORT_MT_HEART_BLOCK && thing.arg != HEART_PRICE) {
        object->m_Works[0]->setInt(thing.arg);
        const as::Script* const script = object->m_ScriptFuncs[0].m_Script.get();
        asIScriptModule* const module = script != nullptr ? script->m_Module : nullptr;
        for (asUINT i = 0; module != nullptr && i < module->GetGlobalVarCount(); i++) {
            const char* name = nullptr;
            if (module->GetGlobalVar(i, &name) >= 0 && name != nullptr && strcmp(name, "model") == 0) {
                placed->plate = *static_cast<const u64*>(module->GetAddressOfGlobalVar(i));
            }
        }
        if (placed->plate != 0) {
            Run("map_things_price", "void map_things::WritePrice()");
        }
    }
}

void Use(const PortMapThing& thing) {
    if (thing.usesGsw >= 0) {
        portSaveBytePut(thing.usesGsw, thing.usesValue);
    }
    if (thing.usesGswf >= 0) {
        portSaveFlagPut(thing.usesGswf, 1);
    }
}

/** A spring that throws Mario over to another room. */
void UpdateThrow(Placed* placed, const fld::mobj::Mobj* object) {
    if (placed->thing.to[0] == '\0') {
        return;
    }
    if (placed->thrown == 0) {
        const bool isStepped = object->m_StateId == fld::mobj::MOBJ_STATE_REACTION &&
                               (object->m_HitPlaceFlags & collision::hit::HIT_PLACE_FLAG_FOOT) != 0;
        placed->thrown = isStepped ? 1 : 0;
        if (isStepped) {
            Use(placed->thing);
        }
        return;
    }
    if (++placed->thrown >= THROWN_FRAMES && people::GoTo(placed->thing.to, placed->thing.entrance)) {
        placed->thrown = -1000000;  // once
    }
}

// --- characters ------------------------------------------------------------------------------------------------------

/** Paper Cut's names for the models that a level may use, and who that is in this game. */
const char* FindCharacter(const char* model) {
    static const char* const s_Known[][2] = {
        {"c_kinopio", "キノピオ"},     {"c_kinopio_b", "キノピオ青"},    {"c_kinopio_g", "キノピオ緑"}, {"c_kinopiko", "キノピオ女"},
        {"c_kinopiko_p", "キノピオ女桃"}, {"c_kokinopio", "キノピオ子"},   {"c_kino_ji", "キノじい"},     {"c_nokonoko", "ノコノコ"},
        {"c_nokorin", "ノコリン"},     {"c_kuribo_n", "NPCクリボー"}, {"c_bom_n", "NPCボム兵"},     {"c_puni", "プニ族"},
        {"c_flower", "フラワーさん"},  {"c_f_mura", "ウスグラ村人"},  {"c_bubusan", "ブタ"},         {"c_botta", "店員男"},
    };
    for (const auto& known : s_Known) {
        if (strcmp(known[0], model) == 0) {
            return known[1];
        }
    }
    return fld::data::FindNpcData(model) != nullptr ? model : nullptr;
}

std::u16string GetWords(const PortMapThing& thing) {
    if (thing.text[0] != '\0') {
        return modes::MakePages(modes::GetText(thing.text));
    }
    return thing.say[0] != '\0' ? ToGameText(thing.say) : std::u16string();
}

void OpenLine(const char* english, const std::string& speaker) {
    features::Page page;
    page.text = [english] { return ToGameText(portTr(english)); };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    page.speaker = speaker;
    features::OpenPage(page);
}

/** Paper Cut's window of a shop: the goods with their prices, and the same words around them. */
void OpenShop(const PortMapThing& thing, const std::string& speaker) {
    features::Page page;
    page.text = [thing] {
        const std::u16string words = GetWords(thing);
        return words.empty() ? ToGameText(portTr("Thanks! Anything else?")) : words;
    };
    page.rows = [thing, speaker] {
        std::vector<features::Page::Row> rows;
        for (int i = 0; i < thing.shopCount && i < PORT_MT_SHOP_MAX; i++) {
            const char* const item = FindItem(thing.shop[i]);
            const fld::item::ItemData* const data = item != nullptr ? fld::item::GetData(item) : nullptr;
            if (data == nullptr) {
                continue;
            }
            const int price = data->price;
            char text[160];
            snprintf(text, sizeof(text), portTr("%s (%d coins)"), modes::GetItemName(item).c_str(), price);
            rows.push_back({features::ToWide(text), [item = std::string(item), price, speaker] {
                                if (pouch::g_PouchData->coin < price) {
                                    OpenLine("Oh no, you don't have\nenough coins for that.<k>", speaker);
                                } else if (!pouch::AddItem(item.c_str())) {
                                    OpenLine("You can't carry any more!<k>", speaker);
                                } else {
                                    people::AddCoins(-price);
                                    OpenLine("Thanks! Anything else?<k>", speaker);
                                }
                            }});
        }
        return rows;
    };
    page.speaker = speaker;
    features::OpenPage(page);
}

// ----- The script functions, in the namespace "map_things" -----

s32 Next() {
    as::Context::current()->done();
    for (const auto& placed : s_Placed) {
        if (placed.second->isWaiting) {
            placed.second->isWaiting = false;
            return placed.first;
        }
    }
    return -1;
}
as::string GetName(s32 number) {
    as::Context::current()->done();
    const Placed* const placed = Find(number);
    return as::string(placed != nullptr ? placed->name.c_str() : "");
}
as::string GetKindName(s32 number) {
    as::Context::current()->done();
    const Placed* const placed = Find(number);
    const char* const kind = placed != nullptr ? FindCharacter(placed->thing.model) : nullptr;
    return as::string(kind != nullptr ? kind : "");
}
math::Vec3 GetPlace(s32 number) {
    as::Context::current()->done();
    const Placed* const placed = Find(number);
    return placed != nullptr ? placed->at : math::Vec3::Zero();
}
/** Paper Cut turns a figure about its middle, 0 as it was drawn, to the left; this game says where it looks, 270 the left. */
f32 GetDirection(s32 number) {
    as::Context::current()->done();
    const Placed* const placed = Find(number);
    const f32 turn = placed != nullptr ? placed->thing.ry : 0.0f;
    return turn > 90.0f && turn < 270.0f ? 90.0f : 270.0f;
}
bool HasWords(s32 number) {
    as::Context::current()->done();
    const Placed* const placed = Find(number);
    return placed != nullptr && (placed->thing.shopCount > 0 || placed->thing.text[0] != '\0' || placed->thing.say[0] != '\0');
}
/** Our scripts go on when the map changes, and the game's npc::WaitIsReady can't take a character who is gone. */
bool IsComing(fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    const fld::npc::Npc* const npc = handle.get();
    return npc != nullptr && !npc->m_StateReady;
}
bool IsThere(fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    return handle.get() != nullptr;
}
void Speak(const as::string& name) {
    as::Context::current()->done();
    const Placed* const placed = Find(std::string(name.c_str()));
    if (placed == nullptr) {
        return;
    }
    if (placed->thing.shopCount > 0) {
        OpenShop(placed->thing, placed->name);
        return;
    }
    features::Page page;
    page.text = [thing = placed->thing] { return GetWords(thing); };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    page.speaker = placed->thing.type == PORT_MT_NPC ? placed->name : "";
    features::OpenPage(page);
}
u64 NextPlate() {
    as::Context::current()->done();
    for (const auto& placed : s_Placed) {
        if (const u64 plate = placed.second->plate) {
            placed.second->plate = 0;
            s_PlatePrice = placed.second->thing.arg;
            return plate;
        }
    }
    return 0;
}
s32 GetPlatePrice() {
    as::Context::current()->done();
    return s_PlatePrice;
}

as::RegisterNamespace s_Namespace("map_things");
as::RegisterGlobalFunction s_Next("map_things", asFUNCTION(Next), "int Next()");
as::RegisterGlobalFunction s_GetName("map_things", asFUNCTION(GetName), "string GetName(int number)");
as::RegisterGlobalFunction s_GetKind("map_things", asFUNCTION(GetKindName), "string GetKind(int number)");
as::RegisterGlobalFunction s_GetPlace("map_things", asFUNCTION(GetPlace), "math::Vec3 GetPlace(int number)");
as::RegisterGlobalFunction s_GetDirection("map_things", asFUNCTION(GetDirection), "as_f32 GetDirection(int number)");
as::RegisterGlobalFunction s_HasWords("map_things", asFUNCTION(HasWords), "bool HasWords(int number)");
as::RegisterGlobalFunction s_IsComing("map_things", asFUNCTION(IsComing), "bool IsComing(npc::Handle person)");
as::RegisterGlobalFunction s_IsThere("map_things", asFUNCTION(IsThere), "bool IsThere(npc::Handle person)");
as::RegisterGlobalFunction s_Speak("map_things", asFUNCTION(Speak), "void Speak(const string& name)");
as::RegisterGlobalFunction s_NextPlate("map_things", asFUNCTION(NextPlate), "as_u64 NextPlate()");
as::RegisterGlobalFunction s_GetPlatePrice("map_things", asFUNCTION(GetPlatePrice), "int GetPlatePrice()");

const ItemLotData* GetLists() {
    const wld::res::ResElf* const file = g_Wld != nullptr ? g_Wld->m_FldData.getAs<wld::res::ResElf>() : nullptr;
    return file != nullptr ? static_cast<const ItemLotData*>(file->getSymbol("wld::fld::data::s_data")) : nullptr;
}

}  // namespace

bool IsOurs(int type) { return (type >= PORT_MT_PIPE && type <= PORT_MT_SIGN) || type == PORT_MT_NPC; }

const char* Put(int number, const PortMapThing& thing, const math::Vec3& at) {
    std::unique_ptr<Placed> placed(new Placed);
    placed->thing = thing;
    placed->number = number;
    placed->room = travel::GetRoom();
    placed->name = MakeName(thing);
    placed->at = at;
    if (thing.type == PORT_MT_NPC) {
        if (FindCharacter(thing.model) == nullptr) {
            return "npc: this game has no such character";
        }
        placed->isWaiting = true;
    } else if (const char* const why = PutObject(placed.get())) {
        return why;
    }
    s_Placed[number] = std::move(placed);
    return nullptr;
}

void TakeAway(int number) {
    const auto found = s_Placed.find(number);
    if (found == s_Placed.end()) {
        return;
    }
    Placed& placed = *found->second;
    // By their own way of ending, as the scripts' Delete does it, so that nothing keeps a pointer to them.
    if (fld::mobj::Mobj* const object = placed.object.get()) {
        object->runExit();  // (a Heart Block's price)
        object->hide();
        object->m_StateId = fld::mobj::MOBJ_STATE_ZOMBIE;
        object->m_StateManager->change(fld::mobj::MOBJ_STATE_ZOMBIE);
    }
    if (placed.thing.type == PORT_MT_NPC) {
        if (fld::npc::Npc* const npc = fld::npc::GetHandle(placed.name.c_str(), fld::npc::NpcHandle()).get()) {
            npc->hide();
            npc->changeState(fld::npc::NPC_STATE_ZOMBIE, true);
        }
    }
    Retire(std::move(found->second));
    s_Placed.erase(found);
}

void Forget() {
    for (auto& placed : s_Placed) {
        Retire(std::move(placed.second));
    }
    s_Placed.clear();
    s_Light = PORT_MT_LIGHT_OWN;
    s_HasFog = false;  // (the game hides the events' fog with the room)
}

std::vector<std::string> Update() {
    std::vector<std::string> shown;
    bool isSomeoneWaiting = false;
    const fld::maplink::Manager* const ways = fld::g_Manager->m_MaplinkManager;
    const char* const leaving = ways != nullptr ? ways->m_ExitLink.nameOrNull() : nullptr;
    for (const auto& each : s_Placed) {
        Placed& placed = *each.second;
        isSomeoneWaiting = isSomeoneWaiting || placed.isWaiting;
        fld::mobj::Mobj* const object = placed.object.get();
        if (object == nullptr) {
            continue;
        }
        // (a Heart Block's own script has to have made its plate)
        if (!placed.isReady && object->m_StateReady && (placed.thing.type != PORT_MT_HEART_BLOCK || object->m_Works[1]->getBool())) {
            placed.isReady = true;
            Finish(&placed, object);
        }
        if (placed.thing.type == PORT_MT_PIPE) {
            if (placed.thing.tint == PORT_MT_TINT_GOLD) {
                Paint(object);
            }
            if (leaving != nullptr && placed.name == leaving && placed.thrown == 0) {
                placed.thrown = 1;
                Use(placed.thing);
            }
        } else if (placed.thing.type == PORT_MT_JUMP_STAND) {
            UpdateThrow(&placed, object);
        }
        if (!placed.wasSet && dbg::mobj::GetFlag(placed.record.get())) {
            placed.wasSet = true;
            if (placed.thing.flagKind == PORT_MT_FLAG_GSWF) {
                portSaveFlagPut(placed.thing.flagId, 1);
            }
            for (const char* const id : placed.thing.shows) {
                if (placed.thing.type == PORT_MT_SWITCH && id[0] != '\0') {
                    shown.push_back(id);
                }
            }
        }
    }
    if (isSomeoneWaiting && !IsRunning(s_Entering)) {
        s_Entering = Run("map_things_enter", "void map_things::Enter()");
    }
    return shown;
}

const char* GetCharacter(int index) {
    // The kinds whose names fit into a thing (PortMapThing.model). The ones that begin with "V_" are a stage's enemies.
    static std::vector<const char*> s_Names;
    if (s_Names.empty() && g_Wld != nullptr && g_Wld->m_NpcData.get() != nullptr) {
        fs::ElfFile* const file = g_Wld->m_NpcData.getAs<wld::res::ResElf>()->m_File;
        const auto* kind = file != nullptr ? static_cast<const fld::npc::NpcData*>(file->getSymbol("wld::fld::data::s_npcData")) : nullptr;
        for (; kind != nullptr && kind->id != nullptr; kind++) {
            if (strlen(kind->id) < sizeof(PortMapThing::model) && strncmp(kind->id, "V_", 2) != 0 && kind->model != nullptr) {
                s_Names.push_back(kind->id);
            }
        }
    }
    return index >= 0 && index < static_cast<int>(s_Names.size()) ? s_Names[index] : nullptr;
}

void SetLight(int light) {
    s_Light = light;
    const bool isFog = light == PORT_MT_LIGHT_MIST || light == PORT_MT_LIGHT_HAZE;
    if (g_Wld == nullptr || g_Wld->m_GfxObj == nullptr || (!isFog && !s_HasFog)) {
        return;
    }
    g_Wld->m_GfxObj->applyEventFog([isFog, light](gfx::EventFog& fog) {
        if (!isFog) {
            fog.m_HideFlags |= gfx::RenderObj::HIDE_BY_SCRIPT;
            return;
        }
        // Hooktail Castle's mist and the Moon's haze, with their lengths and colours (0, 10, 40 on the screen).
        const bool isMist = light == PORT_MT_LIGHT_MIST;
        fog.setDistFogRange((isMist ? 400.0f : 900.0f) / UNITS, (isMist ? 1000.0f : 1500.0f) / UNITS);
        fog.m_Params.m_Color = isMist ? math::Vec3(0.0f, 0.003f, 0.021f) : math::Vec3(1.0f, 1.0f, 1.0f);
        fog.m_Params.m_Intensity = 1.0f;
        fog.m_HideFlags &= ~gfx::RenderObj::HIDE_BY_SCRIPT;
    });
    s_HasFog = isFog;
}

bool GetTint(float tint[3]) {
    static const float s_Dusk[3] = {216 / 255.0f, 208 / 255.0f, 1.0f};
    static const float s_Alarm[3] = {1.0f, 96 / 255.0f, 96 / 255.0f};
    static const float s_Red[3] = {1.0f, 32 / 255.0f, 32 / 255.0f};
    const float* const found = s_Light == PORT_MT_LIGHT_DUSK    ? s_Dusk
                               : s_Light == PORT_MT_LIGHT_ALARM ? s_Alarm
                               : s_Light == PORT_MT_LIGHT_RED   ? s_Red
                                                                : nullptr;
    if (found == nullptr) {
        return false;
    }
    memcpy(tint, found, sizeof(float) * 3);
    return true;
}

std::string GetListName(const std::string& item) {
    if (item == "ITEM_USE_COIN") {
        return COIN_LIST;
    }
    return LIST_PREFIX + item;
}

}  // namespace map_things
}  // namespace paper_cut
}  // namespace pce

const wld::fld::item::ItemLotData* pce_FindItemList(const char* name) {
    using namespace pce::paper_cut::map_things;
    if (strncmp(name, LIST_PREFIX, sizeof(LIST_PREFIX) - 1) != 0) {
        return nullptr;
    }
    const wld::fld::item::ItemData* const item = wld::fld::item::GetData(name + sizeof(LIST_PREFIX) - 1);
    if (item == nullptr) {
        return nullptr;
    }
    // As the game's own lists of one item: a coin's, with another item in it.
    static std::map<std::string, ItemLotData> s_Lists;
    const auto known = s_Lists.find(name);
    if (known != s_Lists.end()) {
        return &known->second;
    }
    for (const ItemLotData* list = GetLists(); list != nullptr && list->name != nullptr; list++) {
        if (strcmp(list->name, COIN_LIST) == 0) {
            ItemLotData& own = s_Lists[name];
            own = *list;
            own.name = s_Lists.find(name)->first.c_str();
            own.entries[0].itemId = item->id;
            return &own;
        }
    }
    return nullptr;
}

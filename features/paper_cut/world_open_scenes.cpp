// The rest of what Paper Cut's open world does for single scenes and rooms (its open_world_pc.c): a way over the two gaps of the
// Glitz Pit without Yoshi, the way to Poshley Heights by a moved door, Professor Frankly's way home, Doopliss's question, and the
// words of those who don't let Mario leave yet.
#include "world_open_scenes.h"

#include <stdio.h>
#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "as/handle.h"
#include "as/manager.h"
#include "encore/open_world.h"
#include "encore/story.h"
#include "encore/texts.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "original_calls.h"
#include "port/ap_native.h"
#include "port/open_world.h"
#include "port/open_world_host.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "text_tags.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "travel/travel.h"
#include "wld/fld/data.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"
#include "world_gifts.h"
#include "world_open.h"

extern "C" void portSaveStateNotice(const char* text);

namespace {

using namespace pce;

bool IsRoom(const char* map) { return strcmp(portOpenHostMap(), map) == 0; }
int GetStepOf(const char* event) { return paper_cut::GetStoryStep(pouch::pce_FindStoryEvent(event)); }

wld::fld::mobj::Mobj* FindObject(const char* name) {
    for (wld::chr::Chr& chr : wld::fld::g_Manager->m_MobjManager->m_ChrList) {
        if (strcmp(chr.m_Name, name) == 0) {
            return static_cast<wld::fld::mobj::Mobj*>(&chr);
        }
    }
    return nullptr;
}

// ---- somebody says something else ----

const char SAYS[] = "PCE_OPEN_SAYS";
std::string s_SaysLabel = SAYS;
bool s_IsSaying = false;

pce_CallAnswer SayInstead(const original::Call& call, u32 argument) {
    if (s_IsSaying && call.isFirst()) {
        static as::string s_Label;
        s_Label = s_SaysLabel.c_str();
        s_IsSaying = false;
        call.set<const as::string*>(argument, &s_Label);
    }
    return PCE_CALL_RUN;
}
original::OnCall s_PrintAdd(original::OPEN_WORLD, "msg::pm2::PrintAdd", [](const original::Call& call) { return SayInstead(call, 0); });
// The mayor of Fahr Outpost asks nothing first: his is a line of its own, which names its speaker before the text.
original::OnCall s_Print(original::OPEN_WORLD, "msg::pm2::Print", [](const original::Call& call) {
    return call.isBy("_talk_soncho") ? SayInstead(call, 1) : PCE_CALL_RUN;
});

// ---- the pedestal ----

// The scenes at the Thousand-Year Door are told by how many chapters are done, and each lifts its own chapter's star. Mario has the
// star of the chapter that he has done, which can be another one.
int GetStretchStar(int number) { return number >= 1 && number <= 7 ? portOpenStretchStar(number - 1) + 1 : number; }

const char* const STAR_NAMES[] = {"",                 "ダイヤモンドスター", "エメラルドスター", "ゴールドスター",
                                  "ルビースター",     "サファイアスター",   "ガーネットスター", "クリスタルスター"};

/** The argument `index` names the star, or a part of the picture that ends in its number. */
void TurnStar(const original::Call& call, u32 index) {
    if (!call.isFirst() || (!call.isBy("evt_starstone_up") && !call.isBy("evt_starstone_set"))) {
        return;
    }
    static as::string s_Texts[8];
    static int s_Next = 0;
    std::string text = call.getText(index);
    for (int i = 1; i < 8; i++) {
        if (text == STAR_NAMES[i]) {
            text = STAR_NAMES[GetStretchStar(i)];
            break;
        }
    }
    for (const char* const start : {"Eff_EVT_MagicCircle_Starstone_0", "Lct_StarStone"}) {
        const size_t length = strlen(start);
        if (text.compare(0, length, start) == 0 && text.size() == length + 1) {
            text[length] = static_cast<char>('0' + GetStretchStar(text[length] - '0'));
            break;
        }
    }
    if (text != call.getText(index)) {
        as::string& own = s_Texts[s_Next++ % 8];
        own = text.c_str();
        call.set<const as::string*>(index, &own);
    }
}
original::OnCall s_StarHandle(original::OPEN_WORLD, "item::GetHandle", [](const original::Call& call) {
    TurnStar(call, 0);
    return PCE_CALL_RUN;
});
original::OnCall s_StarPlace(original::OPEN_WORLD, "gmap::GetWorldPosNode", [](const original::Call& call) {
    TurnStar(call, 0);
    return PCE_CALL_RUN;
});
original::OnCall s_StarLight(original::OPEN_WORLD, "eft::AutoEntry", [](const original::Call& call) {
    TurnStar(call, 0);
    TurnStar(call, 2);
    return PCE_CALL_RUN;
});

// ---- a lock that isn't to open yet ----

original::OnCall s_Lock(original::OPEN_WORLD, "mobj::SetResult", [](const original::Call& call) {
    if (IsRoom("tou_06") && call.isBy("callback_Lock") && call.isFirst() && portOpenStorageKeyEarly() && call.get<s32>(1) == 0 &&
        pouch::g_PouchData->checkItem("ITEM_KEY_KEY_TOU_NANIKA") != 0) {
        portSaveStateNotice(portTr("The key fits, but this door isn't meant to open yet. Win more matches first!"));
    }
    return PCE_CALL_RUN;
});

// ---- a shelf the story reads ----

// The shop in West Rogueport counts what Mario buys, one thing and then the other, as the way to the Pianta Parlor's back room. What
// a seed sells on such a shelf counts as the shelf's own.
original::OnCall s_Bought(original::OPEN_WORLD, "as::Variable::setString", [](const original::Call& call) {
    const char* const own = call.isBy("buyFinishEvent") && call.isFirst() ? paper_cut::GetShelfOwn(call.getText(0)) : nullptr;
    if (own != nullptr) {
        static as::string s_Own;
        s_Own = own;
        fprintf(stderr, "[open] bought %s, counted as %s\n", call.getText(0), own);
        call.set<const as::string*>(0, &s_Own);
    }
    return PCE_CALL_RUN;
});

// ---- the gaps of the Glitz Pit ----

struct Step {
    const char* map;
    f32 x, y, z;
};
const Step STEPS[] = {{"tou_10", -41.0f, 9.0f, 4.7f}, {"tou_06", -22.8f, 25.0f, 6.0f}};
const char STEP_NAME[] = "pce_open_step";
const char STEP_FLAG[] = "LSWF_PCE_OPEN_STEP";
const f32 STEP_HEIGHT = 2.5f;  // of a block
const f32 STEP_WIDTH = 2.5f;

void PutSteps() {
    for (const Step& step : STEPS) {
        if (!IsRoom(step.map) || portOpenYoshiMissing() == 0 || FindObject((std::string(STEP_NAME) + "0").c_str()) != nullptr) {
            continue;
        }
        static const char KIND[] = "ハテナブロック";
        const wld::fld::mobj::MobjData* const data = wld::fld::data::FindAobjData(KIND);
        if (data == nullptr || wld::fld::data::FindModelMobj(data->model, true) == nullptr) {
            return;
        }
        // Blocks that were hit already: they give nothing and don't break.
        pouch::g_Switch->setLswf("COURCE", STEP_FLAG, true);
        static wld::fld::data::DisposMobj s_Records[3];
        static std::string s_Names[3];
        for (int i = 0; i < 3; i++) {
            wld::fld::data::DisposMobj& record = s_Records[i];
            s_Names[i] = STEP_NAME + std::to_string(i);
            record = {};
            record.mapId = step.map;
            record.disposId = s_Names[i].c_str();
            record.kind = KIND;
            record.flagGroupId = STEP_FLAG;
            record.shadowDarkness = -1.0f;
            record.itemSpd = 0.1f;
            wld::fld::mobj::EntryParam param = {};
            param.name = record.disposId;
            param.kind = KIND;
            param.pos[0] = record.pos[0] = step.x + (static_cast<f32>(i) - 1.0f) * STEP_WIDTH;
            param.pos[1] = record.pos[1] = step.y - STEP_HEIGHT;
            param.pos[2] = record.pos[2] = step.z;
            param.index = -1;
            param.dispos = &record;
            param.isAobj = true;
            wld::fld::mobj::Manager* const manager = wld::fld::g_Manager->m_MobjManager;
            wld::fld::mobj::Mobj* const object = new (manager->m_MobjAlloc.Alloc()) wld::fld::mobj::Mobj(manager);
            object->init(param);
            manager->m_ChrList.push_back(*object);
        }
        fprintf(stderr, "[open] %s without Yoshi: blocks to step on at %.1f %.1f %.1f\n", step.map, step.x, step.y, step.z);
    }
}

// ---- Poshley Heights' pipe ----

void OpenPoshleyPipe() {
    // The game has it hidden until the sewers' room of pipes is open that far. A moved way can lead out of it before.
    if (!IsRoom("pik_01") || portOpenPoshleyPipe() == 0) {
        return;
    }
    wld::fld::mobj::Mobj* const pipe = FindObject("Mobj_Dokan_1");
    if (pipe != nullptr && !pipe->isVisible()) {
        pipe->show();
        if (wld::fld::gmap::Gmap* const gmap = wld::fld::g_Manager->m_GmapManager->getGmap()) {
            gmap->enableMeshCollision("Evt_Dokan_Koopa", true);
        }
    }
}

// ---- the chest in the parrot's room ----

void KeepChestShut() {
    // It holds what Vivian's scene asks for, and moves chapter 4 on to after that scene.
    static bool s_IsShut = false, s_IsTold = false;
    if (!IsRoom("jin_08")) {
        s_IsShut = s_IsTold = false;
        return;
    }
    wld::fld::mobj::Mobj* const chest = FindObject("mobj_box_text");
    wld::fld::player::Player* const mario = features::GetPlayer();
    if (chest == nullptr || mario == nullptr) {
        return;
    }
    const bool isEarly = portOpenChapterStory(4) < GetStepOf("STG4_13_03");
    if (isEarly != s_IsShut) {
        s_IsShut = isEarly;
        if (chest->m_Access != nullptr) {
            chest->m_Access->disabledTypes = isEarly ? -1 : 0;
        }
    }
    const math::Vec3 way = chest->m_Position - mario->m_Position;
    const bool isNear = way.get_x() * way.get_x() + way.get_z() * way.get_z() < 25.0f;
    if (isEarly && isNear && !s_IsTold && features::IsFieldFree()) {
        s_IsTold = true;
        portSaveStateNotice(portTr("The lid won't budge. Maybe it will open once things around here have settled down."));
    }
    s_IsTold = s_IsTold && isNear;
}

// ---- Professor Frankly ----

void SendFranklyHome() {
    const int PEDESTAL = 18;  // the GameCube game's number of the pedestal's scene
    if (pouch::g_PouchData->exParty != wld::fld::party::EXPARTY_FRANKLI || portOpenHostStory() <= PEDESTAL || !features::IsFieldFree()) {
        return;
    }
    static as::ScriptHandle s_Script;
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/open_world.as");
    }
    if (s_Script.get() == nullptr) {
        return;
    }
    const as::ContextHandle context =
        as::g_Manager->createNamedContext("pce_frankly_home", s_Script, "void open_world::FranklyGoes()", 0, 0, as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        fprintf(stderr, "[open] Professor Frankly goes home: Rogueport's story is past the way back\n");
        as::g_Manager->executeContext(context);
    }
}

// ---- Doopliss ----

bool s_IsAsked = false, s_IsBold = false;  // the question is wanted; Mario goes on all the same
std::string s_AskedRoom;

void AskDoopliss() {
    if (!IsRoom("jin_04")) {
        s_IsAsked = false;
        if (s_AskedRoom != portOpenHostMap()) {
            s_AskedRoom = portOpenHostMap();
            s_IsBold = false;
        }
        return;
    }
    s_AskedRoom = "jin_04";
    if (!s_IsAsked || !features::IsFieldFree()) {
        return;
    }
    s_IsAsked = false;
    features::Page page;
    page.text = [] {
        return features::ToWide(std::string(portTr("You have a bad feeling about this... Something you'll need after this fight isn't with you yet!")) +
                                "\n" + portTr("Go on anyway?"));
    };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        rows.push_back({features::ToWide(portTr("Turn back")), [] { features::CloseAllPages(); }});
        rows.push_back({features::ToWide(portTr("Keep going")), [] {
            features::CloseAllPages();
            s_IsBold = true;
            tools::WhenFree([] { tools::Warp("jin_04", pouch::g_PouchData->beroName.c_str(), nullptr); });
        }});
        return rows;
    };
    features::OpenPage(page);
}

features::EachFrame s_Frame([] {
    if (!pce_IsOpenWorld() || portOpenHostInRoom() == 0 || pouch::g_PouchData->inBattle) {
        return;
    }
    KeepChestShut();
    AskDoopliss();
    static int s_Wait = 0;
    if (++s_Wait < 15) {
        return;
    }
    s_Wait = 0;
    PutSteps();
    OpenPoshleyPipe();
    SendFranklyHome();
    portOpenShineGoalCheck();
    // The level goes by the things held, whichever came last.
    pouch::g_PouchData->getHammerLv();
    pouch::g_PouchData->getBootsLv();
});

}  // namespace

namespace pce {
namespace paper_cut {

/** The lines of a text for a bubble, which breaks none itself: at most three to a page. */
std::string BreakLines(const std::string& text) {
    const int WIDTH = 32, LINES = 3;  // in letters; one of Chinese, Japanese or Korean counts as two
    std::string out;
    int width = 0, lines = 1;
    size_t gap = std::string::npos;  // of the last space on this line, in `out`
    int afterGap = 0;
    const auto breakAt = [&](size_t place, size_t length) {
        const std::string mark = lines < LINES ? "\n" : "<p>";
        lines = lines < LINES ? lines + 1 : 1;
        out.replace(place, length, mark);
        gap = std::string::npos;
    };
    for (size_t i = 0; i < text.size();) {
        if (text[i] == '<' || text[i] == '\n') {
            const size_t end = text[i] == '<' ? text.find('>', i) : i;
            const std::string mark = text.substr(i, end == std::string::npos ? end : end - i + 1);
            lines = mark == "<p>" ? 1 : mark == "\n" ? lines + 1 : lines;
            if (mark == "<p>" || mark == "\n") {
                width = afterGap = 0;
                gap = std::string::npos;
            }
            out += mark;
            i += mark.size();
            continue;
        }
        const unsigned char first = text[i];
        const size_t length = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        const int own = length >= 3 && first >= 0xe3 ? 2 : 1;
        if (width + own > WIDTH && first != ' ') {
            if (gap != std::string::npos) {
                breakAt(gap, 1);
                width = afterGap;
            } else {
                breakAt(out.size(), 0);
                width = 0;
            }
        }
        if (first == ' ') {
            gap = out.size();
            afterGap = 0;
        } else {
            afterGap += own;
        }
        width += own;
        out += text.substr(i, length);
        i += length;
    }
    return out;
}

void SayNext(const char* text) {
    features::SetText(SAYS, ToGameText(BreakLines(text).c_str()));
    pce_IsSpokenText(SAYS);  // (a line that opens its window would come in the game's own box)
    SayNextLine(SAYS);
}

void SayNextLine(const char* label) {
    s_SaysLabel = label;
    s_IsSaying = true;
}

bool MayFightDoopliss() {
    if (portOpenAskNamelessReady() || s_IsBold) {
        return true;
    }
    s_IsAsked = true;
    return false;
}

void PrepareRoom() {
    // The teleporter's house opens from outside once the last chapter can begin without the seventh.
    if (IsRoom("tik_00") && GetStoryStep(pce_GetOpenStory(pouch::pce_FindStoryEvent(pouch::g_PouchData->gswEvent))) >= GetStepOf("STG7_26")) {
        pouch::g_Switch->setGswf("GSWF_TIK_00_TENSOU_DOOR", true);
    }
}

bool IsOfficeOpen() {
    const int FIRST_MATCH = 133, RAWK_HAWK = 157, NEW_CHAMPION = 158;  // the GameCube game's numbers of these scenes
    const int story = portOpenStoryNow(3);
    return (portApNativeOn() || portOpenApFile()) && story > FIRST_MATCH && story < NEW_CHAMPION &&
           story != RAWK_HAWK;
}

}  // namespace paper_cut
}  // namespace pce

const char* pce_GetProgressiveItem(const char* id) {
    if (pce_IsOpenWorld() && pouch::g_PouchData != nullptr) {
        static const char* const LEVELS[][2] = {{"ITEM_KEY_BOOTS_LV2", "ITEM_KEY_BELLOWS"}, {"ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3"}};
        for (const auto& pair : LEVELS) {
            if (strcmp(id, pair[0]) == 0 && pouch::g_PouchData->checkItem(pair[0]) != 0) {
                return pair[1];
            }
        }
    }
    return id;
}

/** Here in this file: the blocks are put there each time the room is looked after (port/open_world.h). */
extern "C" void portOpenStepFrame(void) {}

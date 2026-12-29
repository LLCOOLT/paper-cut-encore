// Star Haven in this game, as in the GameCube game (port/src/aurora/pm64_haven_aurora.c): a golden pipe in Rogueport's plaza
// leads to it, both of its walkways lead back, and the first visit has a scene. The room is made on the player's device
// (room_files.cpp) while he walks about; until it is there, everybody keeps his place in Rogueport.
#include "haven.h"

#include <stdio.h>
#include <string.h>

#include <atomic>
#include <deque>
#include <string>
#include <thread>
#include <vector>

#include "encore/linked_fights.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "fs/elf_file.h"
#include "gfx/models/default_obj.h"
#include "gfx/model_component.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "mods/mods.h"
#include "mods/new_rooms.h"
#include "mods/pictures.h"
#include "nn/fs/fs_File.h"
#include "paper_cut/linked_boss.h"
#include "paper_cut/linked_fights.h"
#include "paper_cut/linked_members.h"
#include "port/discover.h"
#include "port/pm64.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "room_files.h"
#include "shared/shared.h"
#include "snd/snd.h"
#include "story_extras/people.h"
#include "wld/fld/data.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "zstd/zstd.h"

namespace pce {
namespace star_haven {
namespace {

namespace maplink = wld::fld::maplink;
using wld::fld::gmap::MapData;

const char TOWN[] = "gor_01";
const char PIPE[] = "star_haven_pipe";
const char TOP[] = "star_haven_pipe/Dokan";  // the part of it that one stands on
const f32 PIPE_X = 425.0f, PIPE_Z = 352.0f;  // in the plaza, one of the GameCube version's places: this game has a pipe of its own at the first
const f32 WAY_OUT = 63.0f;  // Mario is on a walkway, this far from the middle
const int PETAL_MEADOWS = 23;  // the story's number for the start of chapter 1

std::filesystem::path GetFolder() { return shared::GetSaveFolder() / "star_haven"; }

// ---------------------------------------------------------------------------------------------------------------------
// The room's files
// ---------------------------------------------------------------------------------------------------------------------

bool ReadGameFile(const std::string& name, std::vector<u8>* bytes) {
    nn::fs::FileHandle file;
    if (nn::fs::OpenFile(&file, ("contents:/" + name + ".zst").c_str(), nn::fs::OpenMode_Read).IsFailure()) {
        return false;
    }
    s64 size = 0;
    std::vector<u8> packed;
    bool isGood = nn::fs::GetFileSize(&size, file).IsSuccess() && size > 0;
    if (isGood) {
        packed.resize(size);
        isGood = nn::fs::ReadFile(file, 0, packed.data(), packed.size()).IsSuccess();
    }
    nn::fs::CloseFile(file);
    if (!isGood) {
        return false;
    }
    const unsigned long long whole = ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (whole == 0 || whole > 64 * 1024 * 1024) {  // also the numbers that stand for an error
        return false;
    }
    bytes->resize(whole);
    return ZSTD_decompress(bytes->data(), whole, packed.data(), packed.size()) == whole;
}

/** The room's pictures in the place of its model file's textures, on the thread that loads it. */
template <int I>
bool PutPicture(const nn::gfx::ResTexture&, mods::Picture* picture) {
    const u32 RGBA = 0xb;
    const int LEVELS = 5;  // (more would blur the parts of the picture with everything that has holes into each other)
    std::vector<u8> pixels;
    if (!ReadPictureFile(GetFolder() / GetPictures()[I].file, &picture->width, &picture->height, &pixels)) {
        return false;
    }
    picture->channels = RGBA;
    picture->levels.push_back(std::move(pixels));
    u32 width = picture->width, height = picture->height;
    for (int level = 1; level < LEVELS && width > 1 && height > 1; level++) {
        const std::vector<u8>& from = picture->levels.back();
        const u32 half = width / 2, halfHeight = height / 2;
        std::vector<u8> to(size_t(half) * halfHeight * 4);
        for (u32 y = 0; y < halfHeight; y++) {
            for (u32 x = 0; x < half; x++) {
                const u8* const corner = &from[(size_t(y) * 2 * width + x * 2) * 4];
                const u8* const four[4] = {corner, corner + 4, corner + width * 4, corner + width * 4 + 4};
                u32 alpha = 0;
                for (const u8* one : four) {
                    alpha += one[3];
                }
                for (int c = 0; c < 3; c++) {  // what isn't seen doesn't count for the colour
                    u32 sum = 0;
                    for (const u8* one : four) {
                        sum += one[c] * (alpha != 0 ? one[3] : 1);
                    }
                    to[(size_t(y) * half + x) * 4 + c] = u8(sum / (alpha != 0 ? alpha : 4));
                }
                to[(size_t(y) * half + x) * 4 + 3] = u8(alpha / 4);
            }
        }
        picture->levels.push_back(std::move(to));
        width = half;
        height = halfHeight;
    }
    return true;
}

template <int... I>
bool AddPictures(std::integer_sequence<int, I...>) {
    (mods::AddPictureChange((std::string(ROOM) + "/" + GetPictures()[I].texture).c_str(), PutPicture<I>), ...);
    return true;
}
const bool s_HasPictures = AddPictures(std::make_integer_sequence<int, 7>());

/** The game looks for the room's files among its own, and is led to ours. */
void ShowFiles() {
    for (const char* extension : {".bfres", ".cam", ".csb", ".ctb", ".probe.bntx", ".probe.header"}) {
        const std::string file = std::string(ROOM) + extension;
        mods::AddMadeFile("map/field/" + file, GetFolder() / file);
    }
}

enum State { STATE_NONE, STATE_WORKING, STATE_MADE, STATE_THERE, STATE_FAILED };
std::atomic<int> s_State = STATE_NONE;

/** The room gets its entry among the game's maps. */
bool AddMap() {
    const MapData* const sewers = g_Wld != nullptr && g_Wld->m_MapIdData.get() != nullptr ? wld::fld::gmap::FindMapDataByName("tik_05") : nullptr;
    if (sewers == nullptr) {
        return false;
    }
    MapData ours = *sewers;
    ours.m_Name = ours.m_MapId = ours.m_ModelName = ours.m_ScriptName = ROOM;  // (there is no such script, so the game takes its empty one)
    ours.m_RenderParamsId = "hei_06";  // the meadow's light
    return mods::AddRoom(ours);
}

/** Makes the files if somebody waits for the room, and shows them to the game once they are there. */
void UpdateFiles(bool isWanted) {
    if (s_State == STATE_NONE && HasFiles(GetFolder())) {
        s_State = STATE_MADE;
    }
    if (s_State == STATE_NONE && isWanted) {
        s_State = STATE_WORKING;
        std::thread([folder = GetFolder()] { s_State = MakeFiles(folder, ReadGameFile) ? STATE_MADE : STATE_FAILED; }).detach();
    }
    if (s_State == STATE_MADE && AddMap()) {
        ShowFiles();
        s_State = STATE_THERE;
        fprintf(stderr, "[star_haven] the room is there\n");
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The ways
// ---------------------------------------------------------------------------------------------------------------------

/** One of the linked games has somebody who waits there: from chapter 1 on, as in the GameCube game. */
bool IsWanted() {
    if (features::IsModeOn() || !modes::HasReached(PETAL_MEADOWS)) {
        return false;
    }
    if (portPm64Linked() != PM64_NONE) {
        return true;
    }
    if (portStateSyncOn() || portReplayActive()) {
        return false;
    }
    const auto isOn = [](const char* key) { return linked::GetSetting(key, 1, 0, 1) != 0; };
    return (isOn("spm_bosses") && linked::fights::IsThere(linked::fights::FIGHT_SPM)) || (isOn("ss_bosses") && linked::fights::IsThere(linked::fights::FIGHT_SS)) ||
           (isOn("ss_things") && portSsOn() != 0);
}

std::string GetWayBack() {
    const math::Vec3 pipe = modes::ToRoom(TOWN, PIPE_X, 0.0f, PIPE_Z);
    char text[64];
    snprintf(text, sizeof(text), "*%.1f,%.1f,%.1f,270", pipe.get_x() - 6.0f, pipe.get_y(), pipe.get_z());
    return text;
}

void Paint(wld::chr::Chr* character) {
    gfx::models::DefaultObj* const model = character->m_ModelLoads.m_Model.get() != nullptr ? character->m_ModelLoads.m_Model->getCurrentObj() : nullptr;
    if (model != nullptr) {
        gfx::OverWriteColorComponent* const colour = model->getComponent<gfx::OverWriteColorComponent>();
        colour->m_Enable = true;
        colour->m_Albedo = math::Vec3(1.0f, 0.72f, 0.16f);
        colour->m_Alpha = 0.8f;
        colour->m_EmissionAlpha = 0.0f;
    }
}

/** The golden pipe in the plaza: one of the game's own, with a way of its own that is taken as theirs are. */
void UpdatePipe() {
    wld::fld::mobj::Manager* const manager = wld::fld::g_Manager->m_MobjManager;
    if (wld::fld::mobj::Mobj* const pipe = wld::fld::mobj::GetHandle(PIPE, wld::fld::mobj::MobjHandle()).get()) {
        Paint(pipe);
        if (features::IsFieldFree()) {
            pipe->changeAnime("C2", 0, 0.0f, false, false);  // the kind that is in the ground until it has come up
            pipe->show();
        }
        return;
    }
    if (!features::IsFieldFree()) {
        return;
    }
    static bool s_IsTold = false;
    const char* kind = nullptr;
    for (const char* each : {"Mobj_Dokan", "Mobj_DokanPopUp"}) {
        const wld::fld::mobj::MobjData* const data = wld::fld::data::FindMobjData(each);
        if (kind == nullptr && data != nullptr && wld::fld::data::FindModelMobj(data->model, false) != nullptr) {
            kind = each;
        }
    }
    if (kind == nullptr) {
        fprintf(stderr, "%s", s_IsTold ? "" : "[star_haven] this game has no pipe to show\n");
        s_IsTold = true;
        return;
    }
    const math::Vec3 place = modes::ToRoom(TOWN, PIPE_X, 0.0f, PIPE_Z);
    wld::fld::mobj::EntryParam param = {};
    param.name = PIPE;
    param.kind = kind;
    param.pos[0] = place.get_x();
    param.pos[1] = place.get_y();
    param.pos[2] = place.get_z();
    param.index = -1;
    wld::fld::mobj::Mobj* const object = new (manager->m_MobjAlloc.Alloc()) wld::fld::mobj::Mobj(manager);
    object->init(param);
    manager->m_ChrList.push_back(*object);

    maplink::LinkData way = {};
    way.m_Map = TOWN;
    way.m_Name = PIPE;
    way.m_NextMap = ROOM;
    way.m_NextName = ARRIVAL;
    way.m_PlayerKind = "マリオ";
    way.m_Kind = "土管：下";
    way.m_Locate = TOP;
    way.m_Dir = "右";
    way.m_ExitFadeOut = way.m_NextFadeIn = way.m_DirSub = way.m_DokanLobj = way.m_DokanAnim = way.m_DokanCamera = "";
    way.m_GoalLocate = way.m_EnterLocate = way.m_EnterFunc = "none";
    way.m_ExitFunc = "gor::stopFieldBGMExitDefaultDokan";
    way.m_OnOff = "ON";
    maplink::Manager* const ways = wld::fld::g_Manager->m_MaplinkManager;
    ways->addLink(way);
    if (maplink::LinkNode* const node = ways->m_Links[ways->m_Count - 1]) {
        ways->m_Ctrls[node->getType()]->entry(node);  // the map's own ways got theirs when it was opened
    }
    portDiscoverReady("haven_pipe");
    fprintf(stderr, "[star_haven] the golden pipe (%s) stands in Rogueport\n", kind);
}

std::u16string Say(const char* english) { return modes::MakePages(portTr(english)); }

/** What the first of the waiting friends says to Mario when he comes for the first time. */
void Greet() {
    if (linked::GetKept("star_haven_seen") != 0) {
        return;
    }
    linked::Keep("star_haven_seen", 1);
    std::string friendName;
    for (int partner = 1; partner < PM64_PARTNER_COUNT && friendName.empty(); partner++) {
        const std::string name = "linked_npc_" + std::to_string(partner);
        friendName = wld::fld::g_Manager->m_NpcManager->find(name.c_str()) != nullptr ? name : "";
    }
    const auto open = [](const std::u16string& text, const std::string& speaker) {
        features::Page page;
        page.text = [text] { return text; };
        page.rows = [] { return std::vector<features::Page::Row>(); };
        page.speaker = speaker;
        features::OpenPage(page);
    };
    // (the page that is opened last is read first)
    if (!friendName.empty()) {
        open(Say("Mario! You found us! This is our Star Haven, where we wait for you.<k>") + u"\n\n" +
                 Say("Talk to any of us and we'll come along. Rowf and the old fights' board are here too!<k>"),
             friendName);
    }
    open(Say("Starlight falls softly on a quiet plaza, high above the clouds.<k>"), "");
}

int s_Here = 0;  // frames in which Mario was free there

/** The Thousand-Year Door's own theme, as in the GameCube game; the game's own way of asking for it, which linked music hears too. */
void PlayMusic() {
    if (s_Here == 0) {
        snd::bgm::Play("BGM_FLD_TTYD_S7", 0.0f, 3.0f, 1.0f, 0);
    }
}

void Update() {
    const bool isInGame = features::IsInGame() && pouch::g_PouchData != nullptr;
    const bool isWanted = isInGame && IsWanted();
    UpdateFiles(isWanted);
    if (!isInGame || s_State != STATE_THERE || wld::fld::g_Manager == nullptr || !wld::fld::g_Manager->m_MapLoaded || wld::fld::g_Manager->m_SceneMap ||
        features::IsModeOn()) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (map == TOWN && isWanted) {
        UpdatePipe();
    }
    if (map != ROOM) {
        s_Here = 0;
        return;
    }
    if (!features::IsFieldFree()) {
        return;
    }
    if (s_Here == 0) {
        // The room has no doors, and travelling leaves a room by one of its ways: this one has no place in it.
        maplink::LinkData way = {};
        way.m_Map = ROOM;
        way.m_Name = PIPE;
        way.m_NextMap = TOWN;
        static const std::string s_WayBack = GetWayBack();
        way.m_NextName = s_WayBack.c_str();
        way.m_PlayerKind = "マリオ";
        way.m_Kind = "イベント";
        way.m_Dir = "none";
        way.m_Locate = way.m_ExitFadeOut = way.m_NextFadeIn = way.m_DirSub = way.m_DokanLobj = way.m_DokanAnim = way.m_DokanCamera = "";
        way.m_GoalLocate = way.m_EnterLocate = way.m_EnterFunc = way.m_ExitFunc = "none";
        way.m_OnOff = "OFF";
        wld::fld::g_Manager->m_MaplinkManager->addLink(way);
    }
    PlayMusic();
    if (++s_Here == 60) {  // (by then everybody stands in his place)
        portDiscoverUsed("haven_pipe");
        Greet();
    }
    if (fabsf(features::GetPlayer()->m_Position.get_x()) > WAY_OUT) {
        people::GoTo(TOWN, GetWayBack().c_str());
    }
}
features::EachFrame s_Frame(Update);

}  // namespace

bool IsOpen() { return s_State == STATE_THERE && features::IsInGame() && IsWanted(); }
bool IsHere() { return features::IsInGame() && pouch::g_PouchData->mapName == ROOM; }
bool Visit() { return IsOpen() && !IsHere() && people::GoTo(ROOM, ARRIVAL); }

void CheckFile() {
    pouch::PouchData* const file = pouch::g_PouchData;
    if (file == nullptr || !(file->mapName == ROOM) || (HasFiles(GetFolder()) && (s_State == STATE_THERE || s_State == STATE_MADE))) {
        return;
    }
    if (s_State == STATE_NONE && MakeFiles(GetFolder(), ReadGameFile)) {
        s_State = STATE_MADE;
        UpdateFiles(true);
        if (s_State == STATE_THERE) {
            return;
        }
    }
    file->mapName = TOWN;
    file->beroName = GetWayBack();
    fprintf(stderr, "[star_haven] the file is opened in Rogueport\n");
}

}  // namespace star_haven
}  // namespace pce

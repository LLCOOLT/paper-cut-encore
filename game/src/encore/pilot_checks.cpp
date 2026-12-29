// Steps of the test player for the features (features/): "where WORDS" in a story script does or shows one of the things
// below. They only run in a game that a script plays (PCE_SCRIPT); tests/features/live.py drives them.
//
//   set KEY VALUE             an option, by its name in options.txt; "set all on -KEY -KEY.." gives every option another
//                             value than its own but those, "set all off" gives all their own back
//   get KEY                   its value
//   button KEY                chooses an option of the kind "button"
//   mode ID                   starts a mode; leave_mode: ends the one that is on
//   dojo BOSS MOVE            practises an attack of a boss, by their places in the dojo's lists
//   works [ID N VALUE]        what the enemies' scripts keep in their numbers; first writes one of them
//   fuse                      opens the page where badges are fused
//   party [ROW]               a game of the room's party page (features/online/party_page.h); alone: the page
//   tower skip                climbs over the Paper Tower's floor
//   stats                     one line of numbers: the file, Mario, the camera, the battle
//   page                      the message that waits, and the rows of its list
//   row N                     puts the list's cursor on a row
//   battle NAME               starts a battle
//   choose PATH               the answer of the next window for a file or folder, which a test doesn't open
//   player AUTO GOD POWER     PCE_AUTO_BATTLE, PCE_GOD and PCE_GOD_POWER from now on
//   wear PLACE MEMBER [1]     another game's friend (port/members.h) in a partner's place; 1: he comes along from the next room on
//   wish NAME                 the weapon that PCE_AUTO_BATTLE uses whenever it can: a part of its name, nothing: any
//   messages 0|1              whether messages are read and choices taken without a step
//   pouch FIELD NUMBER        sets hp, fp, coin, ap, maxap, level, points, stars, maxhp, maxfp, bp
//   event NAME                sets where the story is ("STG3_34"); flag NAME 0|1: a flag of the save
//   item ID / drop ID / wear ID
//   warp MAP [ENTRANCE]
//   script FILE FUNCTION      runs a script of the features folder
//   styles [LABEL]            the styles of message windows, or the one of a text
//   checksave                 reads the save on the disk and compares it with what is played
//   file NAME                 writes the player's file as text to the save folder
//   places X,Y,Z ...          the floor, the walls and who is there; with "g" before X a place of the GameCube version's
//   people                    who is on the map
//   things                    the objects and items of the map
//   key NUMBER 0|1            holds a key of the keyboard; let go before a step presses buttons
//   hands off|on             whether keys, mouse and pad play instead of the steps' buttons
//   pad BUTTONS LX LY RX RY   an Xbox-style controller; shake: how hard it shook since the last time
//   plug                      that controller is one that SDL knows, with a name and a number of its own
//   later MILLISECONDS BUTTONS   a press of that controller after so long, for a game that stands still until then
//   extra VENDOR PRODUCT BUTTONS LX LY   a controller that Windows gives no number, its buttons by SDL's bits
//   pads PLAYER BUTTONS LX LY RX RY   the same for player 2, 3 or 4 (features/coop); "pads PLAYER off": unplugged
//   settings PLACE            opens the settings page there: "Multiplayer", "Multiplayer/Online/Play online"; alone it closes it
//   form SECTION [ID [DIR]]   the rows of a form of the pause menu ("_" is a blank); with ID that row is chosen first
//   leave_room                of the online play
//   seat CHARACTER            a guest plays 2 the partner or Luigi, 3 or 4 a companion of the host's game, 0 his own Mario
//   call KIND SEAT            1 come to me, 2 go to them, 3 everyone
//   garble COPIES             so many broken copies of every message of another player are read as well (0: none)
//   watch SEAT                another player's battle (-1: no more); letter N: writes one to a friend
//   search LABEL              what the settings page looks for
//   read                      the buttons and sticks as the game gets them
//   unit ID HP                a fighter's HP
//   computer 0..3             who has the other side in Versus: a player, or the computer (easy, normal, hard)
//   versus KEY=VALUE..|fight|ladder the set-up of Versus as in versus.txt (what is left out goes back to its default); a fight or the ladder begins
//   lobby open|friends|quick|join CODE|now|leave   of the raid's page; alone: how it stands
//   master SEAT               a boss rush of the room whose enemies this seat has (0: the host)
//   holds ID ITEM             what a fighter carries
//   random SEED
//   motion CLIP [FRAME]       Play as: the one played moves as if Mario played this animation; at a frame: stands still there
//   motion check|off          what each animation of Mario's becomes; Mario's own again
//   net                       tries each way to another computer
//   nap MILLISECONDS          of real time, for the threads of the sound and the controller
//   mouse X Y / click N / wheel N / push X Y
//   touch BUTTONS X Y
//   type TEXT                 what is typed when the game asks next ("_" is a blank)
//   clip [TEXT]               shows or sets the test's clipboard
//   sound                     how loud it was since the last time, and what the volume makes of it
//   kit list ROWS | notice TEXT | plate KIND X Y TEXT | panel KIND W H | off   parts of the menus' kit (features/game_ui)
//   picture NAME              the picture into the save folder
//   window WIDTH HEIGHT       pictures from now on as a window of this size shows them; 0 0: only the game's
//   layers                    the layers of the HUD by name; layers NAME: the bones of one, with where they are
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <deque>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "as/context.h"
#include "send_saves/pages.h"
#include "paper_cut/fights_numbers.h"
#include "shared/shared.h"
extern "C" {
#include "port/battle_log.h"
#include "port/pause_forms.h"
#include "port/dojo.h"
#include "port/badge_builder.h"
#include "port/platform.h"
}
#include "as/manager.h"
#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "game_ui/game_ui.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "mode_kit/kit.h"
#include "paper_cut/text_tags.h"
#include "paper_cut/world_letters.h"
#include "play_as_anims/show.h"
#include "special_places/places.h"
#include "encore/features.h"
#include "encore/save_code.h"
#include "pcc/json.h"
#include "shared/save_files.h"
#include "encore/pilot_battle.h"
#include "battle_kit/battle_kit.h"
#include "framework/kit.h"
#include "paper_cut/comfort_saves.h"
#include "paper_cut/linked_members.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "framework/settings.h"
#include "port/postgame_extra.h"
#include "port/modes.h"
#include "port/pit1000.h"
#include "port/raid.h"
#include "runs/runs.h"
#include "gfx/camera.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "gfx/models/default_obj.h"
#include "hid/manager.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "pce/test_faults.h"
#include "pce/audio.h"
#include "pce/controls.h"
#include "pce/typing.h"
#include "pce/display.h"
#include "pce/files.h"
#include "pce/gfx.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "pce/pads.h"
#include "pce/testing.h"
#include "pce/touch.h"
#include "port/b2_adventure.h"
#include "port/dojo_list.h"
#include "port/versus.h"
#include "port/quick_states.h"
#include "pouch/pouch.h"
#include "pouch/gsw_event.h"
#include "pouch/switch.h"
#include "online/party_page.h"
#include "online/room_mode.h"
#include "paper_cut/controllers_pads.h"
#include "paper_cut/original_check.h"
#include "tool_kit/capture.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "ui/hud/message_window.h"
#include "ui/hud/selector.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/cam/manager.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

bool pce_HasGswEvent(const char* name);  // pouch/script.cpp

namespace pce {
void LookForKeptPit();  // features/pit_1000/pit_1000.cpp
namespace online {
bool CanWatchBattle(int seat);  // features/online/online.h
void AskCharacter(int character);  // features/paper_cut/online_seats.h
enum CallKind : int;               // features/paper_cut/online_calls.h
bool SendCall(CallKind kind, int seat, const char** why);
void SetGarble(int copies);      // features/online/garble.h
void WatchBattle(int seat);
}
}  // namespace pce

// Paper Cut's (extern/paper_cut/include/port/settings.h)
extern "C" int* portSettingsFind(const char* key);
extern "C" int* portSettingsFieldValue(const char* key);
extern "C" int portSettingsLayoutCheck(void);
extern "C" int portSettingsSaveIfChanged(void);
// (port/postgame.h)
extern "C" int portTowerSkip(const char** why);
extern "C" void portSettingsToggle(void);
bool pce_ShowScene(const std::string& id);  // features/screening_room
extern "C" void portSettingsOpenAt(const char* tab);
extern "C" void portSettingsShowSearch(const char* label);
// (port/statesync.h)
extern "C" void portStateSyncLeave(void);

namespace {

using namespace pce;

#define SAY(...) (fprintf(stderr, "[check] " __VA_ARGS__), fputc('\n', stderr))

bool s_ReadsMessages = true;
bool s_IsHandsOff = false;
std::deque<std::string> s_Typed;

/** What the player reads: the text without the game's tags and line ends. */
std::u16string Strip(const u16* text) {
    std::u16string out;
    for (; text != nullptr && *text != 0; text++) {
        if (*text == LMS_CHAR_TAG) {
            text += 3 + text[3] / sizeof(u16);  // group, tag, size in bytes, and what it holds
        } else if (*text != 0x0f) {
            out.push_back(static_cast<char16_t>(*text));
        } else {
            text += 2;
        }
    }
    return out;
}

ui::hud::Selector* GetSelector() {
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            if (window.m_Selector != nullptr && window.m_Selector->m_State == ui::hud::Selector::STATE_CHOOSE) {
                return window.m_Selector;
            }
        }
    }
    if (msg::g_Manager != nullptr) {
        for (msg::Message& message : msg::g_Manager->m_Messages) {  // one that a text opened by itself
            if (message.m_Label[0] != 0 && message.m_Selector != nullptr && message.m_Selector->m_State == ui::hud::Selector::STATE_CHOOSE) {
                return message.m_Selector;
            }
        }
    }
    return nullptr;
}

void ShowPage() {
    if (msg::g_Manager == nullptr) {
        return;
    }
    for (msg::Message& message : msg::g_Manager->m_Messages) {
        if (message.m_Label[0] == '\0') {
            continue;
        }
        const bool isWaiting = message.isSelect() || message.isKeyWait() || message.isPageKeyWait();
        SAY("message %s%s", message.m_Label, isWaiting ? " waits" : "");
        testing::Say("text", Strip(reinterpret_cast<const u16*>(msg::g_Manager->getText(message.m_Label))));
    }
    if (const ui::hud::Selector* selector = GetSelector()) {
        SAY("list %s, row %d of %d", selector->m_Label.c_str(), selector->m_CursorRow, selector->m_RowCount);
        for (int i = 0; i < selector->m_RowCount && i < ui::hud::Selector::ROW_COUNT; i++) {
            std::u16string row(selector->m_Rows[i].m_Text, static_cast<size_t>(selector->m_Rows[i].m_Length));
            row.push_back(0);
            testing::Say(("row " + std::to_string(i)).c_str(), Strip(reinterpret_cast<const u16*>(row.c_str())));
        }
    }
}

void ShowStats() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const wld::fld::Manager* field = wld::fld::g_Manager;
    const wld::fld::player::Player* player = features::GetPlayer();
    if (pouch == nullptr) {
        SAY("stats none");
        return;
    }
    const char* state = !features::IsInGame() ? "title" : field->isBattle() ? "battle" : features::IsFieldFree() ? "free" : "busy";
    SAY("stats state=%s mode=%d map=%s hp=%d maxhp=%d fp=%d maxfp=%d coin=%d ap=%d maxap=%d level=%d points=%d bp=%d maxbp=%d partner=%d php=%d "
        "story=%s stars=%d pieces=%d crowd=%g page=%d", state, features::IsModeOn(), pouch->mapName.c_str(), pouch->hp, pouch->maxHp, pouch->fp,
        pouch->maxFp, pouch->coin, pouch->ap, pouch->maxAp, pouch->level, pouch->starPoint, pouch->unallocatedBp, pouch->maxBp,
        static_cast<int>(pouch->followingParty), pouch->party[pouch->followingParty].hp, pouch->gswEvent, pouch->starStones, pouch->starPiece,
        static_cast<double>(pouch->audienceCount), features::IsPageOpen());
    const ::gfx::Camera* camera = wld::cam::GetCamera();
    if (player != nullptr) {
        const math::Vec3 at = player->m_Position;
        SAY("mario x=%.3f y=%.3f z=%.3f dir=%.2f", static_cast<double>(at.get_x()), static_cast<double>(at.get_y()), static_cast<double>(at.get_z()),
            static_cast<double>(player->m_Dir));
    }
    if (camera != nullptr && camera->m_View != nullptr) {
        const auto& eye = camera->m_View->m_Eye;
        const auto& goal = camera->m_View->m_At;
        SAY("camera ex=%.3f ey=%.3f ez=%.3f ax=%.3f ay=%.3f az=%.3f", static_cast<double>(eye.GetX()), static_cast<double>(eye.GetY()),
            static_cast<double>(eye.GetZ()), static_cast<double>(goal.GetX()), static_cast<double>(goal.GetY()), static_cast<double>(goal.GetZ()));
    }
    if (features::IsInGame() && field->isBattle() && wld::btl::g_BattleWork != nullptr) {
        const wld::btl::BattleWork* work = wld::btl::g_BattleWork;
        SAY("battle turn=%d stage=%d", static_cast<int>(work->m_Turn), static_cast<int>(work->m_SeqStage));
        for (const wld::btl::unit::BTLUNIT* unit : work->m_Units) {
            if (unit != nullptr) {
                SAY("unit id=%d kind=%s side=%d hp=%d maxhp=%d fp=%d sleep=%d", unit->m_Id, unit->m_Kind.c_str(), unit->m_Belong, unit->m_Hp, unit->m_MaxHp,
                    unit->m_Fp, static_cast<int>(unit->m_Status.m_SleepTurn));
            }
        }
    }
}

/** What is at a place of the room, "X,Y,Z", or with a "g" before it a place of the GameCube version's: the floor under it, the
 *  nearest wall and who or what stands there. */
void ShowPlace(const std::string& word) {
    const bool isGameCube = word[0] == 'g';
    float x = 0.0f, y = 0.0f, z = 0.0f;
    sscanf(word.c_str() + (isGameCube ? 1 : 0), "%f,%f,%f", &x, &y, &z);
    const math::Vec3 at = isGameCube ? modes::ToRoom(pouch::g_PouchData->mapName, x, y, z) : math::Vec3(x, y, z);
    CollisionResult result;
    if (g_CollisionScene == nullptr ||
        !g_CollisionScene->checkFloor(CollisionSegment(math::Vec3(at.get_x(), at.get_y() + 3.0f, at.get_z()),
                                                       math::Vec3(at.get_x(), at.get_y() - 100.0f, at.get_z())), &result)) {
        SAY("place %s = %.1f,%.1f,%.1f NO FLOOR", word.c_str(), at.get_x(), at.get_y(), at.get_z());
        return;
    }
    const f32 floor = result.m_Hit.m_Pos.get_y();
    const std::string shape = result.m_Shape != nullptr ? result.m_Shape : "";
    f32 wall = 99.0f;
    std::string wallName;
    for (int i = 0; i < 16; i++) {
        const f32 angle = static_cast<f32>(i) * 0.3926991f;
        CollisionResult side;
        const math::Vec3 from(at.get_x(), floor + 1.5f, at.get_z());
        if (g_CollisionScene->checkSegment(&side, CollisionSegment(from, math::Vec3(from.get_x() + cosf(angle) * 20.0f, from.get_y(), from.get_z() + sinf(angle) * 20.0f)), nullptr, 0)) {
            const f32 distance = hypotf(side.m_Hit.m_Pos.get_x() - from.get_x(), side.m_Hit.m_Pos.get_z() - from.get_z());
            if (distance < wall) {
                wall = distance;
                wallName = side.m_Shape != nullptr ? side.m_Shape : "?";
            }
        }
    }
    std::string near;
    const auto look = [&](const wld::chr::Chr& chr) {
        const f32 distance = hypotf(chr.m_Position.get_x() - at.get_x(), chr.m_Position.get_z() - at.get_z());
        if (distance < 8.0f && fabsf(chr.m_Position.get_y() - floor) < 12.0f) {
            char text[120];
            snprintf(text, sizeof(text), " %s:%.1f", chr.m_Name, distance);
            near += text;
        }
    };
    for (const wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) look(chr);
    for (const wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) look(chr);
    SAY("place %s = %.1f,%.1f,%.1f floor %.2f (%s) wall %.1f (%s) near%s", word.c_str(), at.get_x(), at.get_y(), at.get_z(), floor, shape.c_str(), wall,
        wallName.c_str(), near.c_str());
}

/** An option's value by its text; -1 when it can't be. */
int GetValue(const features::Option& option, const std::string& text) {
    for (size_t i = 0; i < option.choices.size(); i++) {
        if (option.choices[i] == text) {
            return static_cast<int>(i);
        }
    }
    return option.kind != features::Option::KIND_NUMBER && text == "on" ? 1 : text == "off" ? 0 : atoi(text.c_str());
}

/** `skips` holds " -KEY" for each option that stays as it is. */
void SetAll(bool isOn, const std::string& skips) {
    int count = 0;
    for (const features::Package& package : features::GetPackages()) {
        for (const features::Option& option : package.options) {
            if (option.kind == features::Option::KIND_BUTTON || (skips + " ").find(" -" + option.key + " ") != std::string::npos ||
                (skips + " ").find(" -" + package.id + " ") != std::string::npos) {
                continue;
            }
            // Another value than its own: the last one, or the first when that is its own.
            const int last = option.minimum + (option.maximum - option.minimum) / option.step * option.step;
            const int value = !isOn ? option.standard : option.standard != last ? last : option.minimum;
            if (features::GetSetting(option.key.c_str()) != value) {
                features::SetSetting(option.key, value);
                count++;
            }
        }
    }
    SAY("%d options changed", count);
}

bool SetPouch(const std::string& field, int number) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const struct {
        const char* name;
        s16* value;
    } FIELDS[] = {
        {"hp", &pouch->hp}, {"fp", &pouch->fp}, {"coin", &pouch->coin}, {"ap", &pouch->ap}, {"maxap", &pouch->maxAp}, {"level", &pouch->level},
        {"points", &pouch->starPoint}, {"maxhp", &pouch->maxHpBase}, {"maxfp", &pouch->maxFpBase}, {"bp", &pouch->maxBp}, {"pieces", &pouch->starPiece},
    };
    for (const auto& entry : FIELDS) {
        if (field == entry.name) {
            *entry.value = static_cast<s16>(number);
            pouch->reviseMarioParam();
            return true;
        }
    }
    if (field == "stars") {
        pouch->starStones = static_cast<u16>(number);
        return true;
    }
    if (field == "crowd") {
        pouch->audienceCount = static_cast<f32>(number);
        return true;
    }
    if (field == "php") {
        pouch->party[pouch->followingParty].hp = static_cast<s16>(number);
        return true;
    }
    return false;
}

// The sound's thread adds up, the check takes it.
std::atomic<double> s_Left{0.0}, s_Right{0.0};
std::atomic<int> s_Frames{0};

std::mutex s_RecordMutex;
FILE* s_Record = nullptr;
void Record(const int16_t* samples, int frames) {
    std::lock_guard<std::mutex> lock(s_RecordMutex);
    if (s_Record != nullptr && frames > 0) {
        fwrite(samples, 4, static_cast<size_t>(frames), s_Record);
    }
}

void Listen(const int16_t* samples, int frames) {
    double left = 0.0, right = 0.0;
    for (int i = 0; i < frames; i++) {
        left += samples[i * 2] * samples[i * 2];
        right += samples[i * 2 + 1] * samples[i * 2 + 1];
    }
    s_Left = s_Left + left;
    s_Right = s_Right + right;
    s_Frames += frames;
}

void ShowSound() {
    const int frames = s_Frames.exchange(0);
    const double left = s_Left.exchange(0.0), right = s_Right.exchange(0.0), count = frames > 0 ? frames : 1;
    const double volume = audio::IsMuted() ? 0.0 : static_cast<double>(audio::GetLoudness());
    SAY("sound frames=%d left=%.1f right=%.1f volume=%.2f speakers=%d background=%d", frames, sqrt(left / count), sqrt(right / count), volume,
        audio::GetSpeakers(), audio::IsMutedInBackground());
}

/** The HUD's layers, or the bones of one of them: number, parent, name and place in the layer. */
void ShowLayers(const std::string& name) {
    if (ui::g_Manager == nullptr) {
        return;
    }
    if (name.empty()) {
        for (const auto& entry : ui::g_Manager->m_Binds) {
            SAY("layer %s", entry.first.c_str());
        }
        return;
    }
    const ui::Layer* layer = ui::g_Manager->findBind(name.c_str());
    if (layer == nullptr || layer->m_Model == nullptr || layer->m_Model->m_Obj == nullptr || layer->m_Model->m_Obj->m_Locators == nullptr) {
        SAY("layers FAILED: %s", name.c_str());
        return;
    }
    const nn::g3d::SkeletonObj* skeleton = layer->m_Model->m_Obj->m_Locators->m_Skeleton;
    for (int i = 0; i < skeleton->GetBoneCount(); i++) {
        const auto& at = skeleton->GetWorldMtxArray()[i]._m.val[3];
        SAY("bone %d of %d %s x=%.0f y=%.0f", i, skeleton->GetResource()->GetBone(i)->GetParentIndex(), skeleton->GetResource()->GetBone(i)->GetName(),
            static_cast<double>(vgetq_lane_f32(at, 0)), static_cast<double>(vgetq_lane_f32(at, 1)));
    }
}

std::string GetSaveFile(const std::string& name) { return files::GetSaveDirectory() + "/" + name; }

}  // namespace

bool pce_PilotModes(const std::string& step, const std::vector<std::string>& words);  // pilot_modes.cpp

/** For the pilot: whether it reads the messages by itself. */
bool pce_PilotReadsMessages() { return s_ReadsMessages; }

/** For the pilot: whether the keyboard, the mouse and the controller of the test play, and it keeps its own buttons back. */
bool pce_PilotIsHandsOff() { return s_IsHandsOff; }

/** For the pilot: the next text that a step has typed ahead. */
bool pce_PilotTypes(std::string* text) {
    if (s_Typed.empty()) {
        return false;
    }
    *text = s_Typed.front();
    s_Typed.pop_front();
    return true;
}

/** What the step "kit" shows, until "kit off". */
struct KitTest {
    int plate = -1, panel = -1;
    std::u16string text;
    f32 x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};
KitTest s_Kit;

void DrawKit() {
    static game_ui::Plate* s_Plates[game_ui::PLATE_KIND_COUNT] = {};
    static game_ui::Panel* s_Panel = nullptr;
    static game_ui::Layouts s_Layouts;
    if (s_Kit.plate >= 0 && s_Kit.plate < game_ui::PLATE_KIND_COUNT) {
        game_ui::Plate*& plate = s_Plates[s_Kit.plate];
        if (plate == nullptr) {
            plate = new game_ui::Plate(static_cast<game_ui::PlateKind>(s_Kit.plate));
        }
        plate->set(s_Kit.text, s_Kit.x, s_Kit.y);
    }
    if (s_Kit.panel >= 0 && s_Kit.panel < game_ui::PANEL_KIND_COUNT && s_Panel == nullptr) {
        s_Panel = new game_ui::Panel(static_cast<game_ui::PanelKind>(s_Kit.panel));
        s_Panel->load(&s_Layouts);
    }
    if (s_Panel != nullptr && s_Kit.panel < 0) {
        s_Layouts.release();
        delete s_Panel;
        s_Panel = nullptr;
    }
    if (s_Panel != nullptr) {
        s_Panel->set({s_Kit.x, s_Kit.y, s_Kit.width, s_Kit.height}, 20.0f);
        s_Panel->draw();
    }
}
features::EachFrame s_DrawKit(DrawKit);

void OpenTestList(int count) {
    game_ui::ListPage page;
    page.title = [] { return std::u16string(u"A list"); };
    page.rows = [count] {
        static int s_Turned = 0;
        std::vector<game_ui::ListRow> rows;
        for (int i = 0; i < count; i++) {
            game_ui::ListRow row = {u"Row " + paper_cut::ToGameText(std::to_string(i + 1).c_str()), i % 3 == 0 ? paper_cut::ToGameText(std::to_string(s_Turned).c_str()) : u"",
                                    u"What row " + paper_cut::ToGameText(std::to_string(i + 1).c_str()) + u" does, in words that are long enough to need the second line of the window."};
            row.isDim = i == 2;
            row.isChecked = i == 1;
            row.choose = [i] {
                SAY("kit row %d chosen", i + 1);
                if (i == 3) {
                    OpenTestList(2);
                }
            };
            if (i % 3 == 0) {
                row.turn = [](int by) { s_Turned += by; };
            }
            rows.push_back(row);
        }
        return rows;
    };
    page.closed = [count] { SAY("kit list of %d closed", count); };
    game_ui::OpenList(page);
}

/** Does the step `what`. False: it is none of these. */
bool pce_PilotCheck(const std::string& what) {
    std::stringstream stream(what);
    std::string command;
    std::vector<std::string> w;
    stream >> command;
    for (std::string word; stream >> word;) {
        w.push_back(word);
    }
    const auto text = [&w](size_t i) { return i < w.size() ? w[i] : std::string(); };
    const auto number = [&w](size_t i) { return i < w.size() ? static_cast<int>(strtol(w[i].c_str(), nullptr, 0)) : 0; };
    const std::string rest = w.empty() ? "" : what.substr(what.find(w[0], command.size()));
    if (pce_PilotModes(command, w)) {
        return true;
    }
    if (command == "set" && text(0) == "all") {
        SetAll(text(1) == "on", what);
    } else if (command == "set") {
        const features::Option* option = features::FindOption(text(0));
        SAY("set %s %s", rest.c_str(), option != nullptr && features::SetSetting(text(0), GetValue(*option, text(1))) ? "done" : "FAILED");
    } else if (command == "get") {
        SAY("get %s %d", text(0).c_str(), features::GetSetting(text(0).c_str()));
    } else if (command == "button") {
        features::PressButton(text(0));
    } else if (command == "mode") {
        features::RequestMode(text(0));
    } else if (command == "dojo") {
        PortDojoSetup setup = {};
        setup.practice = 1;
        setup.boss = number(0);
        setup.move = number(1);
        const char* why = "";
        SAY("dojo %s", portDojoStart(&setup, &why) != 0 ? "begins" : why);
    } else if (command == "practice") {  // the dojo with the opponent, when it attacks, the first partner, every move lent
        PortDojoSetup setup = {};
        setup.dummy = number(0);
        setup.attacks = number(1);
        setup.partner = number(2);
        setup.everyMove = number(3);
        const char* why = "";
        SAY("practice %s", portDojoStart(&setup, &why) != 0 ? "begins" : why);
        for (int i = 0; i < portDojoDummyCount(); i++) {
            SAY("practice opponent %d %s", i, portDojoDummyName(i));
        }
    } else if (command == "practised") {  // the dojo's results, begun anew after they were said when asked to
        for (int i = 0; i < PORT_DOJO_TYPES; i++) {
            PortDojoStats stats = {};
            portDojoGetStats(i, 0, &stats);
            SAY("practised %s %d/%d", portDojoTypeName(i), stats.hits, stats.attempts);
        }
        if (number(0) != 0) {
            portDojoResetStats();
        }
    } else if (command == "battles") {  // the battles of a place ("hei") and who fights in them
        for (const fights::Group& group : fights::GetGroups(text(0))) {
            std::string kinds;
            for (const std::string& kind : group.kinds) {
                kinds += " " + kind;
            }
            SAY("battles %s %d%s", group.name.c_str(), group.isOrdinary, kinds.c_str());
        }
    } else if (command == "battle_log") {  // the lines of the battle log
        static char lines[100][160];
        int kinds[100] = {};
        const int count = portBattleLogLines(lines, kinds, 100, 150);
        for (int i = 0; i < count; i++) {
            SAY("battle_log %d %s", kinds[i], lines[i]);
        }
    } else if (command == "mush") {  // Prince Mush's match
        SAY("mush %s", portExhibitionMushStart() != 0 ? "begins" : "refused");
    } else if (command == "record") {  // a number that a mode keeps
        kit::SetRecord(text(0), number(1));
        SAY("record %s %d", text(0).c_str(), number(1));
    } else if (command == "pit") {  // the Pit of 1000 on this floor, as a run that was kept there, with this seed
        const char* why = "";
        runs::KeepRun("pit_1000", number(0), number(1));
        LookForKeptPit();
        SAY("pit %s", portPit1000Continue(&why) != 0 ? "begins" : why);
    } else if (command == "team") {  // an exhibition match against this team, by its rank
        const char* why = "";
        SAY("team %s", portExhibitionStart(number(0), &why) != 0 ? "begins" : why);
    } else if (command == "rush") {  // the boss rush from this boss on: how strong the remix is (0: none) and the twists
        const char* why = "";
        portModeRushStartSet(number(0));
        portModeV2Set(PORT_KIT_OWN, PORT_REST_HALF, number(2));
        SAY("rush %s", (number(1) > 0 ? portModeStartRemix(number(1), PORT_LOADOUT_LATE, &why) : portModeStart(PORT_MODE_BOSS_RUSH, PORT_LOADOUT_LATE, &why)) != 0 ? "begins" : why);
    } else if (command == "word") {  // what the game's own text under these labels is
        for (const std::string& label : w) {
            const wld::fld::item::ItemData* const item = label.compare(0, 5, "ITEM_") == 0 ? wld::fld::item::GetData(label.c_str()) : nullptr;
            const char* const name = item != nullptr && item->labelName != nullptr ? item->labelName : label.c_str();
            const u16* const text = msg::g_Manager != nullptr ? msg::g_Manager->getText(name) : nullptr;
            SAY("word %s = %s", label.c_str(), text != nullptr ? tools::ToUtf8(std::u16string(msg::AsChar16(text))).c_str() : "-");
        }
    } else if (command == "fuse") {
        portPauseOpenPage(&gPortBadgeBuilder, 0);
    } else if (command == "versus") {
        const char* why = "begins";
        if (text(0) == "ladder" || text(0) == "fight") {  // as from the page, so also for a whole room
            text(0) == "ladder" ? portVersusLadderStart(&why) : portVersusStart(&why);
            SAY("versus %s: %s", text(0).c_str(), why);
        } else {
            std::string lines;
            for (const std::string& line : w) {
                lines += line + "\n";
            }
            portVersusSetupForSession(lines.c_str(), static_cast<unsigned>(lines.size()), 0);
            SAY("versus %s", rest.c_str());
        }
    } else if (command == "lobby") {
        const char* why = "";
        const std::string step = text(0);
        if (step == "open" || step == "friends") {
            portRaidLobbyOpen(step == "open", &why);
        } else if (step == "quick") {
            portRaidLobbyQuick(0, &why);
        } else if (step == "join") {
            portRaidLobbyJoin(text(1).c_str(), 0, &why);
        } else if (step == "now") {
            portRaidLobbyStartNow();
        } else if (step == "leave") {
            portRaidLobbyLeave();
        }
        const PortRaidLobby* const lobby = portRaidLobby();
        SAY("lobby state=%d host=%d players=%d left=%d code=%s %s%s", lobby->state, lobby->host, lobby->players, lobby->secondsLeft, lobby->code,
            why != nullptr ? why : "", portRaidLobbyNote());
    } else if (command == "master") {
        const char* why = "begins";
        online::SetNextMaster(number(0));
        portModeStart(PORT_MODE_BOSS_RUSH, PORT_LOADOUT_LATE, &why);
        SAY("master %s", why != nullptr ? why : "begins");
    } else if (command == "leave_mode") {
        features::LeaveMode();
    } else if (command == "party") {  // a game of the room's party page by its row; alone: the page
        if (text(0).empty()) {
            pce::online::OpenPartyPage();
        } else {
            const char* const why = pce::online::StartPartyGame(number(0));
            SAY("party %d %s", number(0), why != nullptr ? why : "begins");
        }
    } else if (command == "tower") {
        const char* why = "";
        SAY("tower %s", portTowerSkip(&why) != 0 ? "skips the floor" : why);
    } else if (command == "stats") {
        ShowStats();
    } else if (command == "places") {
        for (const std::string& word : w) {
            ShowPlace(word);
        }
    } else if (command == "scene") {  // one of the screening room's
        SAY("scene %s %s", text(0).c_str(), pce_ShowScene(text(0)) ? "asked for" : "FAILED");
    } else if (command == "people") {  // who is on the map
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            SAY("person %s x=%.1f y=%.1f z=%.1f shown=%d", chr.m_Name, chr.m_Position.get_x(), chr.m_Position.get_y(), chr.m_Position.get_z(),
                chr.isVisible());
        }
    } else if (command == "visit") {  // a special place, by its number
        special_places::Visit(number(0));
    } else if (command == "put") {  // Mario to a place of this room: put X Y Z
        if (wld::fld::player::Player* player = features::GetPlayer()) {
            // As chr::SetPos of the scripts: with only the place itself, he would be put back.
            const math::Vec3 at(strtof(text(0).c_str(), nullptr), strtof(text(1).c_str(), nullptr), strtof(text(2).c_str(), nullptr));
            player->m_Position = player->m_SetPos = player->m_SetPosPrev = at;
            player->markPositionChanged();
            if (player->m_GroundInfo != nullptr) {
                player->m_GroundInfo->isResolved = false;
            }
            player->m_GroundHitIndex = -1;
            if (wld::chr::HitObj* const hit = player->m_HitObj) {
                hit->isResolved = false;
                hit->pos = hit->prevPos = at;
            }
        }
    } else if (command == "things") {  // the map's objects and items
        auto* const map = wld::fld::g_Manager->m_GmapManager->getGmap();
        if (::gfx::models::DefaultObj* const model = map != nullptr ? map->m_ModelLoads.m_Model->getCurrentObj() : nullptr) {
            const int parts = static_cast<::nn::g3d::ModelObj*>(model->getG3dModel())->GetShapeCount();
            int hidden = 0;
            for (int i = 0; i < parts; i++) {
                hidden += model->m_Shapes[i]->m_Visible ? 0 : 1;
            }
            SAY("thing map x=0 shown=%d out=%d house= anime=parts%d hidden=%d", map->isVisible(), map->isHouseOut(), parts, hidden);
        }
        for (wld::chr::Chr& chr : wld::fld::g_Manager->m_MobjManager->m_ChrList) {
            auto& mobj = static_cast<wld::fld::mobj::Mobj&>(chr);
            std::string animes, hidden;  // (parts of the model that are not shown, by their numbers)
            for (const auto& name : mobj.m_ModelLoads.m_AnimeNames) {
                animes += name.c_str() + std::string("+");
            }
            if (::gfx::models::DefaultObj* const model = mobj.m_ModelLoads.m_Model->getCurrentObj()) {
                auto* const parts = static_cast<::nn::g3d::ModelObj*>(model->getG3dModel());
                for (int i = 0; i < parts->GetSkeleton()->GetBoneCount(); i++) {
                    hidden += parts->IsBoneVisible(i) ? "" : std::to_string(i) + ",";
                }
            }
            SAY("thing %s x=%.1f y=%.1f z=%.1f kind=%s gives=%s shown=%d out=%d house=%s anime=%s hidden=%s", mobj.m_Name, mobj.m_Position.get_x(), mobj.m_Position.get_y(), mobj.m_Position.get_z(),
                mobj.getId(), mobj.m_Dispos != nullptr && mobj.m_Dispos->itemSets[0].id != nullptr ? mobj.m_Dispos->itemSets[0].id :
                mobj.m_Data != nullptr && mobj.m_Data->itemSets[0].id != nullptr ? mobj.m_Data->itemSets[0].id : "-", mobj.isVisible(), mobj.isHouseOut(), mobj.m_HouseId.c_str(), animes.c_str(), hidden.c_str());
        }
        for (const wld::chr::Chr& chr : wld::fld::item::g_Manager->m_ChrList) {
            SAY("item %s x=%.1f y=%.1f z=%.1f", chr.m_Name, chr.m_Position.get_x(), chr.m_Position.get_y(), chr.m_Position.get_z());
        }
    } else if (command == "page") {
        ShowPage();
    } else if (command == "row") {
        if (ui::hud::Selector* selector = GetSelector()) {
            selector->m_CursorRow = number(0);
            selector->m_Cursor = number(0);
        }
    } else if (command == "battle") {
        SAY("battle %s %s", text(0).c_str(), pce_StartBattle(text(0).c_str(), text(1) == "final") ? "begins" : "FAILED");
    } else if (command == "player") {
        pce_SetBattlePlayer(number(0), number(1) != 0, number(2));
    } else if (command == "wear" && isdigit(static_cast<unsigned char>(text(0)[0]))) {
        linked::Wear(number(0), number(1));
        if (pouch::g_PouchData != nullptr && !text(2).empty()) {
            pouch::g_PouchData->followingParty = number(0);
        }
    } else if (command == "wish") {
        pce_SetBattleWish(text(0).c_str());
    } else if (command == "messages") {
        s_ReadsMessages = number(0) != 0;
    } else if (command == "pouch") {
        if (!SetPouch(text(0), number(1))) {
            SAY("pouch FAILED: %s", text(0).c_str());
        }
    } else if (command == "bag") {  // the items and the badges that are worn
        std::string items, badges;
        for (const std::string& item : pouch::g_PouchData->haveItems) {
            items += item.empty() || item == pouch::ITEM_NULL ? "" : " " + item;
        }
        for (const std::string& badge : pouch::g_PouchData->equipBadges) {
            badges += badge.empty() || badge == pouch::ITEM_NULL ? "" : " " + badge;
        }
        SAY("bag items%s | badges%s", items.c_str(), badges.c_str());
    } else if (command == "gsw") {  // one of the story's numbers; without a second word it is only said
        if (!text(1).empty()) {
            pouch::g_Switch->setGsw(text(0).c_str(), number(1));
        }
        SAY("gsw %s %d", text(0).c_str(), pouch::g_Switch->getGsw(text(0).c_str()));
    } else if (command == "event") {  // where the story is, by the name
        const bool isKnown = pce_HasGswEvent(text(0).c_str());
        if (isKnown) {
            pouch::GswEvent().set_v_direct(text(0).c_str());
        }
        SAY("event %s %s", text(0).c_str(), isKnown ? "set" : "FAILED: the story has none of that name");
    } else if (command == "flag") {
        pouch::g_Switch->setGswf(text(0).c_str(), number(1) != 0);
    } else if (command == "item") {
        SAY("item %s %s", text(0).c_str(),
            wld::fld::item::GetData(text(0).c_str()) != nullptr && pouch::g_PouchData->getItem(text(0).c_str()) ? "given" : "FAILED");
    } else if (command == "drop") {
        SAY("drop %s %s", text(0).c_str(), pouch::g_PouchData->removeItem(text(0).c_str()) ? "done" : "FAILED");
    } else if (command == "wear") {
        const bool isWorn = pouch::g_PouchData->equipBadge(text(0).c_str());
        pouch::g_PouchData->reviseMarioParam();
        SAY("wear %s %s", text(0).c_str(), isWorn ? "done" : "FAILED");
    } else if (command == "warp") {
        SAY("warp %s %s", rest.c_str(), tools::Warp(text(0), text(1), nullptr) ? "begins" : "FAILED");
    } else if (command == "to_title") {  // as "Back to file select" does
        shared::GoToTitle();
    } else if (command == "script") {
        const as::ScriptHandle script = features::LoadScript(text(0));
        if (script.get() != nullptr) {
            as::g_Manager->createNamedContext("check", script, ("void " + text(1) + "()").c_str(), 0, 0, as::CONTEXT_MAIN_THREAD);
        }
    } else if (command == "styles") {  // the styles of message windows, or the one that a text has
        const u32 style = w.empty() ? 0 : msg::g_Manager->getStyleIndex(text(0).c_str());
        const auto* const styles = static_cast<const msg::UIStyleData*>(g_Wld->m_UiData.getAs<wld::res::ResElf>()->getSymbol("wld::fld::data::s_UIStyleData"));
        for (u32 i = style; styles[i].name != nullptr && (w.empty() || i == style); i++) {
            SAY("style %u %s size=%g width=%g", i, styles[i].name, static_cast<double>(styles[i].fontSize), static_cast<double>(styles[i].widthRate));
        }
    } else if (command == "checksave") {
        // The save on the disk is read as the game will, and compared with what is played, value by value.
        const int slot = shared::GetSlot();
        const std::string path = std::string("data/data00_") + std::to_string(slot) + ".bin";
        std::ifstream stream(GetSaveFile(path), std::ios::binary);
        const std::vector<u8> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        pcc::json::Json onDisk, played;
        std::string why;
        const bool isRead = pcc::json::Parse(save::DecodeFile(bytes), &onDisk, &why) && pcc::json::Parse(tools::KeepFile(), &played, &why);
        int same = 0;
        std::string others;
        if (isRead) {
            for (const auto& member : played.fields) {
                const pcc::json::Json* const its = onDisk.Get(member.first.c_str());
                const bool isSame = its != nullptr && pcc::json::Dump(*its) == pcc::json::Dump(member.second);
                same += isSame;
                others += isSame ? "" : " " + member.first;
            }
        }
        SAY("checksave file %d %s: %d groups alike, others:%s", slot + 1, isRead ? "is whole" : "FAILED", same, others.c_str());
    } else if (command == "file") {
        std::ofstream(GetSaveFile(text(0)), std::ios::binary) << tools::KeepFile();
        SAY("file %s", text(0).c_str());
    } else if (command == "key") {
        const int key = number(0), delay = number(2);
        const bool isDown = number(1) != 0;
        if (delay > 0) {  // after so many milliseconds, also while the game stands still
            std::thread([=] {
                std::this_thread::sleep_for(std::chrono::milliseconds(delay));
                testing::HoldKey(key, isDown);
            }).detach();
        } else {
            testing::HoldKey(key, isDown);
        }
    } else if (command == "keep") {  // a setting of Paper Cut's: keep KEY VALUE, or keep KEY
        int* setting = portSettingsFieldValue(text(0).c_str());  // (the oldest ones are fields of one struct)
        setting = setting != nullptr ? setting : portSettingsFind(text(0).c_str());
        if (setting != nullptr && !text(1).empty()) {
            *setting = number(1);
            portSettingsSaveIfChanged();
        }
        SAY("keep %s = %s", text(0).c_str(), setting != nullptr ? std::to_string(*setting).c_str() : "FAILED, no such setting");
    } else if (command == "hands") {
        s_IsHandsOff = text(0) == "off";
    } else if (command == "pad" && text(0) == "off") {
        testing::DropPad();
    } else if (command == "pad") {
        testing::HoldPad(static_cast<uint32_t>(number(0)), number(1), number(2), number(3), number(4));
        if (number(0) != 0 || number(1) != 0 || number(2) != 0) { input::SetOtherInputUsed(); }
        paper_cut::PressTestPad(static_cast<uint32_t>(number(0)));
        input::SetRawSticks({number(1), number(2), number(3), number(4)});  // (as they are measured by the stick calibration)
    } else if (command == "fault") {  // fault disk 1: the disk is full; fault memory 1: none for pictures; 0: as before
        if (text(0) == "disk") {
            pce::files::SetTestDiskFull(number(1) != 0);
        } else {
            pce::gfx::SetTestNoMemory(number(1) != 0);
        }
        SAY("fault %s %d", text(0).c_str(), number(1));
    } else if (command == "plug") {
        SAY("plug %s", paper_cut::AttachTestPad() ? "done" : "FAILED");
    } else if (command == "later") {
        std::thread([wait = number(0), buttons = static_cast<uint32_t>(number(1))] {
            std::this_thread::sleep_for(std::chrono::milliseconds(wait));
            testing::HoldPad(buttons, 0, 0, 0, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            testing::HoldPad(0, 0, 0, 0, 0);
        }).detach();
    } else if (command == "extra") {
        const bool isHeld = paper_cut::HoldExtraPad(static_cast<uint16_t>(number(0)), static_cast<uint16_t>(number(1)), static_cast<uint32_t>(number(2)), number(3), number(4));
        const input::PlayerState main = input::GetMainPadState();
        SAY("extra %s; player 1's controller %d holds %x, stick %d %d; places %d %d", isHeld ? "held" : "FAILED", input::GetMainPad(), main.buttons, main.leftX, main.leftY,
            input::GetExtraPlace(0), input::GetExtraPlace(1));
    } else if (command == "pads") {
        input::PlayerState state = {};
        state.connected = text(1) != "off";
        state.buttons = static_cast<uint32_t>(number(1));
        state.leftX = number(2);
        state.leftY = number(3);
        state.rightX = number(4);
        state.rightY = number(5);
        const int pad = input::REAL_PAD_COUNT + number(0) - 2;
        if (pad >= input::REAL_PAD_COUNT && pad < input::PAD_COUNT) {
            input::SetPad(pad, state);
        }
    } else if (command == "settings") {
        if (rest.empty()) {
            portSettingsToggle();
        } else {
            portSettingsOpenAt(rest.c_str());
        }
    } else if (command == "form") {  // the rows of a form of the pause menu's Settings tab, and what choosing one of them does
        std::string section = text(0);
        std::replace(section.begin(), section.end(), '_', ' ');
        for (int i = 0; i < gPortPauseFormCount; i++) {
            const PortPauseForm* const form = gPortPauseForms[i];
            if (form->section == nullptr || section != form->section) {
                continue;
            }
            if (w.size() > 1) {
                const char* const answer = form->act(number(1), number(2));
                SAY("form %s: chose %d: %s", section.c_str(), number(1), answer != nullptr ? answer : "-");
            }
            std::vector<PortPauseRow> rows(64);
            const int count = form->rows(rows.data(), static_cast<int>(rows.size()));
            for (int row = 0; row < count; row++) {
                const PortPauseRow& one = rows[row];
                SAY("form row %d: %s = %s%s%s", one.id, one.label != nullptr ? one.label : one.text, one.valueTr != nullptr ? one.valueTr : one.value,
                    (one.flags & PORT_PAUSE_ROW_DIM) != 0 ? " (dim)" : "", (one.flags & PORT_PAUSE_ROW_CONFIRM) != 0 ? " (twice)" : "");
            }
        }
    } else if (command == "leave_room") {  // as the page's button does
        portStateSyncLeave();
    } else if (command == "seat") {
        pce::online::AskCharacter(number(0));
    } else if (command == "call") {
        const char* why = "";
        const bool isSent = pce::online::SendCall(static_cast<pce::online::CallKind>(number(0)), number(1), &why);
        SAY("call: %s", isSent ? "sent" : why);
    } else if (command == "store") {  // store ITEM 1|0: into the item storage or out of it; without an item: what is in it
        std::string items;
        bool isDone = text(0).empty();
        for (auto& kept : pouch::g_PouchData->keepItems) {
            const bool isEmpty = kept.empty() || kept == pouch::ITEM_NULL;
            if (!isDone && (number(1) != 0 ? isEmpty : kept == text(0).c_str())) {
                kept = number(1) != 0 ? text(0).c_str() : pouch::ITEM_NULL;
                isDone = true;
            }
            items += kept.empty() || kept == pouch::ITEM_NULL ? "" : " " + std::string(kept.c_str());
        }
        SAY("store%s%s", isDone ? "" : " FAILED", items.c_str());
    } else if (command == "state") {  // state 0|1 [SLOT]: a quick slot is written or loaded, as by its key
        portQuickStateNow(number(1), number(0));
    } else if (command == "send") {  // the saves to another device; again: the address
        const std::string address = send_saves::GetAddress();
        if (address.empty()) {
            send_saves::StartSending();
        }
        SAY("send %s", address.empty() ? "asked for" : address.c_str());
    } else if (command == "receive") {  // receive ADDRESS
        send_saves::Fetch(rest);
    } else if (command == "saves") {  // a button of the Saves page, by its text's label
        SAY("saves %s %s", text(0).c_str(), paper_cut::PressSavesButton(text(0)) ? "asked for" : "FAILED");
    } else if (command == "warpfile") {  // a save warp
        portWarpRequestSave(rest.c_str());
    } else if (command == "garble") {
        pce::online::SetGarble(number(0));
    } else if (command == "watch") {
        SAY("watch: %s", pce::online::CanWatchBattle(number(0)) ? "can be seen" : "nothing to see");
        pce::online::WatchBattle(number(0));
    } else if (command == "letter") {  // to the friend with this place in the list
        OpenLetterPaper(number(0));
    } else if (command == "search") {
        portSettingsShowSearch(rest.c_str());
    } else if (command == "read") {
        const tools::Pad pad = tools::ReadPlayersPad();
        SAY("read hold=%x game=%x lx=%.2f ly=%.2f rx=%.2f ry=%.2f", pad.hold, hid::g_Manager != nullptr ? static_cast<u32>(hid::g_Manager->m_PadHold) : 0, static_cast<double>(pad.sticks[0]), static_cast<double>(pad.sticks[1]),
            static_cast<double>(pad.sticks[2]), static_cast<double>(pad.sticks[3]));
    } else if (command == "shake") {
        float low, high;
        testing::TakeShake(&low, &high);
        SAY("shake low=%.2f high=%.2f", static_cast<double>(low), static_cast<double>(high));
    } else if (command == "motion") {
        const wld::fld::player::Player* player = features::GetPlayer();
        wld::base::Model* model = player != nullptr ? player->m_ModelLoads.m_Model.get() : nullptr;
        if (text(0) == "check" && model != nullptr) {
            for (const char* who : {"LUG", "PCH", "KPA"}) {
                play_as_anims::CheckAll(model, who, number(1) != 0);
            }
        } else {
            play_as_anims::SetTestClip(text(0) == "off" ? nullptr : text(0).c_str(), w.size() > 1 ? static_cast<f32>(number(1)) : -1.0f);
        }
    } else if (command == "unit") {
        wld::btl::BattleWork* work = wld::btl::g_BattleWork;
        wld::btl::unit::BTLUNIT* unit = features::IsInGame() && wld::fld::g_Manager->isBattle() ? work->getUnit(number(0)) : nullptr;
        if (unit != nullptr) {
            unit->m_Hp = number(1);
        }
        SAY("unit %d %s", number(0), unit != nullptr ? "set" : "FAILED");
    } else if (command == "works") {
        for (s32 id = 0; features::IsInGame() && wld::fld::g_Manager->isBattle() && id < wld::btl::UNIT_MAX; id++) {
            wld::btl::unit::BTLUNIT* const unit = wld::btl::g_BattleWork->getUnit(id);
            if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER) {
                continue;
            }
            if (w.size() > 2 && number(0) == id) {
                unit->m_UnitWork[number(1)] = wld::btl::unit::UnitWork(static_cast<s32>(number(2)));
            }
            std::string words;
            for (s32 i = 0; i < 16; i++) {
                const wld::btl::unit::UnitWork& word = unit->m_UnitWork[i];
                words += word.m_Type == wld::btl::unit::UNITWORK_INT ? " " + std::to_string(word.m_Value.i) : " t" + std::to_string(word.m_Type);
            }
            SAY("works %d %s hp %d/%d:%s", id, unit->m_Kind.c_str(), unit->m_Hp, unit->m_MaxHp, words.c_str());
        }
    } else if (command == "strike") {  // the next battle opens with this first strike (FIRSTATTACK_*)
        pce_SetFirstStrike(number(0));
    } else if (command == "computer") {
        PortVersusSetup* const setup = portVersusSetup();
        setup->side[1].controller = number(0) > 0 ? PORT_VERSUS_COMPUTER : PORT_VERSUS_LOCAL;
        setup->side[1].skill = number(0) > 0 ? number(0) - 1 : PORT_VERSUS_NORMAL;
    } else if (command == "holds") {
        wld::btl::BattleWork* work = wld::btl::g_BattleWork;
        wld::btl::unit::BTLUNIT* unit = features::IsInGame() && wld::fld::g_Manager->isBattle() ? work->getUnit(number(0)) : nullptr;
        if (unit != nullptr) {
            unit->m_PossessionItem = text(1);
        }
        SAY("holds %s %s", text(1).c_str(), unit != nullptr ? "set" : "FAILED");
    } else if (command == "net") {
        testing::TryNetwork();
    } else if (command == "nap") {
        std::this_thread::sleep_for(std::chrono::milliseconds(number(0)));
    } else if (command == "param") {  // a battle's named number (features/paper_cut/itself_rules.cpp)
        const auto* param = wld::btl::data::g_ParamDataRes.get() != nullptr ? wld::btl::data::GetParamData(text(0).c_str(), 0) : nullptr;
        SAY("param %s = %s", text(0).c_str(), param != nullptr ? std::to_string(param->m_Value).c_str() : "none");
    } else if (command == "rule") {  // the game's tables with the original's rules in them (features/paper_cut/original_check.cpp)
        pce_SayOriginal(text(0), text(1));
    } else if (command == "random") {
        tools::SeedRandom(static_cast<u32>(number(0)));
    } else if (command == "mouse") {
        input::MouseMoved(strtof(text(0).c_str(), nullptr), strtof(text(1).c_str(), nullptr), true);
    } else if (command == "click") {
        input::MouseClicked(static_cast<input::MouseButton>(number(0)));
    } else if (command == "wheel") {
        input::MouseWheel(number(0));
    } else if (command == "push") {
        input::MousePushed(number(0), number(1));
    } else if (command == "touch") {
        input::TouchState touch;
        touch.buttons = static_cast<uint32_t>(number(0));
        touch.leftX = number(1);
        touch.leftY = number(2);
        input::SetTouchState(touch);
    } else if (command == "finger") {
        // on the window: 0 down, 1 moves, 2 up, where, from 0 to 1, and which finger, if there are more than one
        input::TouchFinger finger;
        const int kind = number(0);
        finger.kind = kind == 0 ? input::TouchFinger::Down : kind == 1 ? input::TouchFinger::Move : input::TouchFinger::Up;
        finger.x = strtof(text(1).c_str(), nullptr);
        finger.y = strtof(text(2).c_str(), nullptr);
        finger.id = static_cast<uint64_t>(number(3));
        input::PushTouchFinger(finger);
    } else if (command == "type") {
        std::string typed = rest;
        for (char& c : typed) {
            c = c == '_' ? ' ' : c;
        }
        s_Typed.push_back(typed);
    } else if (command == "letters") {  // into the page's text field that has the cursor
        input::TypeText(rest.c_str());
    } else if (command == "clip") {
        if (std::string* clipboard = testing::GetClipboard()) {
            *clipboard = w.empty() ? *clipboard : rest;
            SAY("clip %s", clipboard->c_str());
        }
    } else if (command == "choose") {
        testing::ChooseInDialog(rest);
    } else if (command == "sound") {
        static const bool s_IsListening = (tools::AddSoundListener(Listen), true);
        static_cast<void>(s_IsListening);
        ShowSound();
    } else if (command == "layout") {
        SAY("layout faults=%d", portSettingsLayoutCheck());
    } else if (command == "hear") {
        // hear FILE: from now on everything that is heard, as 16-bit samples, left and right in turn; hear: no more of it.
        static const bool s_IsRecording = (tools::AddSoundListener(Record), true);
        static_cast<void>(s_IsRecording);
        std::lock_guard<std::mutex> lock(s_RecordMutex);
        if (s_Record != nullptr) {
            fclose(s_Record);
        }
        s_Record = w.empty() ? nullptr : fopen(rest.c_str(), "wb");
    } else if (command == "window") {
        pce::gfx::SetTestWindow(number(0), number(1));
    } else if (command == "layers") {
        ShowLayers(text(0));
    } else if (command == "kit") {
        const auto words = [&](size_t from) {
            std::string all;
            for (size_t i = from; i < w.size(); i++) {
                all += (all.empty() ? "" : " ") + w[i];
            }
            return paper_cut::ToGameText(all.c_str());
        };
        if (text(0) == "list") {
            OpenTestList(number(1));
        } else if (text(0) == "notice") {
            game_ui::Notice(words(1));
        } else if (text(0) == "plate") {
            s_Kit = {number(1), -1, words(4), static_cast<f32>(number(2)), static_cast<f32>(number(3))};
        } else if (text(0) == "panel") {
            s_Kit = {-1, number(1), u"", 0.0f, 0.0f, static_cast<f32>(number(2)), static_cast<f32>(number(3))};
        } else {
            s_Kit = KitTest();
        }
    } else if (command == "picture") {
        SAY("picture %s %s", text(0).c_str(), pce::gfx::SaveScreenshot(GetSaveFile(text(0) + ".png")) ? "taken" : "FAILED");
    } else {
        return false;
    }
    fflush(stderr);
    return true;
}

// Paper Cut's rows for replays and ghost races. Both work another way in this game: features/replays records what the player
// presses and lets the game play it again, and features/ghost_races races a figure along a way that Mario has gone. So the
// sections and the menu's forms are this game's; their names, their places and their switches are Paper Cut's. The files of
// the GameCube game's replays hold its own disc's play, and can't be played, raced or sent from here.
#include <imgui.h>

#include <filesystem>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/ready.h"
#include "port/companion_menu.h"
#include "port/labs.h"
#include "port/pause_forms.h"
#include "port/playmodes.h"
#include "port/build_id.h"
#include "port/replay.h"
#include "port/replay_compat.h"
#include "port/settings.h"
#include "port/tr.h"
#include "replays/replays.h"
#include "runs_start.h"
#include "settings_ui.h"
#include "shared/desktop.h"

namespace {

using namespace pce;

const char RACES[] = "ghost_races";
const char* const AFTER_MENU = "The list opens once the menu is closed.";

std::string s_ReplaySaid, s_RaceSaid;

const char* GetReplayRefusal(int inGame) {
    return inGame == 0 ? runs::NO_FIELD : portReplayActive() != 0 || portReplayRecording() != 0 ? "Not during a replay." : nullptr;
}

void DrawReplays(int inGame) {
    ImGui::TextWrapped("%s", portTr("Record a run's input to a small file, and play it back exactly."));
    const char* const why = GetReplayRefusal(inGame);
    ImGui::BeginDisabled(why != nullptr);
    if (ImGui::Button(portTrLabel("Record a replay##replay_record"))) {
        features::PressButton("replays.record");
        s_ReplaySaid = portTr("It begins once this page is closed. Hold L and press + to stop and save it.");
    }
    ImGui::SameLine();
    if (ImGui::Button(portTrLabel("Your replays##replay_play"))) {
        features::PressButton("replays.list");
        s_ReplaySaid = portTr("The list opens once this page is closed.");
    }
    ImGui::EndDisabled();
    if (why != nullptr || !s_ReplaySaid.empty()) {
        portui::hint(why != nullptr ? portTr(why) : s_ReplaySaid.c_str());
    }

    // The files are read when the list is opened, and by its button.
    static std::vector<std::string> s_Files;
    static size_t s_Picked = 0;
    static bool s_HasFigure = false, s_IsListed = false;
    const auto pick = [](size_t i) {
        s_Picked = i;
        s_HasFigure = i < s_Files.size() && replays::HasFigure(s_Files[i]);
    };
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.5f));
    ImGui::TextUnformatted(portTr("Your replays"));
    if (!s_IsListed || ImGui::Button(portTrLabel("Refresh##replays"))) {
        s_IsListed = true;
        s_Files = replays::GetFiles();
        pick(0);
    }
    if (shared::CanChooseFolder()) {
        ImGui::SameLine();
        if (ImGui::Button(portTrLabel("Open the replays folder##replays"))) {
            shared::ShowFolder(replays::GetFolder());
        }
    }
    if (s_Files.empty()) {
        portui::hint(portTr("None yet: they're kept in the replays folder of the user folder."));
        return;
    }
    if (ImGui::BeginListBox("##replays", ImVec2(-FLT_MIN, ImGui::GetTextLineHeightWithSpacing() * 6.0f))) {
        for (size_t i = 0; i < s_Files.size(); i++) {
            const std::string name = std::filesystem::u8path(s_Files[i]).stem().u8string() + "##replay" + std::to_string(i);
            if (ImGui::Selectable(name.c_str(), s_Picked == i)) {
                pick(i);
            }
        }
        ImGui::EndListBox();
    }
    const auto start = [](bool isAsked) {
        s_ReplaySaid = isAsked ? "" : portTr("The replay can't be played here.");
    };
    ImGui::BeginDisabled(why != nullptr);
    if (ImGui::Button(portTrLabel("Play##replay_play_picked"))) {
        start(replays::AskPlay(s_Files[s_Picked], false, nullptr, nullptr));
    }
    if (s_HasFigure) {
        ImGui::SameLine();
        if (ImGui::Button(portTrLabel("Race its ghost##replay_race"))) {
            start(replays::AskRace(s_Files[s_Picked]));
        }
    }
    ImGui::EndDisabled();
}

int GetReplayRows(PortPauseRow* out, int max) {
    const unsigned flags = GetReplayRefusal(1) != nullptr ? PORT_PAUSE_ROW_DIM : 0;
    if (max < 2) {
        return 0;
    }
    out[0] = portPauseRow("Record a replay", "It begins once the menu is closed. Hold L and press + to stop and save it.", nullptr, 0, flags);
    out[1] = portPauseRow("Your replays", "Play one again, make a video of it, or delete it.", nullptr, 1, flags);
    return 2;
}
const char* PressReplayRow(int id, int dir) {
    if (dir != 0) {
        return nullptr;
    }
    if (gPortCompanionMenu != 0) {
        return "Not on the second screen: use the game's Start menu.";
    }
    if (const char* const why = GetReplayRefusal(1)) {
        return why;
    }
    features::PressButton(id == 0 ? "replays.record" : "replays.list");
    return id == 0 ? "It begins once the menu is closed." : AFTER_MENU;
}
const PortPauseForm s_ReplayForm = {"Practice", "Replays", GetReplayRows, PressReplayRow, PORT_PAUSE_FORM_OWN};

const char* StartRaces() {
    const char* const why = runs::GetStartRefusal(RACES);
    if (why == nullptr) {
        runs::AskStart(RACES);
    }
    return why;
}

void DrawRaces(int inGame) {
    if (portGhostRacing() != 0) {
        ImGui::TextDisabled("%s", portTr("A race is on: hold L and R to stop it."));
        return;
    }
    ImGui::TextWrapped("%s", portTr("Record a way of your own, then race it: its Mario runs beside you in the same rooms. Each room is "
                                    "a split: how far ahead or behind the ghost you are there. A faster run takes the ghost's place."));
    ImGui::BeginDisabled(inGame == 0);
    if (ImGui::Button(portTrLabel("Choose a race##ghost_races_go"))) {
        const char* const why = StartRaces();
        s_RaceSaid = portTr(why != nullptr ? why : "The list opens once this page is closed.");
    }
    ImGui::EndDisabled();
    if (inGame == 0 || !s_RaceSaid.empty()) {
        portui::hint(inGame == 0 ? portTr(runs::NO_FIELD) : s_RaceSaid.c_str());
    }
}

int GetRaceRows(PortPauseRow* out, int max) {
    if (max < 1) {
        return 0;
    }
    out[0] = portPauseRow("Choose a race", "Record a way of your own, or race the ghost of one.", nullptr, 0,
                          portGhostRacing() != 0 ? PORT_PAUSE_ROW_DIM : PORT_PAUSE_ROW_CONFIRM);
    return 1;
}
const char* PressRaceRow(int id, int dir) {
    if (dir != 0 || id != 0) {
        return nullptr;
    }
    if (gPortCompanionMenu != 0) {
        return portPauseSecondScreenAct(id, dir);
    }
    const char* const why = StartRaces();
    return why != nullptr ? why : AFTER_MENU;
}
const PortPauseForm s_RaceForm = {"Modes", "Ghost races", GetRaceRows, PressRaceRow};

[[maybe_unused]] const bool s_IsAdded = [] {
    if (features::IsReady("replays")) {
        portSettingsAddSection("Practice", "Replays", "Record what you press, and let the game play it again.", 0, DrawReplays,
                               "replay replays record recording playback input movie video demo delete");
        portPauseAddForm(&s_ReplayForm);
    }
    if (features::IsReady(RACES)) {
        portSettingsAddSection("Modes", "Ghost races", nullptr, 0, DrawRaces, "ghost race races split ahead behind best speedrun");
        portPauseAddForm(&s_RaceForm);
    }
    return true;
}();

}  // namespace

// What the leaderboards ask about a replay's file (settings/features/boards.cpp).
namespace port_replay {

bool boardRun(const std::string& path, int& board, unsigned& frames, bool& done, std::string& name, std::string& date, std::string& game,
              std::string& version);
bool forUpload(const std::string& path, std::string& bytes, bool withGhost);
bool hasGhost(const std::string& path);
bool samePlay(const std::string& path);

namespace {
// A run of the GameCube game has no start of this one's kind.
bool Read(const std::string& path, port_replay_file::Replay* replay) { return replays::ReadFile(path, replay) && !replay->host.empty(); }
}  // namespace

bool boardRun(const std::string& path, int& board, unsigned& frames, bool& done, std::string& name, std::string& date, std::string& game,
              std::string& version) {
    port_replay_file::Replay replay;
    if (!Read(path, &replay) || replay.board < 0) {
        return false;
    }
    board = replay.board;
    frames = replay.boardFrames;
    done = replay.boardDone != 0;
    name = replay.name;
    date = replay.date;
    game = replay.game;
    version = replay.version;
    return true;
}

bool forUpload(const std::string& path, std::string& bytes, bool withGhost) {
    port_replay_file::Replay replay;
    if (!Read(path, &replay) || replay.board < 0) {
        return false;
    }
    if (!withGhost) {
        replay.ghost.clear();
    }
    bytes = port_replay_file::encode(replay);
    return true;
}

bool hasGhost(const std::string& path) { return replays::HasFigure(path); }

bool samePlay(const std::string& path) {
    port_replay_file::Replay replay;
    return Read(path, &replay) && replay.version == portBuildVersion() &&
           portReplayCompat(replay.format, replay.logic, replay.version.c_str(), portBuildVersion()) == PORT_REPLAY_SAME;
}

}  // namespace port_replay

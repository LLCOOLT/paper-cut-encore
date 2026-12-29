#include "world_entrances/host_talk.h"

#include <stdio.h>
#include <string.h>

#include <utility>

#include "adventure_book/book.h"
#include "day_night/day_night.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "paper_cut/settings_tab.h"
#include "port/battlex.h"
#include "port/glitz_career.h"
#include "port/labs.h"
#include "port/modes.h"
#include "port/modes_hub.h"
#include "port/party.h"
#include "port/pit1000.h"
#include "port/playmodes.h"
#include "port/postgame.h"
#include "port/postgame_extra.h"
#include "port/raid.h"
#include "port/remix2.h"
#include "port/rogue.h"
#include "port/screening.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/versus.h"
#include "port/wrapped.h"
#include "travel/travel.h"

namespace pce {
namespace host_talk {
namespace {

using features::Page;

std::u16string Say(const char* english) { return features::ToWide(portTr(english)); }

/** The one who speaks now, for the pages that follow. */
std::string s_Speaker, s_Host;

const char* GetName(const std::string& id) {
    if (id == "progress") {
        return "Progress";
    }
    if (id == "remixed_rush") {
        return "Remixed rush";
    }
    for (int i = 0; i < portModeCount(); i++) {
        const PortModeInfo* const mode = portModeAt(i);
        if (mode != nullptr && id == mode->id) {
            return mode->label;
        }
    }
    return nullptr;
}

/** Whether it is a mode with a switch of its own, which "Hide..." turns off. */
bool IsMode(const std::string& id) { return id != "progress" && id != "remixed_rush"; }

bool IsOn(const Pick& pick) {
    if (GetName(pick.id) == nullptr || (pick.since != nullptr && !modes::HasReached(pick.since))) {
        return false;
    }
    if (pick.id == "progress") {
        return portLabOn("progress_hub") != 0;
    }
    if (pick.id == "remixed_rush") {
        return portLabOn("boss_rush2") != 0 && portModeOn("boss_rush") != 0;
    }
    return portModeOn(pick.id.c_str()) != 0;
}

void Tell(const char* english) {
    Page page;
    page.speaker = s_Speaker;
    page.text = [english] { return Say(english); };
    features::OpenPage(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// What is asked for, once the talk is over
// ---------------------------------------------------------------------------------------------------------------------

/** Begins the mode. False: it can't now, and `why` says why. */
typedef std::function<bool(const char** why)> Start;
Start s_Start;
bool s_IsHeld = false;  // until Mario steps out of the house
std::string s_Map;

const char GO[] = "Right this way! It starts as soon as you step outside.";

void Ask(Start start, bool isAway = true) {
    features::CloseAllPages();
    s_Start = std::move(start);
    s_Map = travel::GetRoom();
    s_IsHeld = isAway && IsIndoors();
    if (s_IsHeld) {
        Tell(GO);
    }
}

features::EachFrame s_Frame([] {
    if (!s_Start) {
        return;
    }
    if (!features::IsInGame() || features::IsModeOn() || travel::GetRoom() != s_Map) {
        s_Start = nullptr;  // (he left the room meanwhile)
        return;
    }
    if (!features::IsFieldFree() || features::IsPageOpen() || (s_IsHeld && IsIndoors())) {
        return;
    }
    const Start start = std::exchange(s_Start, nullptr);
    const char* why = nullptr;
    if (!start(&why) && why != nullptr) {
        Tell(why);
    }
});

/** The mode's own page of the settings. */
void OpenForm(const std::string& id) {
    // What begins from its page takes Mario away as a mode does.
    const bool isAway = id == "dojo" || id == "ghost_races" || id == "time_trials";
    Ask([id](const char**) {
        if (id == "progress") {
            adventure_book::OpenProgress();
            return true;
        }
        const std::string mode = id == "remixed_rush" ? "boss_rush" : id;
        const char* const page = portModeStripPage(mode.c_str());
        pce_OpenPaperCutSettings(page != nullptr ? ("Modes/" + std::string(page)).c_str() : "Modes", GetName(mode));
        return true;
    }, isAway);
}

// ---------------------------------------------------------------------------------------------------------------------
// The question that a mode asks before it begins
// ---------------------------------------------------------------------------------------------------------------------

struct Question {
    const char* line;
    std::vector<const char*> rows;
    std::function<void(int row)> answer;
};

/** The question, its rows, then the way to all of the mode's options. */
void Put(const std::string& id, Question question) {
    Page page;
    page.speaker = s_Speaker;
    page.text = [line = question.line] { return Say(line); };
    page.rows = [id, question] {
        std::vector<Page::Row> rows;
        for (size_t i = 0; i < question.rows.size(); i++) {
            rows.push_back({Say(question.rows[i]), [question, i] { question.answer(static_cast<int>(i)); }});
        }
        rows.push_back({Say("More options..."), [id] { OpenForm(id); }});
        return rows;
    };
    features::OpenPage(page);
}

const std::vector<const char*> LOADOUTS = {"As you are", "Mid-game loadout", "Late game loadout"};

/** The boss rush: the loadout, and in its second form the badge kit, the rest and the twists too. */
void AskRush(int step, int loadout, int kit, int rest) {
    static const struct {
        const char* line;
        std::vector<const char*> rows;
    } STEPS[] = {{"How will you fight?", LOADOUTS},
                 {"Which badge kit?", {"Your badges", "Power", "Guard", "Flower", "Showtime"}},
                 {"Rest between fights?", {"Half", "Full", "None"}},
                 {"Any twists?", {"No twists", "No items", "Double Pain", "Both"}}};
    Put("boss_rush", {STEPS[step].line, STEPS[step].rows, [=](int row) {
                          const int answers[] = {step == 0 ? row : loadout, step == 1 ? row : kit, step == 2 ? row : rest};
                          if (step < 3 && portModeV2On() != 0) {
                              AskRush(step + 1, answers[0], answers[1], answers[2]);
                              return;
                          }
                          Ask([=](const char** why) {
                              if (step == 3) {
                                  portModeV2Set(answers[1], answers[2], row);
                              }
                              return portModeStart(PORT_MODE_BOSS_RUSH, answers[0], why) != 0;
                          });
                      }});
}

void AskChapter(bool isSecondHalf) {
    const std::vector<const char*> first = {"Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapters 5 to 8..."};
    const std::vector<const char*> second = {"Chapter 5", "Chapter 6", "Chapter 7", "Chapter 8", "Chapters 1 to 4..."};
    Put("chapters", {"Which chapter?", isSecondHalf ? second : first, [isSecondHalf](int row) {
                         if (row == 4) {
                             features::ClosePage();
                             AskChapter(!isSecondHalf);
                             return;
                         }
                         const int chapter = row + 1 + (isSecondHalf ? 4 : 0);
                         Ask([chapter](const char** why) { return portChapterStart(chapter, why) != 0; });
                     }});
}

void AskCareer() {
    PortGlitzCareerInfo career;
    memset(&career, 0, sizeof(career));
    const bool isKept = portGlitzCareerInfo(&career) != 0 && career.kept && !career.finished && !career.active;
    Put("career", {isKept ? "Your career: carry on, or start over?" : "Ready?",
                   isKept ? std::vector<const char*>{"Continue my career", "A new career"} : std::vector<const char*>{"A new career"},
                   [isKept](int row) {
                       const int isFresh = isKept ? row : 1;
                       Ask([isFresh](const char** why) { return portGlitzCareerStart(isFresh, why) != 0; });
                   }});
}

/** Remix's preset is no start: it holds for the story from then on. */
void AskRemix() {
    Put("remix", {"How should the story's fights play?", {"Remix", "Master Quest", "As the game"}, [](int row) {
                      const int presets[] = {PORT_RX_REMIX, PORT_RX_MASTER, PORT_RX_OFF};
                      const char* const said[] = {"From now on, the story's fights are remixed.",
                                                  "From now on, the story's fights are Master Quest's.",
                                                  "From now on, the story's fights are as the game made them."};
                      features::CloseAllPages();
                      if (const char* const why = portSettingWhyLocked(portSettingsFind("remix2_fights"))) {
                          Tell(why);
                          return;
                      }
                      portRemix2SetPreset(presets[row]);
                      portSettingsSave();
                      Tell(said[row]);
                  }});
}

/** One row that begins the mode by this function. */
void AskReady(const std::string& id, const char* line, const char* row, int (*start)(const char** why)) {
    Put(id, {line, {row}, [start](int) { Ask([start](const char** why) { return start(why) != 0; }); }});
}

void Choose(const std::string& id) {
    if (id == "boss_rush") {
        AskRush(0, 0, 0, 0);
    } else if (id == "endless_pit") {
        Put(id, {"How will you fight?", LOADOUTS, [](int row) {
                     Ask([row](const char** why) { return portModeStart(PORT_MODE_ENDLESS_PIT, row, why) != 0; });
                 }});
    } else if (id == "remixed_rush") {
        Put(id, {"How hard a remix?", {"Normal", "Hard", "Expert"}, [](int row) {
                     Ask([row](const char** why) {
                         return portModeStartRemix(row + 1, row == 0 ? PORT_LOADOUT_MID : PORT_LOADOUT_LATE, why) != 0;
                     });
                 }});
    } else if (id == "rogue") {
        Put(id, {"Which run will it be?", {"Today's run", "A new run"}, [](int row) {
                     Ask([row](const char** why) { return (row == 0 ? portRogueStartDaily(why) : portRogueStart(why)) != 0; });
                 }});
    } else if (id == "chapters") {
        AskChapter(false);
    } else if (id == "career") {
        AskCareer();
    } else if (id == "remix") {
        AskRemix();
    } else if (id == "raid") {
        AskReady(id, "Ready?", "Play here", portRaidStart);
    } else if (id == "versus") {
        AskReady(id, "Fight now with the last set-up?", "Fight now", portVersusStart);
    } else if (id == "exhibitions" && portExhibitionMedalsOn() != 0 && portExhibitionGauntletOpen() != 0) {
        AskReady(id, "The champions' gauntlet, or a team of your choice?", "Champions' gauntlet", portExhibitionGauntletStart);
    } else if (id == "puzzles") {
        Put(id, {"Today's puzzle, or pick one from the list?", {"Today's puzzle"}, [](int) {
                     Ask([](const char** why) { return portPuzzleStart(portPuzzleDaily(), 1, why) != 0; });
                 }});
    } else if (id == "pit1000") {
        AskReady(id, "Ready?", "Start", portPit1000Start);
    } else if (id == "paper_tower") {
        AskReady(id, "Ready?", "Start", portTowerStart);
    } else if (id == "trophy_room") {
        AskReady(id, "Ready?", "Start", portTrophyRoomVisit);
    } else if (id == "quiz") {
        AskReady(id, "Ready?", "Start", portQuizStart);
    } else if (id == "screening") {
        Ask([](const char** why) { return portScreeningRoomVisit(why) != 0; });
    } else if (id == "curtain_call") {
        Ask([](const char** why) { return portCurtainReplay(why) != 0; });
    } else {
        OpenForm(id);
    }
}

void AskHide(const std::vector<Pick>& picks) {
    Page page;
    page.speaker = s_Speaker;
    page.text = [] { return Say("Hide which mode?"); };
    page.rows = [picks] {
        std::vector<Page::Row> rows;
        for (const Pick& pick : picks) {
            if (IsMode(pick.id)) {
                rows.push_back({Say(GetName(pick.id)), [id = pick.id] {
                                    features::CloseAllPages();
                                    if (portModeShownSet(id.c_str(), 0, s_Host.c_str()) != 0) {
                                        Tell("Hidden. Turn it back on in the Start menu: Modes, then Shown.");
                                    }
                                }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

}  // namespace

std::vector<Pick> GetOn(const Pick* picks, size_t count) {
    std::vector<Pick> on;
    for (size_t i = 0; i < count; i++) {
        if (!picks[i].id.empty() && IsOn(picks[i])) {
            on.push_back(picks[i]);
        }
    }
    return on;
}

void Open(const std::string& speaker, const char* host, std::vector<Pick> picks,
          std::function<const char*(const std::vector<Pick>& picks)> line) {
    s_Speaker = speaker;
    s_Host = host;
    Page page;
    page.speaker = speaker;
    page.text = [picks, line] {
        std::u16string text = Say(line(picks));
        for (const Pick& pick : picks) {
            if (pick.says != nullptr) {
                text += u" " + Say(pick.says);
            }
        }
        return text;
    };
    page.rows = [picks] {
        std::vector<Page::Row> rows;
        bool canHide = false;
        for (const Pick& pick : picks) {
            canHide = canHide || IsMode(pick.id);
            rows.push_back({Say(GetName(pick.id)), [id = pick.id] { Choose(id); }});
        }
        if (canHide) {
            rows.push_back({Say("Hide..."), [picks] { AskHide(picks); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

bool IsIndoors() { return day_night::IsInHouse(); }

}  // namespace host_talk
}  // namespace pce

#pragma once
// What the C++ files of a feature can use: a turn in every frame, the events of the game, the menu's pages, buttons of the
// menu and small files in the save folder. All of it is for the main thread. docs/FEATURES.md has examples.

#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace wld {
namespace fld {
namespace player {
class Player;
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace features {

// `file` tells whose object it is: those of a feature that isn't ready (ready.h) do nothing.

/** A global object of this type has `run` called after every frame, also on the title screen and while the game is paused. */
struct EachFrame {
    explicit EachFrame(void (*run)(), const char* file = __builtin_FILE());
};

/**
 * A global object of this type has `run` called for each pce_RunEvent(name, value), before the scripts. It returns the
 * value as it shall be from then on. `name` has to stay (a text in quotes does).
 */
struct OnEvent {
    OnEvent(const char* name, s32 (*run)(s32 value), const char* file = __builtin_FILE());
};

/** A global object of this type has `run` called when the player chooses the option `key` of the kind "button". */
struct OnButton {
    OnButton(const char* key, void (*run)(), const char* file = __builtin_FILE());
};

/** A file is being played, on the field or in a battle; not the title, and no game over. */
bool IsInGame();
/** Mario on the field, or null. */
wld::fld::player::Player* GetPlayer();
/** Mario stands on the field and can walk: no battle, menu or scene, and nobody comes or goes. */
bool IsFieldFree();

/** The feature text with this label (the label itself if there is none); each "%s" in it becomes the next of `values`. */
std::u16string GetText(const std::string& label, const std::vector<std::u16string>& values = {});

/** One message in the game's window with a list of any length under it. Both functions are asked each time it is shown. */
struct Page {
    struct Row {
        std::u16string text;
        std::function<void()> choose;  // may open another page or close this one
    };
    std::function<std::u16string()> text;
    std::function<std::vector<Row>()> rows;  // "Back" comes by itself, and the B Button takes it
    size_t cursor = 0;
    size_t first = 0;  // the first row shown
    std::string speaker = {};  // the name of the character who says it, "": nobody
};
/** Puts the page on top of the open ones. If none is open, it shows as soon as Mario can walk and no mode is on. */
void OpenPage(const Page& page);
/** Back to the page under it. */
void ClosePage();
void CloseAllPages();
bool IsPageOpen();

/** The lines of a file in the save folder; none if there is no such file. */
std::vector<std::string> ReadLines(const std::string& name);
/** Writes the file whole or not at all. The name should begin with the feature's. */
bool WriteLines(const std::string& name, const std::vector<std::string>& lines);

/** For the framework: gives everybody the turn, or runs what belongs to the event or the button. */
void RunFrame();
s32 RunEventFunctions(const char* name, s32 value);
void PressButton(const std::string& key);

}  // namespace features
}  // namespace pce

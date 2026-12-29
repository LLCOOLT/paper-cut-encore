#pragma once
// What the tools for players share: work in every frame, a line of text over the picture, lists to choose from, typed
// text, files in the save folder and the way to another map. Everything is for the main thread.

#include <functional>
#include <string>
#include <vector>

#include "math/vector.h"
#include "types.h"
#include "ui/layer.h"
#include "ui/ui.h"

namespace wld {
namespace fld {
namespace player {
class Player;
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace tools {

/**
 * A function the main loop calls after each frame, also while the game is paused. Make one as a static object:
 *     tools::Task s_Task(Update);
 */
class Task {
public:
    explicit Task(void (*update)());

    void (*m_Update)();
    Task* m_Next;
};

/**
 * For an option that stands for something to do: true once after the player has switched it on. The option is off again
 * then.
 */
bool TakeAction(const char* key);

/** Whether a file is being played, on the field or in a battle. */
bool IsInGame();
/** Whether Mario stands on the field and can walk. */
bool IsFieldFree();
bool IsInBattle();
/** Whether a map is being loaded or left. */
bool IsLoadingMap();
/** Mario on the field, or null. */
wld::fld::player::Player* GetMario();

/** The text with this label of the features; the label itself when there is none. */
std::u16string GetText(const char* label);
/** `text` with `%1`, `%2`... replaced by the values. */
std::u16string Format(std::u16string text, const std::vector<std::u16string>& values);

enum Corner { CORNER_TOP_LEFT, CORNER_TOP_RIGHT, CORNER_BOTTOM_LEFT, CORNER_BOTTOM_RIGHT };

/** A line of text on a plate in a corner of the picture. */
class ScreenLine {
public:
    /** `row`: lines of the same corner stand over each other, the first at the edge. */
    void show(const std::u16string& text, Corner corner, int row);
    void hide() { m_IsWanted = false; }
    /** Once in each frame. */
    void update();

private:
    std::u16string m_Text, m_Said;
    Corner m_Corner = CORNER_TOP_LEFT;
    int m_Row = 0;
    bool m_IsWanted = false;
};

/** Shows a line at the top of the picture for a few seconds. A newer one takes its place. */
void Notify(const std::u16string& text);
/** Takes the line of Notify away at once. */
void HideNotice();

/** One page of a list. Both functions are asked anew each time the page is shown. */
struct List {
    struct Row {
        std::u16string text;
        std::function<void()> choose;  // may open another list, which comes back to this one, or call CloseLists
    };
    std::function<std::u16string()> text;
    std::function<std::vector<Row>()> rows;
    size_t cursor = 0;
    size_t first = 0;
};
/** Shows the list in the game's message window, as soon as Mario can walk. */
void OpenList(const List& list);
/** Goes back one list; closes all of them. */
void LeaveList();
void CloseLists();

/** Asks the player for text with the keyboard; false when it was cancelled. The game waits meanwhile. */
bool AskText(const std::u16string& title, int maxLength, std::string* text);

/** The place of a file in the save folder. */
std::string GetUserPath(const std::string& name);
/** A text file of the save folder as lines without their ends; false when there is none. */
bool ReadLines(const std::string& name, std::vector<std::string>* lines);
bool WriteLines(const std::string& name, const std::vector<std::string>& lines);
/** Adds a line at the end. */
bool AppendLine(const std::string& name, const std::string& line);
/** The parts of `line` between `separator`, without the blanks around them. */
std::vector<std::string> Split(const std::string& line, char separator);
std::string ToUtf8(const std::u16string& text);

/** Whether there is a map called `map`. */
bool HasMap(const std::string& map);
/**
 * Leaves the map for `map`: by its way in called `entrance`, or with `position` to that place (x, y, z and the angle).
 * With neither, by the map's first way in. The scene starts anew, as after loading a file. False when Mario can't leave
 * now or there is no such map.
 */
bool Warp(const std::string& map, const std::string& entrance, const f32* position);

}  // namespace tools
}  // namespace pce

/** Called by the main loop after each frame. */
void pce_ToolsFrame();

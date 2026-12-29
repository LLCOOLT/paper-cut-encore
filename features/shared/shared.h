#pragma once
// What several features need: a turn in every frame, pages in the game's message window, a notice in the corner, and
// files in the save folder. All of it is for the main thread.

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace features {
struct Option;
}  // namespace features

namespace shared {

/** A global object of this type has `run` called after every frame, also on the title screen. */
struct EachFrame {
    explicit EachFrame(void (*run)());
};

/** A file is being played. */
bool IsInGame();
/** Mario stands on the field and can walk, and no page of the menu is about to open. */
bool IsFieldFree();
/** Has the game go back to the title screen, once Mario can walk. What was not saved is lost. */
void GoToTitle();
bool IsGoingToTitle();

/**
 * An option "choice no now" is a button of the menu. True once after the player chose "now", when the menu has closed
 * and Mario can walk; the option is back at "no" then.
 */
bool TakeAction(const char* key);
/** Whether the option is such a button, or one of the kind "button": it has no value to keep. */
bool IsAction(const features::Option& option);

/** One message with a list under it, made anew each time it is shown. */
struct Row {
    std::u16string text;
    std::function<void()> choose;  // may open another page or close this one
};
struct Page {
    std::function<std::u16string()> text;
    std::function<std::vector<Row>()> rows;
    size_t cursor = 0;
    size_t first = 0;  // the first row shown
};
/**
 * Puts the page on top of the open ones. It shows as soon as Mario can walk. "Back" is added to its rows. One that isn't
 * opened by choosing a row waits until those that are shown are closed.
 */
void OpenPage(const Page& page);
/** Puts the page on top of the open ones on the title screen, where no file is loaded and Mario isn't needed. */
void OpenTitlePage(const Page& page);
/** What the option is for, with its values to choose from; `chosen` is called after one was. */
void OpenOption(const features::Option& option, const std::function<void()>& chosen = nullptr);
/** A page that only says something. */
void OpenText(const std::u16string& text);
void ClosePage();
void CloseAllPages();
bool IsPageOpen();

/** The same on top of the menu's own pages (framework/kit.h), for what a button of the menu has to say. */
void OpenMessage(const std::u16string& text);

/** Asks for a text of at most `maxLength` characters in a window of its own; the game waits. False: cancelled. */
bool AskText(const std::u16string& title, int maxLength, std::string* text);

/** A line for a moment in the corner window that shows what Mario gets. */
void ShowNotice(const std::u16string& text);

/** The feature text with this label; each %s in it becomes the next of `values`. */
std::u16string GetText(const std::string& label, const std::vector<std::u16string>& values = {});
/** A text of the game as UTF-8, the opposite of features::ToWide. */
std::string ToUtf8(const std::u16string& text);
/** The value of an option as the menu shows it. */
std::u16string GetValueText(const features::Option& option, int value);

/** A value of an option as the settings file has it, and back. False: the option can't have it. */
std::string WriteValue(const features::Option& option, int value);
bool ReadValue(const features::Option& option, const std::string& text, int* value);

/** A file of the features' folder, such as "tips/tips.txt". */
std::filesystem::path GetFeatureFile(const std::string& name);

/** Where the program writes its report when it crashes. The file is only there after a crash. */
std::filesystem::path GetCrashReport();

/** The save folder of the program, and the files in it that features keep. */
std::filesystem::path GetSaveFolder();
std::vector<std::string> ReadLines(const std::filesystem::path& file);
/** Writes another file and puts it in this one's place. */
bool WriteLines(const std::filesystem::path& file, const std::vector<std::string>& lines);

}  // namespace shared
}  // namespace pce

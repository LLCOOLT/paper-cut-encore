#pragma once
// Pages with a list, in the game's message window: for what a feature shows or lets the player do that is more than a
// value in the options menu. Also calls the features once a frame. Main thread only.

#include <functional>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace pages {

struct Row {
    std::u16string text;
    std::function<void()> choose;  // what A does: it may open another page or close this one; nothing for a mere line
};

struct Page {
    std::function<std::u16string()> text;
    std::function<std::vector<Row>()> rows;
    size_t cursor = 0;
    size_t first = 0;  // the first row shown
    // The last row, which B takes as well, when it is more than "Back": its text's label, and what it does once the page has
    // closed (it may open another).
    std::string noLabel;
    std::function<void()> no;
};

void Open(const Page& page);
/** A page with a text and nothing to choose but "back". */
void OpenText(const std::u16string& text);
void Close();
void CloseAll();

/** Shows the pages `open` opens as soon as Mario can walk. */
void Request(std::function<void()> open);

/** The text with this label; the label itself when there is none. Also finds the texts of the game. */
std::u16string GetText(const std::string& label);
/** The text with each "%1", "%2".. replaced by the values. */
std::u16string Format(const std::string& label, const std::vector<std::u16string>& values);
std::u16string Number(s32 number);

/**
 * Shows "TITLE: TEXT" in the notice at the edge of the screen that new mail has too. It waits until Mario walks about, and
 * several come one after the other.
 */
void Notify(const std::u16string& title, const std::u16string& text);

/** Whether a file is being played. */
bool IsInGame();
/** Whether Mario stands on the field and can walk. */
bool IsFieldFree();
/** Whether the option was turned on for its action ("open the list"); turns it off again. */
bool TakeAction(const char* option);

/** Calls `update` once a frame while the game runs. */
struct RegisterFrame {
    explicit RegisterFrame(void (*update)());
};

}  // namespace pages
}  // namespace pce

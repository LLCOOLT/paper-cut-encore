#pragma once
// The pages of the message windows as they open, for features that want to know what is being said.

#include <string>

#include "types.h"

namespace msg {
class Message;
}

namespace message_pages {

/** The letters of a stretch of a message's text without its tags. */
std::u16string GetPlainText(const msg::Message& message, s32 from, s32 to);

/**
 * A global object of this type is told of every page, whole, as soon as its first letter can be printed, and of every
 * window that goes away. The small talk around Mario is left out.
 */
struct Listener {
    typedef void (*Opens)(msg::Message& message, const std::u16string& text);
    typedef void (*Closes)(const msg::Message& message);
    Listener(Opens opens, Closes closes);
    Opens opens;
    Closes closes;
};

/** Whether the window is a page of the port's own menu, which nobody in the story says. */
bool IsOfOptions(const msg::Message& message);

/** Whether such a window's page stands there whole and waits for the A button: no list comes with it. */
bool IsOptionsPageWaiting();

/** Whether a window with a text is open. */
bool IsAnyOpen();

}  // namespace message_pages

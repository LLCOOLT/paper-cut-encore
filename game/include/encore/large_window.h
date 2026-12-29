#pragma once
// Letters larger than a message window can grow with (features/framework/fit_text.cpp).

#include <stddef.h>

namespace msg {
class Message;
}  // namespace msg

/**
 * The text of a window that opens now, in larger letters and in lines and pages that fit them, when the player wants letters larger than
 * the largest window's. `size` units are its room. Its length afterwards.
 */
size_t pce_EnlargeWindowText(const msg::Message& message, char16_t* text, size_t length, size_t size);

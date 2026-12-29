#include "message_pages.h"

#include <string.h>

#include <algorithm>
#include <vector>

#include "framework/kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "msg/tag.h"
#include "paper_cut/text_tags.h"

namespace {

std::vector<message_pages::Listener>& GetListeners() {
    static std::vector<message_pages::Listener> s_Listeners;
    return s_Listeners;
}

/** Where the page that begins at `from` ends. */
s32 FindPageEnd(const msg::Message& message, s32 from) {
    const s32 length = static_cast<s32>(message.m_TextLength);
    for (s32 i = from; i < length;) {
        const u16 letter = message.m_Text[i];
        if (letter == LMS_CHAR_TAG && i + 3 < length) {
            if (message.m_Text[i + 1] == msg::TAG_GROUP_SYSTEM && message.m_Text[i + 2] == msg::TAG_PAGE_BREAK) {
                return i;
            }
            i += 4 + message.m_Text[i + 3] / 2;
        } else {
            i += letter == LMS_CHAR_TAG_END ? 3 : 1;
        }
    }
    return length;
}

/** The page that a window shows. */
struct Open {
    const msg::Message* message;
    std::string label;
    s32 pageTop;
    bool isSeen;
};
std::vector<Open> s_Open;

void Look(msg::Message& message) {
    if (message.m_State < msg::Message::STATE_PRINT || message.m_State == msg::Message::STATE_CLOSE ||
        message.m_State == msg::Message::STATE_CLOSE_WAIT || message.m_State == msg::Message::STATE_FINISH || message.isSmallTalk()) {
        return;
    }
    auto open = std::find_if(s_Open.begin(), s_Open.end(), [&](const Open& entry) { return entry.message == &message; });
    if (open == s_Open.end()) {
        open = s_Open.insert(s_Open.end(), {&message, "", -1, true});
    }
    open->isSeen = true;
    if (open->label == message.m_Label && open->pageTop == message.m_PageTop) {
        return;
    }
    // A text that is added to an open window moves the page's place to 0, with the same page still there; its words are
    // told again then, which a script does only for a new line.
    open->label = message.m_Label;
    open->pageTop = message.m_PageTop;
    const std::u16string text =
        message_pages::GetPlainText(message, message.m_PageTop, FindPageEnd(message, message.m_PageTop));
    if (!text.empty()) {
        for (const message_pages::Listener& listener : GetListeners()) {
            listener.opens(message, text);
        }
    }
}

pce::features::EachFrame s_Frame([] {
    if (msg::g_Manager == nullptr || GetListeners().empty()) {
        return;
    }
    for (Open& open : s_Open) {
        open.isSeen = false;
    }
    if (pce::features::IsInGame()) {
        for (msg::Message& message : msg::g_Manager->m_Messages) {
            Look(message);
        }
    }
    for (size_t i = 0; i < s_Open.size();) {
        if (s_Open[i].isSeen) {
            i++;
            continue;
        }
        const msg::Message& closed = *s_Open[i].message;
        s_Open.erase(s_Open.begin() + i);
        for (const message_pages::Listener& listener : GetListeners()) {
            listener.closes(closed);
        }
    }
});

}  // namespace

message_pages::Listener::Listener(Opens opens, Closes closes) : opens(opens), closes(closes) { GetListeners().push_back(*this); }

bool message_pages::IsOfOptions(const msg::Message& message) { return strcmp(message.m_Label, "FRAMEWORK_MENU") == 0; }

bool message_pages::IsOptionsPageWaiting() {
    if (msg::g_Manager == nullptr) {
        return false;
    }
    for (const msg::Message& message : msg::g_Manager->m_Messages) {
        const bool isWaiting = message.m_State == msg::Message::STATE_PAGE_KEY || message.m_State == msg::Message::STATE_KEY ||
                               message.m_State == msg::Message::STATE_NEXT_KEY || message.m_State == msg::Message::STATE_SCROLL_KEY;
        if (isWaiting && IsOfOptions(message)) {
            return true;
        }
    }
    return false;
}

bool message_pages::IsAnyOpen() { return !s_Open.empty(); }

std::u16string message_pages::GetPlainText(const msg::Message& message, s32 from, s32 to) {
    std::u16string plain;
    for (s32 i = from; i < to;) {
        const u16 letter = message.m_Text[i];
        if (letter == LMS_CHAR_TAG) {
            // Its group, its type and the size of its parameters in bytes. A button's picture is read as its name.
            plain += pce::paper_cut::GetButtonWords(reinterpret_cast<const char16_t*>(&message.m_Text[i]), static_cast<size_t>(to - i));
            i += i + 3 < to ? 4 + message.m_Text[i + 3] / 2 : 4;
        } else if (letter == LMS_CHAR_TAG_END) {
            i += 3;
        } else {
            if (letter == 0) {
                break;
            }
            const std::u16string button = pce::paper_cut::GetButtonWords(reinterpret_cast<const char16_t*>(&message.m_Text[i]), 1);
            plain += button.empty() ? std::u16string(1, static_cast<char16_t>(letter)) : button;
            i++;
        }
    }
    const size_t first = plain.find_first_not_of(u" \n");
    return first == std::u16string::npos ? std::u16string() : plain.substr(first, plain.find_last_not_of(u" \n") + 1 - first);
}

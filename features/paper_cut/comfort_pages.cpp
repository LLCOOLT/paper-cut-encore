// Tells Paper Cut of the message windows' pages (port/speech.h): its reading voice, its Message log and its second language
// are fed by them. Here a page is a text of its own, as features/message_pages finds them.
#include <algorithm>
#include <string>
#include <vector>

#include "message_pages/message_pages.h"
#include "msg/message.h"
#include "port/speech.h"
#include "shared/shared.h"
#include "speech/speech.h"
#include "who_speaks/who_speaks.h"

namespace {

/** The commands of Paper Cut's texts are in < and >, which a text of the game has as letters. */
std::string ToLetters(const std::u16string& text) {
    std::string out = pce::shared::ToUtf8(text);
    std::replace(out.begin(), out.end(), '<', '(');
    std::replace(out.begin(), out.end(), '>', ')');
    return out;
}

message_pages::Listener s_Listener([](msg::Message& message, const std::u16string& text) {
    if (message_pages::IsOfOptions(message)) {
        speech::SetQuestion(text);  // (none of the story's: not for the Message log)
        return;
    }
    const std::string speaker = pce::shared::ToUtf8(who_speaks::GetSpeakerName(message));
    portSpeechMessage(&message, ToLetters(text).c_str());
    portSpeechPage(&message, 0, speaker.empty() ? nullptr : speaker.c_str());
}, [](const msg::Message& message) { portSpeechClosed(&message); });

}  // namespace

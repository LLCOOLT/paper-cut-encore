// Letters from friends at the Mailbox SP (port/letters.h): on the Item menu's page of the Mailbox SP the Y Button opens them,
// each a set phrase with the friend's name. They are written there, too: to whom, which phrase, and its word if it takes one. The box, the letters and the friends are Paper Cut's own code; as long as that
// code waits for something here, the functions below stand in for it and there are no letters.
#include "encore/letters.h"

#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pause_tabs/sheet_keys.h"
#include "port/friends.h"
#include "port/labs.h"
#include "port/letters.h"
#include "port/notes.h"
#include "port/online_menu.h"
#include "port/online_social.h"
#include "port/tr.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "world_letters.h"

extern "C" {

__attribute__((weak)) int portLettersCount(void) { return 0; }
__attribute__((weak)) int portLettersUnread(void) { return 0; }
__attribute__((weak)) void portLettersCheck(void) {}
__attribute__((weak)) void portLettersMarkRead(void) {}
__attribute__((weak)) void portLettersDelete(int) {}
__attribute__((weak)) int portLettersCanWrite(int) { return 0; }
__attribute__((weak)) int portLettersSend(int, int, int, const char**) { return 0; }
__attribute__((weak)) const char* portLettersSendAnswer(void) { return nullptr; }
__attribute__((weak)) int portLettersGet(int, char*, size_t, int*, int*, long long*, int*) { return 0; }

}  // extern "C"

namespace {

using namespace pce;

const long long DAY = 24 * 3600;
const int KEEP_DAYS = 7;


struct Letter {
    std::string from, text;
    int days = 0;  // left of its week
};

bool Read(int i, Letter* letter) {
    char from[96] = "", text[256] = "";
    int phrase = 0, word = 0, isUnread = 0;
    long long sent = 0;
    if (!portLettersGet(i, from, sizeof(from), &phrase, &word, &sent, &isUnread)) {
        return false;
    }
    portNoteText(phrase, word, 0, text, sizeof(text));
    letter->from = from[0] != '\0' ? from : portTr("A friend");
    letter->text = text;
    letter->days = static_cast<int>(std::max(0LL, (sent + KEEP_DAYS * DAY - time(nullptr) + DAY - 1) / DAY));
    return true;
}

void OpenLetter(int i) {
    features::Page page;
    page.text = [i] {
        Letter letter;
        return Read(i, &letter) ? features::ToWide(letter.text + "\n" + letter.from) + u"\n" +
                                      hud::GetText("PAPER_CUT_LETTER_DAYS", {hud::ToText(letter.days)})
                                : std::u16string();
    };
    page.rows = [i] {
        return std::vector<features::Page::Row>{{hud::GetText("PAPER_CUT_LETTER_THROW"), [i] {
            portLettersDelete(i);
            features::ClosePage();
        }}};
    };
    features::OpenPage(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// Writing one
// ---------------------------------------------------------------------------------------------------------------------

bool s_IsSent = false;  // the relay's answer isn't here yet

std::string GetFriendName(int i) {
    char name[64] = "", code[16];
    int isHosted = 0;
    portFriendsGet(i, name, sizeof(name), code, sizeof(code), &isHosted);
    return name[0] != '\0' ? name : portTr("A friend");
}

bool HasFriendToWrite() {
    for (int i = 0; portOnlineMenuHasRelay() && i < portFriendsCount(); i++) {
        if (portLettersCanWrite(i)) {
            return true;
        }
    }
    return false;
}

void Send(int friendIndex, int phrase, int word) {
    const char* why = nullptr;
    if (!portLettersSend(friendIndex, phrase, word, &why)) {
        tools::Notify(features::ToWide(portTr(why)));
        return;
    }
    s_IsSent = true;
    features::CloseAllPages();
}

/** The whole letter once more, with who gets it. */
void AskToSend(int friendIndex, int phrase, int word) {
    char text[256] = "";
    portNoteText(phrase, word, 0, text, sizeof(text));
    features::Page page;
    page.text = [friendIndex, line = std::string(text)] { return features::ToWide(line + "\n" + GetFriendName(friendIndex)); };
    page.rows = [friendIndex, phrase, word] {
        return std::vector<features::Page::Row>{{features::ToWide(portTr("Send")), [=] { Send(friendIndex, phrase, word); }}};
    };
    features::OpenPage(page);
}

void ChooseWord(int friendIndex, int phrase) {
    features::Page page;
    page.text = [] { return features::ToWide(portTr("Word")); };
    page.rows = [friendIndex, phrase] {
        std::vector<features::Page::Row> rows;
        for (int word = 0; word < portNoteWordCount(); word++) {
            if (portNoteWordOffered(word)) {
                rows.push_back({features::ToWide(portTr(portNoteWord(word))), [=] { AskToSend(friendIndex, phrase, word); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

void ChooseFriend() {
    features::Page page;
    page.text = [] { return features::ToWide(portTr("Friends")); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        for (int i = 0; i < portFriendsCount(); i++) {
            if (portLettersCanWrite(i)) {
                rows.push_back({features::ToWide(GetFriendName(i)), [i] { OpenLetterPaper(i); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

/** What became of the letter, once the relay has said it. */
features::EachFrame s_Answer([] {
    const char* const answer = s_IsSent ? portLettersSendAnswer() : nullptr;
    if (answer != nullptr) {
        s_IsSent = false;
        tools::Notify(features::ToWide(portTr(answer)));
    }
});

void OpenLetters() {
    portLettersMarkRead();
    features::Page page;
    page.text = [] { return features::ToWide(portTr("Letters from friends")); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        for (int i = 0; i < portLettersCount(); i++) {
            Letter letter;
            if (Read(i, &letter)) {
                rows.push_back({features::ToWide(letter.from + ": " + letter.text), [i] { OpenLetter(i); }});
            }
        }
        if (HasFriendToWrite()) {
            rows.push_back({features::ToWide(portTr("Write a letter...")), ChooseFriend});
        }
        return rows;
    };
    features::OpenPage(page);
}

}  // namespace

void OpenLetterPaper(int friendIndex) {
    features::Page page;
    page.text = [friendIndex] { return features::ToWide(std::string(portTr("Phrase")) + ": " + GetFriendName(friendIndex)); };
    page.rows = [friendIndex] {
        std::vector<features::Page::Row> rows;
        for (int phrase = 0; phrase < portNotePhraseCount(); phrase++) {
            rows.push_back({features::ToWide(portTr(portNotePhrase(phrase))), [=] {
                if (portNotePhraseTakesWord(phrase)) {
                    ChooseWord(friendIndex, phrase);
                } else {
                    AskToSend(friendIndex, phrase, 0);
                }
            }});
        }
        return rows;
    };
    page.cursor = 12;  // "Thank you!", which is a letter by itself
    features::OpenPage(page);
}

bool pce_MailboxLetters(bool isChosen) {
    if (!portLabOn("friends")) {
        return false;
    }
    portLettersCheck();  // (at most once a minute)
    if (portLettersCount() == 0 && !HasFriendToWrite()) {
        return false;
    }
    const int count = portLettersUnread();
    const std::u16string key = hud::GetText(count > 0 ? "PAPER_CUT_LETTERS_NEW" : "PAPER_CUT_LETTERS_KEY", {hud::ToText(count)});
    if (!sheet_keys::Show(sheet_keys::RIGHT_BOTTOM, key) && !isChosen) {
        return false;
    }
    tools::WhenFree(OpenLetters);
    return true;
}

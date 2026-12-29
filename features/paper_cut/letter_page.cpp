// Paper Cut's text page (its pause_pages_aurora.c): a grid of letters that a controller alone can use, here in the game's own list.
// Up and down go from line to line, left and right along it; A puts the letter behind the text.
#include "letter_page.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <string.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/tr.h"
#include "shared/desktop.h"

extern "C" int portButtonsKeyboardShown(void);

namespace {

using pce::features::ToWide;
using pce::game_ui::ListPage;
using pce::game_ui::ListRow;

const int COLUMNS = 10;
const char ALL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,-'!?&:";

struct Typing {
    std::u16string title;
    std::string text, letters;
    size_t most = 0;
    int column = 0;
    bool hasSpace = false;
    std::function<void(const char*)> done;
} s_Typing;

void Erase() {
    std::string& text = s_Typing.text;
    while (!text.empty()) {
        const char last = text.back();
        text.pop_back();
        if ((last & 0xc0) != 0x80) {
            break;  // (a letter of several bytes goes as a whole)
        }
    }
}

void Add(char letter) {
    if (s_Typing.text.size() < s_Typing.most) {
        s_Typing.text += letter;
    } else {
        pce::game_ui::Play(pce::game_ui::SOUND_CANT);
    }
}

std::vector<ListRow> MakeRows() {
    const auto say = [](const char* english) { return ToWide(portTrGame(english)); };
    const std::u16string help = ToWide(s_Typing.text + "_");
    std::vector<ListRow> rows;
    ListRow end = {say("Done"), ToWide(s_Typing.text), help};
    end.choose = [] {
        const Typing typing = s_Typing;
        pce::game_ui::CloseList();
        typing.done(typing.text.c_str());
    };
    rows.push_back(end);
    // Beside "Done", in sight: a wrong letter is the likeliest thing to happen here.
    ListRow erase = {say("Erase"), u"", help};
    erase.choose = Erase;
    erase.turn = [](int) { Erase(); };
    erase.isDim = s_Typing.text.empty();
    rows.push_back(erase);
    const std::string& letters = s_Typing.letters;
    for (size_t first = 0; first < letters.size(); first += COLUMNS) {
        const int count = static_cast<int>(std::min<size_t>(COLUMNS, letters.size() - first));
        const int at = std::min(s_Typing.column, count - 1);
        ListRow row;
        for (int i = 0; i < count; i++) {
            const std::string letter(1, letters[first + i]);
            row.name += ToWide(i == at ? "[" + letter + "]" : " " + letter + " ");
        }
        row.value = ToWide(std::string(1, letters[first + at]));
        row.help = help;
        row.turn = [count, at](int dir) { s_Typing.column = (at + dir + count) % count; };
        row.choose = [letter = letters[first + at]] { Add(letter); };
        rows.push_back(row);
    }
    if (s_Typing.hasSpace) {
        ListRow space = {say("Space"), u"", help};
        space.choose = [] { Add(' '); };
        rows.push_back(space);
    }
    ListRow paste = {say("Paste"), u"", help};
    paste.choose = [] {
        for (const char letter : pce::shared::GetClipboard()) {
            if (static_cast<unsigned char>(letter) > ' ' || (letter == ' ' && s_Typing.hasSpace)) {
                Add(letter);
            }
        }
    };
    rows.push_back(paste);
    return rows;
}

}  // namespace

bool pce::paper_cut::OpenLetterPage(const char* title, const char* text, int most, const char* letters, void (*done)(const char* text)) {
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    return false;  // (its keyboard comes up by itself)
#endif
    if (portButtonsKeyboardShown() != 0 || done == nullptr || most <= 0) {
        return false;
    }
    s_Typing.title = ToWide(portTrGame(title != nullptr ? title : ""));
    s_Typing.text = text != nullptr ? text : "";
    s_Typing.letters.clear();
    for (const char* letter = letters != nullptr ? letters : ""; *letter != '\0'; letter++) {
        if (*letter > ' ') {
            s_Typing.letters += *letter;
        }
    }
    s_Typing.hasSpace = letters == nullptr || strchr(letters, ' ') != nullptr;
    if (s_Typing.letters.empty()) {
        s_Typing.letters = ALL;
    }
    s_Typing.most = static_cast<size_t>(most);
    s_Typing.column = 0;
    s_Typing.done = done;
    ListPage page;
    page.title = [] { return s_Typing.title; };
    page.rows = MakeRows;
    page.cursor = 2;
    game_ui::OpenList(page);
    return true;
}

// The clue notebook: the puzzle clues of the story that the player has read, in the game's own words. The save itself knows
// which messages were read, so that also a file from before shows what it has seen.
#include "book.h"

#include <algorithm>
#include <iterator>

#include "framework/package.h"
#include "mode_kit/kit.h"
#include "msg/manager.h"
#include "msg/text_writer.h"

namespace pce {
namespace adventure_book {
namespace {

using modes::GetText;

struct Clue {
    const char* group;  // the label of its heading
    const char* file;   // the message file that has it
    const char* label;
};
const Clue CLUES[] = {
    {"ADVENTURE_BOOK_CLUE_MERLON", "gor_shop", "powerup_ev_02"},     {"ADVENTURE_BOOK_CLUE_MERLON", "gor_shop", "powerup_ev_03"},
    {"ADVENTURE_BOOK_CLUE_TREE", "mri", "stg2_mri_e15_14"},     {"ADVENTURE_BOOK_CLUE_EXPRESS", "rsh", "stg6_rsh_pro_03"},
    {"ADVENTURE_BOOK_CLUE_EXPRESS", "rsh", "stg6_rsh_117"},     {"ADVENTURE_BOOK_CLUE_EXPRESS", "rsh", "stg6_rsh_111"},
    {"ADVENTURE_BOOK_CLUE_EXPRESS", "rsh", "stg6_rsh_122"},     {"ADVENTURE_BOOK_CLUE_EXPRESS", "rsh", "stg6_rsh_169_04"},
    {"ADVENTURE_BOOK_CLUE_FORTRESS", "aji", "stg7_aji_33"},     {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_36"},
    {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_37"},      {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_38"},
    {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_39"},      {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_40"},
    {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_41"},      {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_42"},
    {"ADVENTURE_BOOK_CLUE_RIDDLES", "las", "stg8_las_43"},
};

bool HasText(const char* label) {
    if (msg::g_Manager == nullptr) {
        return false;
    }
    const std::u16string text = msg::AsChar16(msg::g_Manager->getText(label));
    return !text.empty() && text != u" ";
}

std::string s_WantedGroup;  // the group whose page opens once its texts are there
int s_WaitedFrames;

void ShowGroup(const std::string& group) {
    game_ui::Book book;
    book.name = features::ToWide(GetText(group));
    game_ui::BookPart part;
    part.title = book.name;
    for (const Clue& clue : CLUES) {
        if (group == clue.group && msg::GetReadFlag(clue.label) && HasText(clue.label)) {
            if (!part.lines.empty()) {
                part.lines.emplace_back();
            }
            part.lines.push_back({features::ToWide(GetText(clue.label))});
        }
    }
    book.parts.push_back(part);
    game_ui::OpenBooks({book});
}

/** The texts of another area have to be loaded first; they stay until the next map. */
void OpenGroup(const std::string& group) {
    for (const Clue& clue : CLUES) {
        if (msg::g_Manager != nullptr && group == clue.group && msg::GetReadFlag(clue.label) && !HasText(clue.label)) {
            msg::g_Manager->loadFile(clue.file, 1);
            s_WantedGroup = group;
            s_WaitedFrames = 0;
            return;
        }
    }
    ShowGroup(group);
}

void Update() {
    if (s_WantedGroup.empty()) {
        return;
    }
    if (!features::IsInGame() || !game_ui::IsListOpen()) {
        s_WantedGroup.clear();
        return;
    }
    bool isReady = true;
    for (const Clue& clue : CLUES) {
        isReady = isReady && (s_WantedGroup != clue.group || !msg::GetReadFlag(clue.label) || HasText(clue.label));
    }
    // After five seconds it shows what there is.
    if (isReady || ++s_WaitedFrames > 150) {
        ShowGroup(s_WantedGroup);
        s_WantedGroup.clear();
    }
}
features::EachFrame s_Update(Update);

}  // namespace

bool HasClues() {
    return std::any_of(std::begin(CLUES), std::end(CLUES), [](const Clue& clue) { return msg::GetReadFlag(clue.label); });
}

void OpenClues() {
    game_ui::ListPage page;
    page.title = [] {
        const auto read = std::count_if(std::begin(CLUES), std::end(CLUES), [](const Clue& clue) { return msg::GetReadFlag(clue.label); });
        return features::ToWide(modes::FormatLabel("ADVENTURE_BOOK_CLUE_COUNT", {std::to_string(read), std::to_string(std::size(CLUES))}));
    };
    page.rows = [] {
        std::vector<game_ui::ListRow> rows;
        std::string last;
        for (const Clue& first : CLUES) {
            if (first.group == last) {
                continue;
            }
            last = first.group;
            int found = 0, total = 0;
            for (const Clue& clue : CLUES) {
                if (last == clue.group) {
                    total++;
                    found += msg::GetReadFlag(clue.label) ? 1 : 0;
                }
            }
            if (found > 0) {
                rows.push_back({features::ToWide(GetText(last)), features::ToWide(std::to_string(found) + " / " + std::to_string(total)),
                                features::ToWide(GetText("ADVENTURE_BOOK_WHICH_CLUE")), [last] { OpenGroup(last); }});
            }
        }
        return rows;
    };
    game_ui::OpenList(page);
}

}  // namespace adventure_book
}  // namespace pce

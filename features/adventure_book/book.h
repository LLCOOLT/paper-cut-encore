#pragma once
// What the parts of this folder share: whether the player's own file is being played, the chapter, pages, texts behind the
// game's own, and what happened in a battle.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "game_ui/sheets.h"
#include "types.h"

namespace pce {
namespace adventure_book {

/** The player's own file is being played: no mode, and no practice with a badge. */
bool IsOwnFile();

const int CHAPTERS = 9;  // the prologue is the first
/** How many chapters are over, 0 to CHAPTERS: each with its last battle. */
int CountChaptersOver();
/** "Prologue", "Chapter 1".. */
std::string GetChapterName(int chapter);

/** Opens a page with a text of any length: in the message window, or as a book where a list or the menu is up. */
void ShowText(const std::string& text);
struct Row {
    std::string text;
    std::function<void()> choose;
};
void ShowList(const std::string& text, std::function<std::vector<Row>()> rows);

/** Puts something behind texts of the game, and takes it away again. */
class Additions {
public:
    Additions();
    /** `maxLines`: how many lines the text's window holds; a longer text is written smaller, so that it fits. 0: any number. */
    void put(const std::string& label, const std::string& addition, int maxLines = 0);
    void clear();
    /** The game's texts are those of another language now: each addition goes under the new one. */
    void renew();

private:
    struct Entry {
        std::u16string original;
        std::string addition;
        int maxLines;
        bool isFeature;       // the text was one of a feature's, and none of the game's files
        std::u16string made;  // with the addition
    };
    std::map<std::string, Entry> m_Entries;
};

/** What happened in the battle that is on, or in the last one. */
struct Fight {
    int dealt = 0, taken = 0, best = 0, superguards = 0, stylish = 0, items = 0;
};
const Fight& GetFight();

/** "COUNT / ALL" beside the text with this label. */
game_ui::BookLine MakeCount(const char* label, int count, int all);
game_ui::BookLine MakeLine(const char* label, const std::string& value);

// The books, each in its own file.
void OpenProgress();
void OpenNumbers();
void OpenLifetime();
void OpenClues();
bool HasClues();
void OpenScrapbook();
void OpenPhotos();
void OpenMilestones();
/** The plaques by their groups, and how many this file has: "12 / 90". */
void OpenPlaques();
std::u16string GetPlaqueCount();
/** This week's challenges; none while the setting that shows them is off. */
void OpenWeek();
bool HasWeek();

/** The story went on by another player's hand: no card tells of the chapters that weren't played here. */
void PassChapterCards();

}  // namespace adventure_book
}  // namespace pce

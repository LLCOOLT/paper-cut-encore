#pragma once
// A character of Paper Mario 64 in the place of one of this game's: the rows of his sprite, played on and shown (linked_paper.h).
#include <string>

#include "linked_paper.h"
#include "port/pm64.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace linked {

/** The model of a fighter's body, null while it has none. */
wld::base::Model* GetBody(wld::btl::unit::BTLUNIT* unit);

class Sprite {
public:
    explicit Sprite(bool isBattle) : m_StandIn(isBattle) {}

    /**
     * Every frame, after the world has moved: row `row` of sprite `sprite` instead of the model. `palette` -1: the sprite's own
     * colours. A negative sprite, or one that the ROM hasn't got, gives the character his own look back.
     */
    void Update(wld::base::Model* character, int sprite, int row, int palette = -1);

private:
    StandIn m_StandIn;
    Pm64Anim m_Anim = {};
    int m_Sprite = -1, m_Row = -1;
    unsigned m_Generation = 0;
};

/** The row of a partner's sprite in battle (port/pm64_partner_rows.h) for what he does. */
int GetBattleRow(Doing doing);

/** Has a text of the game's stand for another while a battle is on (linked_members.cpp). `from` is the game's label. */
void ReplaceText(const std::string& from, const std::u16string& text);
void RestoreTexts();

}  // namespace linked

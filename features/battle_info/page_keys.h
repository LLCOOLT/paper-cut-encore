#pragma once
// The buttons of a page that stands over Tactics: all of them are the page's while it is up, and those that closed it until
// they are let go.

#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/input.h"

namespace battle_info {

enum Direction { DIRECTION_UP, DIRECTION_DOWN, DIRECTION_LEFT, DIRECTION_RIGHT };

class PageKeys {
public:
    /** `play` is called once in each of the game's frames while `isUp`; it asks for the buttons below. */
    PageKeys(bool (*isUp)(), void (*play)());

    /** To be called as the page opens, by a press of A. */
    void open() {
        m_IsLeaving = true;
        keep(true);
    }

    bool isPressed(uint32_t button) const { return (m_Pressed & button) != 0; }
    /** The D-pad or the left stick; with `repeats` one that is held counts again and again. */
    bool isPressed(Direction direction, bool repeats) const;

private:
    void keep(bool keeps);

    bool (*m_IsUp)();
    void (*m_Play)();
    uint32_t m_Pressed = 0;  // since the page looked last
    int m_HeldFor[4] = {};
    bool m_IsLeaving = false;
    bool m_Keeps = false;
    pce::keys::Presses m_Presses;
    pce::keys::Filter m_Filter;
    pce::hud::Updater m_Updater;
};

/** Whether a page has the buttons now: the game gets none, those of the player whose turn it is neither. */
bool HasPageKeys();

}  // namespace battle_info

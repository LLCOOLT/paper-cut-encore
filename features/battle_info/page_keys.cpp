#include "page_keys.h"

#include "coop/coop.h"
#include "hid/manager.h"

namespace input = pce::input;

namespace battle_info {
namespace {

const int REPEAT_WAIT = 10, REPEAT_STEP = 2;  // frames, of 30 a second: as the battle's own lists
const uint32_t DIRECTIONS[] = {input::Button_Up, input::Button_Down, input::Button_Left, input::Button_Right};

/** The buttons that are down, the left stick as the D-pad. */
uint32_t GetHeld(const input::PlayerState& pad) {
    const int limit = input::STICK_MAX / 2;
    uint32_t held = pad.buttons;
    held |= pad.leftY > limit ? input::Button_Up : pad.leftY < -limit ? input::Button_Down : 0;
    held |= pad.leftX > limit ? input::Button_Right : pad.leftX < -limit ? input::Button_Left : 0;
    return held;
}

/** The same on the controller of another player, whose turn it is: the page is theirs then, as the list that it came from. */
uint32_t GetOthersHeld(int player) {
    static const struct {
        u32 key;
        uint32_t button;
    } BUTTONS[] = {
        {hid::PAD_A, input::Button_A},
        {hid::PAD_B, input::Button_B},
        {hid::PAD_UP | hid::PAD_LS_UP, input::Button_Up},
        {hid::PAD_DOWN | hid::PAD_LS_DOWN, input::Button_Down},
        {hid::PAD_LEFT | hid::PAD_LS_LEFT, input::Button_Left},
        {hid::PAD_RIGHT | hid::PAD_LS_RIGHT, input::Button_Right},
    };
    const u32 hold = pce::coop::GetPlayerPad(player).m_Hold;
    uint32_t held = 0;
    for (const auto& entry : BUTTONS) {
        held |= (hold & entry.key) != 0 ? entry.button : 0;
    }
    return held;
}

int s_PagesUp = 0;  // how many of the pages keep the buttons

}  // namespace

bool HasPageKeys() { return s_PagesUp > 0; }

PageKeys::PageKeys(bool (*isUp)(), void (*play)())
    : m_IsUp(isUp),
      m_Play(play),
      m_Filter([this] { return m_IsUp() || m_IsLeaving; },
               [this](input::PlayerState& pad) {
                   const int player = pce::coop::GetTurnPlayer();
                   const uint32_t held = player > 0 ? GetOthersHeld(player) : GetHeld(pad);
                   m_Pressed |= m_Presses.update(held);
                   for (int i = 0; i < 4; i++) {
                       m_HeldFor[i] = (held & DIRECTIONS[i]) != 0 ? m_HeldFor[i] + 1 : 0;
                   }
                   m_IsLeaving = held != 0 || m_IsUp();
                   keep(m_IsLeaving);
                   pce::keys::KeepAll(pad);
               }),
      m_Updater([this] {
          if (m_IsUp()) {
              m_Play();
          }
          m_Pressed = 0;
      }) {}

void PageKeys::keep(bool keeps) {
    if (keeps != m_Keeps) {
        m_Keeps = keeps;
        s_PagesUp += keeps ? 1 : -1;
    }
}

bool PageKeys::isPressed(Direction direction, bool repeats) const {
    const int held = m_HeldFor[direction];
    return (m_Pressed & DIRECTIONS[direction]) != 0 || (repeats && held > REPEAT_WAIT && held % REPEAT_STEP == 0);
}

}  // namespace battle_info

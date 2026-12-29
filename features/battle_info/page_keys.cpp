#include "page_keys.h"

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

}  // namespace

PageKeys::PageKeys(bool (*isUp)(), void (*play)())
    : m_IsUp(isUp),
      m_Play(play),
      m_Filter([this] { return m_IsUp() || m_IsLeaving; },
               [this](input::PlayerState& pad) {
                   const uint32_t held = GetHeld(pad);
                   m_Pressed |= m_Presses.update(held);
                   for (int i = 0; i < 4; i++) {
                       m_HeldFor[i] = (held & DIRECTIONS[i]) != 0 ? m_HeldFor[i] + 1 : 0;
                   }
                   m_IsLeaving = held != 0 || m_IsUp();
                   pce::keys::KeepAll(pad);
               }),
      m_Updater([this] {
          if (m_IsUp()) {
              m_Play();
          }
          m_Pressed = 0;
      }) {}

bool PageKeys::isPressed(Direction direction, bool repeats) const {
    const int held = m_HeldFor[direction];
    return (m_Pressed & DIRECTIONS[direction]) != 0 || (repeats && held > REPEAT_WAIT && held % REPEAT_STEP == 0);
}

}  // namespace battle_info

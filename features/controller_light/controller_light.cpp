#include "controller_light.h"

#include <math.h>

#include <algorithm>

#include "bindings/bindings.h"
#include "encore/features.h"
#include "pouch/pouch.h"
#include "ui/hud/hud.h"

namespace pce {
namespace controller_light {
namespace {

/** The options' choices, in their order. */
enum Show { SHOW_OWN, SHOW_HP, SHOW_CUSTOM, SHOW_PARTNER };

const int RED = 0xe8302c, YELLOW = 0xf2c84b, GREEN = 0x3cd25a;

int Mix(int a, int b, float part) {
    int mixed = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const float from = static_cast<float>(a >> shift & 0xff), to = static_cast<float>(b >> shift & 0xff);
        mixed |= static_cast<int>(lroundf(from + (to - from) * part)) << shift;
    }
    return mixed;
}

/** Goes up and down between 0 and 1, `speed` in radians a second at the game's 30 frames. */
float Pulse(float speed) { return 0.5f + 0.5f * sinf(static_cast<float>(bindings::GetFrame()) / 30.0f * speed); }

/** Mario's HP as the status bar shows it: in battle the file's own number is only written at the end. */
int GetHp() {
    ui::hud::StatusValues values = {};
    ui::hud::GetStatusValues(&values);
    return values.hp;
}

/** Green when it is full, yellow at a half, then red, which pulses below a quarter. */
int GetHpColour(const pouch::PouchData& pouch) {
    const float part = std::clamp(static_cast<float>(GetHp()) / std::max<int>(pouch.maxHp, 1), 0.0f, 1.0f);
    const int colour = part > 0.5f ? Mix(YELLOW, GREEN, part * 2.0f - 1.0f) : Mix(RED, YELLOW, part * 2.0f);
    return part <= 0.25f ? Mix(0x200000, colour, 0.1f + 0.9f * Pulse(4.0f)) : colour;
}

/** The partner's colour; red with 5 HP or less, and faster with the last one. */
int GetPartnerColour(const pouch::PouchData& pouch) {
    const int hp = GetHp();
    if (hp <= 5) {
        return Mix(0x300000, 0xff1a10, 0.2f + 0.8f * Pulse(hp <= 1 ? 9.0f : 3.0f));
    }
    switch (pouch.followingParty) {
    case pouch::PARTY_CHRISTINE: return 0xf08cb4;
    case pouch::PARTY_NOKOTARO: return 0x4fa3ff;
    case pouch::PARTY_BARREL: return 0x3a4c9a;
    case pouch::PARTY_YOSHI: return 0x3cc850;
    case pouch::PARTY_CLOUD: return 0xc070f0;
    case pouch::PARTY_VIVIAN: return 0x8a3cd8;
    case pouch::PARTY_CHUCHULINA: return 0xe8487e;
    default: return 0xff7060;
    }
}

}  // namespace

int GetColour() {
    const int show = pce_GetOption("controller_light.show");
    if (show == SHOW_CUSTOM) {
        const auto part = [](const char* key) { return pce_GetOption(key) * 255 / 100; };
        return part("controller_light.red") << 16 | part("controller_light.green") << 8 | part("controller_light.blue");
    }
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (show == SHOW_OWN || pouch == nullptr || pouch->maxHp <= 0) {
        return -1;
    }
    return show == SHOW_HP ? GetHpColour(*pouch) : GetPartnerColour(*pouch);
}

}  // namespace controller_light
}  // namespace pce

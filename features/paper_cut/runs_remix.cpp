// The names in Remix's texts (port/remix_game.h). Its settings, presets, codes and words are Paper Cut's own code.
#include <stddef.h>

#include <string>

#include "field_numbers.h"
#include "mode_kit/kit.h"
#include "port/remix2.h"
#include "port/remix_game.h"

extern "C" {

const char* portRemix2GameItemName(int i) {
    static const char* const ITEMS[PORT_RX_CHECK_ITEMS] = {
        "ITEM_USE_KINOKO",         "ITEM_USE_SUPER_KINOKO",      "ITEM_USE_ULTRA_KINOKO",    "ITEM_USE_HONEY_SYRUP",
        "ITEM_USE_MAPLE_SYRUP",    "ITEM_USE_FIRE_FLOWER",       "ITEM_USE_KOORINO_IBUKI",   "ITEM_USE_KAMINARI_DOKKAN",
        "ITEM_USE_TERESANO_FUKU",  "ITEM_USE_BIRIBIRI_KINOKO",   "ITEM_USE_POW_BLOCK",       "ITEM_USE_GURUGURU_MEMAWASHI",
        "ITEM_USE_JIWAJIWA_KINOKO", "ITEM_USE_STARPIECE",        "ITEM_KEY_POWERUP",         "ITEM_IMM_COIN",
    };
    // The seed's check shows four at once.
    static std::string s_Names[PORT_RX_CHECK_ITEMS];
    if (i < 0 || i >= PORT_RX_CHECK_ITEMS) {
        return nullptr;
    }
    s_Names[i] = pce::modes::GetItemName(ITEMS[i]);
    return s_Names[i].c_str();
}

// "(Goomba, Koopa Troopa)": five at most.
void portRemix2GameFoes(const char* area, char* out, size_t size) {
    short units[8];
    const int count = portRemix2AreaUnits(area, units, 8);
    std::string names;
    int shown = 0;
    for (int i = 0; i < count && shown < 5; i++) {
        for (const pce::modes::Enemy& enemy : pce::modes::GetEnemies()) {
            if (pce::field::GetEnemyNumber("UNITKIND_ENEMY_" + enemy.kind) == units[i] && !enemy.name.empty()) {
                names += (shown == 0 ? "(" : ", ") + enemy.name;
                shown++;
                break;
            }
        }
    }
    pce::field::Copy(names.empty() ? names : names + ")", out, static_cast<int>(size));
}

}  // extern "C"

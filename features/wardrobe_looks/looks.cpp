// Buttons that set many colours of the Wardrobe at once. They only change Paper Cut's settings for them; features/wardrobe does
// the rest.
#include <random>
#include <string>

#include "framework/kit.h"
#include "port/settings.h"

using namespace pce::features;

namespace {

// Places in the list of colours that all parts have in common.
enum Colour { ORIGINAL, RED, GREEN, YELLOW, PURPLE, WHITE, BLUE, NAVY, SKY_BLUE, PINK, ORANGE, BLACK, GOLD, BROWN };

const char* const PARTS[] = {
    "cosmetic_cap",
    "cosmetic_overalls",
    "cosmetic_partner",
    "cosmetic_hud_hp",
    "cosmetic_hud_fp",
    "cosmetic_hud_sp",
    "cosmetic_koops_shell",
    "cosmetic_koops_hoodie",
    "cosmetic_flurrie_hair",
    "cosmetic_bobbery_body",
    "cosmetic_mowz_mask",
    "cosmetic_vivian",
    "cosmetic_goombella_helmet",
    "cosmetic_flurrie_dress",
    "cosmetic_bobbery_fuse",
    "cosmetic_vivian_hat",
    "cosmetic_vivian_hair",
    "cosmetic_mowz_cape",
    "cosmetic_hud_menu",
    "cosmetic_luigi_cap",
    "cosmetic_luigi_overalls",
    "cosmetic_peach_dress",
    "cosmetic_peach_crown",
    "cosmetic_peach_hair",
    "cosmetic_peach_gloves",
    "cosmetic_peach_earrings",
    "cosmetic_peach_shoes",
    "cosmetic_bowser_shell",
    "cosmetic_bowser_hair",
    "cosmetic_bowser_skin",
    "cosmetic_bowser_spikes",
    "cosmetic_bowser_bracelets",
    "cosmetic_flurrie_jewelry",
};
const char* const OUTLINES[] = {
    "cosmetic_mario_outline",
    "cosmetic_luigi_outline",
    "cosmetic_peach_outline",
    "cosmetic_bowser_outline",
    "cosmetic_goombella_outline",
    "cosmetic_koops_outline",
    "cosmetic_flurrie_outline",
    "cosmetic_vivian_outline",
    "cosmetic_bobbery_outline",
    "cosmetic_mowz_outline",
    "cosmetic_yoshi_outline",
};

void Set(const char* key, int value) { portSettingsSetKey(key, std::to_string(value).c_str()); }

void Dress(Colour cap, Colour overalls) {
    Set("cosmetic_cap", cap);
    Set("cosmetic_overalls", overalls);
    portSettingsSave();
}

/** All parts at random, or all as in the game. The lines round the characters follow the parts either way. */
void SetAll(bool isRandom) {
    static std::mt19937 s_Random{std::random_device{}()};
    for (const char* part : PARTS) {
        Set(part, isRandom ? std::uniform_int_distribution<int>(RED, BROWN)(s_Random) : ORIGINAL);
    }
    for (const char* outline : OUTLINES) {
        portSettingsExtraToDefault(outline);
    }
    portSettingsSave();
}

OnButton s_Luigi("wardrobe_looks.luigi", [] { Dress(GREEN, NAVY); });
OnButton s_Wario("wardrobe_looks.wario", [] { Dress(YELLOW, PURPLE); });
OnButton s_Waluigi("wardrobe_looks.waluigi", [] { Dress(PURPLE, BLACK); });
OnButton s_FireMario("wardrobe_looks.fire_mario", [] { Dress(WHITE, RED); });
OnButton s_IceMario("wardrobe_looks.ice_mario", [] { Dress(SKY_BLUE, RED); });
OnButton s_ShadowMario("wardrobe_looks.shadow_mario", [] { Dress(BLACK, BLACK); });
OnButton s_GoldMario("wardrobe_looks.gold_mario", [] { Dress(GOLD, WHITE); });
OnButton s_Peach("wardrobe_looks.peach", [] { Dress(PINK, GOLD); });
OnButton s_Mario("wardrobe_looks.mario", [] { Dress(ORIGINAL, ORIGINAL); });
OnButton s_All("wardrobe_looks.random", [] { SetAll(true); });
OnButton s_Reset("wardrobe_looks.reset", [] {
    Set("hud_theme", 0);
    Set("costume", 0);
    SetAll(false);
});

}  // namespace

// The original's names of the places that this game calls otherwise, in the banner, on the maps and in the Tattle Log: they all ask
// for the same texts. Which places those are shows in comparing them with the names of old.
#include <stdio.h>

#include <map>
#include <string>

#include "encore/original_rules.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "nn/settings/settings_Language.h"
#include "port/place_names_core.h"
#include "shared/shared.h"
#include "script/game.h"

namespace {

const s32 FRAMES_BETWEEN = 30;  // the texts are there anew after a chapter's were loaded or the language changed

pce::features::EachFrame s_Frame([] {
    static std::map<std::string, std::u16string> s_Own;
    static s32 s_Wait = 0;
    const bool isOn = pce_IsOriginal(PCE_ORIGINAL_PLACE_NAMES);
    if (!pce::features::IsInGame() || (!isOn && s_Own.empty()) || (isOn && ++s_Wait < FRAMES_BETWEEN)) {
        return;
    }
    s_Wait = 0;
    if (!isOn) {
        for (const auto& name : s_Own) {
            pce::features::SetText(name.first, name.second);
        }
        s_Own.clear();
        return;
    }
    if (sys::g_Language != nn::settings::Language_AmericanEnglish && sys::g_Language != nn::settings::Language_BritishEnglish) {
        return;
    }
    for (const PortPlaceName& place : portPlaceNames) {
        const std::string label = "menu_monosiri_" + std::string(place.code);
        // The original has one name for the town and its arena, and here the arena's own is this label's.
        if (label == "menu_monosiri_tou" || s_Own.count(label) != 0) {
            continue;
        }
        const std::u16string name = pce::hud::GetGameText(label.c_str());
        const std::string english = pce::shared::ToUtf8(name);
        if (!english.empty() && english != label && english != place.english) {
            s_Own[label] = name;
            fprintf(stderr, "[original] %s is called %s\n", english.c_str(), place.english);
            pce::features::SetText(label, pce::features::ToWide(place.english));
        }
    }
});

}  // namespace

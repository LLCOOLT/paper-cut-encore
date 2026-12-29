// "Mail": the shop on Rogueport's plaza has another of Luigi's books. (Of the Contact Lens and of the badges the shops write letters of
// their own in this game.)
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "port/labs.h"
#include "port/settings.h"
#include "pouch/switch.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "story_extras/people.h"

namespace {

using namespace pce;

const char SEEN[] = "GSW_PCE_SHOP_STOCK";  // ours, in the save: how many books the shop had at the last look, plus one

/** From when on the shop on the plaza has one book more, as its map says. */
const char* const BOOKS[] = {"STG4_15_05", "STG5_43", "STG6_54", "STG7_20", "STG8_16"};

features::EachFrame s_Frame([] {
    static int s_Wait = 0;
    if (++s_Wait < 30) {  // once a second
        return;
    }
    s_Wait = 0;
    const int* const value = portSettingsFind("shop_plus");
    if (value == nullptr || *value == 0 || !portLabOn("shop_plus") || !features::IsInGame() || !features::IsFieldFree() ||
        features::IsModeOn() || pouch::g_Switch == nullptr) {
        return;
    }
    s32 stock = 1;
    for (const char* event : BOOKS) {
        stock += people::IsStoryAt(event);
    }
    const s32 last = pouch::g_Switch->getGsw(SEEN);
    if (last == stock) {
        return;
    }
    pouch::g_Switch->setGsw(SEEN, stock);
    // Nothing new: the first look at this file. The books are sold only once the shop has no more to do with the Contact Lens.
    if (last == 0 || stock < last || !pouch::g_Switch->getGswf("GSWF_GOR_01_NANCY_CONTACT")) {
        return;
    }
    modes::ShowNotice(modes::GetText("SHOPPING_NEW_STOCK"));
    snd::se::Play("", "SE_CMN_Mail_Reception", snd::Fade(0.0f), 0.0f, 1.0f);
});

}  // namespace

// The original without the small helps of this game: in the mailbox, the shops, the menus and the level-up screen.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <set>
#include <string>

#include "../add_on/scriptarray/scriptarray.h"
#include "angelscript.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/original_comforts.h"
#include "framework/kit.h"
#include "framework/scripts.h"
#include "gfx/lct/locator.h"
#include "original_calls.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wld/btl/constants.h"
#include "wld/fld/manager.h"

using namespace wld;
using pce::original::Call;
using pce::original::OnCall;

namespace {

// --- Battles: nobody waits for the Star Power that comes in; the level-up screen is for the stick ---

OnCall s_StarWait(PCE_ORIGINAL_STAR_WAIT, "btl::ui::IsStatusWindowAPRecoveryOn", [](const Call& call) { return call.answer(false); });

OnCall s_LevelUp(PCE_ORIGINAL_LEVEL_UP, "btl::PadCHeckTrigger", [](const Call& call) {
    const s32 PAD = btl::BTLPAD_PAD_UP | btl::BTLPAD_PAD_DOWN | btl::BTLPAD_PAD_LEFT | btl::BTLPAD_PAD_RIGHT;
    const s32 STICK = btl::BTLPAD_STICK_UP | btl::BTLPAD_STICK_DOWN | btl::BTLPAD_STICK_LEFT | btl::BTLPAD_STICK_RIGHT;
    const s32 asked = call.get<s32>(1);
    if (strcmp(call.getCallerSpace(), "btl_win") == 0 || strstr(call.getCaller(), "lvup") != nullptr || strstr(call.getCaller(), "btl_win") != nullptr) {
        if ((asked & PAD) != 0 && (asked & STICK) != 0) {
            call.set(1, asked & ~PAD);
        }
    }
    return PCE_CALL_RUN;
});

/** The Spring Jump: nothing is heard before Mario comes down. */
OnCall s_SpringCue(PCE_ORIGINAL_SPRING_CUE, "btl::unit::PlaySE", [](const Call& call) {
    static const as::string& s_Nothing = *new as::string("");
    if (strcmp(call.getText(1), "SE_BTL_MAR_Bellows_Fall") == 0) {
        call.set(1, &s_Nothing);
    }
    return PCE_CALL_RUN;
});

/** Nobody carries a partner off the stage who can't move, when Mario strikes all of it. */
pce_CallAnswer LeaveOut(const Call&) { return PCE_CALL_LEAVE_OUT; }
OnCall s_CarryOut(PCE_ORIGINAL_STAGEHANDS, "btl::audience::PartyCarryOut", LeaveOut);
OnCall s_CarryIn(PCE_ORIGINAL_STAGEHANDS, "btl::audience::PartyCarryIn", LeaveOut);

// --- A full bag: what is left out can't be eaten on the spot ---

OnCall s_FullBag(PCE_ORIGINAL_FULL_BAG, "item::IsStatField", [](const Call& call) {
    // (the same question of a dish that somebody asks for has nothing to do with the bag)
    return strcmp(call.getCallerSpace(), "usu_01") == 0 ? PCE_CALL_RUN : call.answer(false);
});

// --- Merluvlee forgets what she has told as soon as Mario has left her ---

std::set<std::string>& GetTold() {
    static std::set<std::string>& s_Told = *new std::set<std::string>;
    return s_Told;
}
std::string& GetToldIn() {
    static std::string& s_Map = *new std::string;
    return s_Map;
}

// --- Shops: no count of the bag, of the shelf and of the points beside the goods ---

const char* const SHOP_PANELS[] = {"Lct_Info_Shop_01", "Lct_Info_Shop_02", "Lct_Info_Shop_03"};

void HideShopPanels() {
    static bool s_IsHidden = false;
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_SHOPS);
    ui::Layer* const layer = isOriginal || s_IsHidden ? ui::g_Manager->findBind("Shop_Normal") : nullptr;
    if (layer == nullptr || layer->m_Parts.empty()) {
        return;
    }
    for (const char* name : SHOP_PANELS) {
        if (gfx::lct::Locator* const panel = layer->findLocator(name)) {
            panel->m_IsEnabled = !isOriginal;
        }
    }
    s_IsHidden = isOriginal;
}

/**
 * Something is sold, and the shopkeeper asks again what Mario wants; this game goes on with the list. Its script does that too when
 * the bag is empty: it is told so, without the line that says so.
 */
enum class Sale { NONE, SOLD, ASKS };
std::atomic<Sale> s_Sale = Sale::NONE;

bool IsSale(const Call& call) { return call.isBy("sell_evt") && strcmp(call.getCallerSpace(), "shop") == 0; }

OnCall s_Sold(PCE_ORIGINAL_SHOPS, "pouch::RemoveItem", [](const Call& call) {
    if (IsSale(call)) {
        const auto& bag = pouch::g_PouchData->haveItems;
        const bool isLast = std::count_if(std::begin(bag), std::end(bag), [](const auto& item) { return item != pouch::ITEM_NULL; }) <= 1;
        s_Sale = isLast ? Sale::NONE : Sale::SOLD;
    }
    return PCE_CALL_RUN;
});
OnCall s_BagAfterSale(PCE_ORIGINAL_SHOPS, "pouch::GetHaveItemCount", [](const Call& call) {
    if (!IsSale(call) || s_Sale != Sale::SOLD) {
        return PCE_CALL_RUN;
    }
    s_Sale = Sale::ASKS;
    return call.answer(0);
});
OnCall s_NothingLeft(PCE_ORIGINAL_SHOPS, "msg::pm2::Print", [](const Call& call) {
    if (!IsSale(call) || s_Sale != Sale::ASKS) {
        return PCE_CALL_RUN;
    }
    s_Sale = Sale::NONE;
    return PCE_CALL_LEAVE_OUT;
});

// --- Zess T. makes no Trial Stew of a Thunder Rage and a Thunder Bolt: only the Japanese release knew that one ---

const char RAGE[] = "ITEM_USE_KAMINARI_DOKKAN", BOLT[] = "ITEM_USE_KAMINARI_GOROGORO", NOTHING[] = "PCE_NO_ITEM";

/** The first thing of that recipe in her script's list, or what stands in its place; null while she isn't there. */
as::string* FindJapaneseRecipe() {
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (!script->m_Built || script->m_Module == nullptr || strstr(script->m_Path, "gor_01_Cooking") == nullptr) {
            continue;
        }
        CScriptArray* recipes = nullptr;
        for (asUINT i = 0; i < script->m_Module->GetGlobalVarCount(); i++) {
            const char* name = nullptr;
            int type = 0;
            if (script->m_Module->GetGlobalVar(i, &name, nullptr, &type) < 0 || name == nullptr || strcmp(name, "cooking_x2") != 0) {
                continue;
            }
            // The address is that of the variable, which is the array itself or a handle to it.
            void* const address = script->m_Module->GetAddressOfGlobalVar(i);
            recipes = address == nullptr || (type & asTYPEID_OBJHANDLE) == 0 ? static_cast<CScriptArray*>(address) : *static_cast<CScriptArray**>(address);
            break;
        }
        for (asUINT i = 0; recipes != nullptr && i < recipes->GetSize(); i++) {
            void* const place = recipes->At(i);
            const bool isHandle = (recipes->GetElementTypeId() & asTYPEID_OBJHANDLE) != 0;
            asIScriptObject* const recipe = place != nullptr && isHandle ? *static_cast<asIScriptObject**>(place) : static_cast<asIScriptObject*>(place);
            if (recipe == nullptr || recipe->GetPropertyCount() < 3) {
                continue;
            }
            auto* const first = static_cast<as::string*>(recipe->GetAddressOfProperty(0));
            const auto* const second = static_cast<const as::string*>(recipe->GetAddressOfProperty(1));
            if (strcmp(second->c_str(), BOLT) == 0 && (strcmp(first->c_str(), RAGE) == 0 || strcmp(first->c_str(), NOTHING) == 0)) {
                return first;
            }
        }
    }
    return nullptr;
}

void ChangeRecipe() {
    static int s_Wait = 0;
    static bool s_IsChanged = false;
    if ((!pce_IsOriginal(PCE_ORIGINAL_RECIPES) && !s_IsChanged) || pouch::g_PouchData->mapName != "gor_01" || ++s_Wait % 16 != 0) {
        return;
    }
    if (as::string* const first = FindJapaneseRecipe()) {
        s_IsChanged = pce_IsOriginal(PCE_ORIGINAL_RECIPES);
        const char* const wanted = pce_IsOriginal(PCE_ORIGINAL_RECIPES) ? NOTHING : RAGE;
        if (strcmp(first->c_str(), wanted) != 0) {
            *first = as::string(wanted);
            fprintf(stderr, "[original] the Japanese recipe is %s\n", wanted == RAGE ? "there" : "gone");
        }
    }
}

// --- Mail: the Mailbox SP rings, and Mario stands until it is answered; then the mail is there to read ---

as::ContextHandle& GetRinging() {
    static as::ContextHandle& s_Ringing = *new as::ContextHandle;  // (never deleted: the game may be gone first)
    return s_Ringing;
}
std::string& GetMail() {
    static std::string& s_Mail = *new std::string;
    return s_Mail;
}

void OpenMail() {
    if (!GetMail().empty() && GetRinging().get() == nullptr && pce::features::IsFieldFree()) {
        ui::g_Manager->openItemMenu(as::string(GetMail().c_str()));
        GetMail().clear();
    }
}

pce::features::EachFrame s_Frame([] {
    if (pouch::g_PouchData == nullptr || ui::g_Manager == nullptr) {
        return;
    }
    HideShopPanels();
    ChangeRecipe();
    OpenMail();
    if (!GetTold().empty() && pouch::g_PouchData->mapName != GetToldIn().c_str()) {
        for (const std::string& flag : GetTold()) {
            pouch::g_Switch->setGswf(flag.c_str(), false);
        }
        GetTold().clear();
    }
});

}  // namespace

void pce_NoteTold(const char* label) {
    if (pce_IsOriginal(PCE_ORIGINAL_HINTS_AGAIN)) {
        GetTold().insert(std::string("GF_MSG_") + label);
        GetToldIn() = pouch::g_PouchData->mapName.c_str();
    }
}

bool pce_StopsForMail(const char* id) {
    if (!pce_IsOriginal(PCE_ORIGINAL_MAIL) || GetRinging().get() != nullptr) {
        return false;
    }
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;
    if (s_Script.get() == nullptr) {
        s_Script = pce::features::LoadScript("paper_cut/original_mail.as");
    }
    if (s_Script.get() == nullptr) {
        return false;
    }
    GetRinging() = as::g_Manager->createNamedContext("original_mail", s_Script, "void original_mail::Ring()", 0, 0, as::CONTEXT_MAIN_THREAD);
    if (GetRinging().get() == nullptr) {
        return false;
    }
    GetMail() = id;
    fprintf(stderr, "[original] the mail %s rings\n", id);
    return true;
}

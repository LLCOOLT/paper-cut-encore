// The badge folder in Rogueport's plaza, and what the options of this folder do.
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "framework/mode.h"
#include "framework/scripts.h"
#include "framework/settings.h"
#include "directors_cut/directors_cut.h"
#include "items.h"
#include "pages/pages.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace new_items {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

const char MERCHANT[] = "new_items_merchant";

as::ScriptHandle s_Script;

bool IsStallOn() { return pce_GetOption("new_items.folding") != 0 && pce_GetOption("new_items.stall") != 0; }

void Buy(const std::string& id) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 price = GetRow(id)->price;
    const char* answer = "NEW_ITEMS_SHOP_THANKS";
    if (pouch->coin < price) {
        answer = "NEW_ITEMS_SHOP_POOR";
    } else if (!pouch::AddItem(id.c_str())) {
        answer = "NEW_ITEMS_SHOP_FULL";
    } else {
        pouch->coin -= static_cast<s16>(price);
    }
    pages::Close();
    pages::OpenText(GetText(answer));
}

void OpenShop() {
    Page page;
    page.text = [] { return Format("NEW_ITEMS_SHOP_TEXT", {Number(pouch::g_PouchData->coin)}); };
    page.rows = [] {
        std::vector<Row> rows;
        for (const std::string& id : GetStock()) {
            rows.push_back({Format("NEW_ITEMS_SHOP_ROW", {GetName(id), Number(GetRow(id)->price)}), [id] {
                Page badge;
                badge.text = [id] {
                    const wld::fld::data::ItemData* row = GetRow(id);
                    return Format("NEW_ITEMS_SHOP_BADGE", {GetName(id), Number(row->needBp), GetText(row->contentsLabel), Number(row->price)});
                };
                badge.rows = [id] { return std::vector<Row>{{GetText("NEW_ITEMS_SHOP_BUY"), [id] { Buy(id); }}}; };
                pages::Open(badge);
            }});
        }
        return rows;
    };
    pages::Open(page);
}

/** Opens what the merchant says and offers. */
void OpenStall() {
    as::Context::current()->done();
    pages::CloseAll();
    Page page;
    page.text = [] {
        // The cut badges do one thing each, so what he says of the others isn't true of them.
        const bool hasOnlyCut = !GetStock().empty() && GetStock().size() == directors_cut::GetStock().size();
        return GetText(IsStallOn() ? "NEW_ITEMS_STALL_TEXT" : hasOnlyCut ? "DIRECTORS_CUT_STALL_TEXT" : "NEW_ITEMS_STALL_SHOP_TEXT");
    };
    page.rows = [] {
        std::vector<Row> rows;
        if (!GetStock().empty()) {
            rows.push_back({GetText("NEW_ITEMS_STALL_BUY"), OpenShop});
        }
        if (IsStallOn()) {
            rows.push_back({GetText("NEW_ITEMS_STALL_FOLD"), OpenFolding});
        }
        return rows;
    };
    pages::Open(page);
}

as::RegisterNamespace s_Namespace("new_items");
as::RegisterGlobalFunction s_OpenStall("new_items", asFUNCTION(OpenStall), "void OpenStall()");

/** The merchant is there from chapter 1 on, while he has something to do. */
void UpdateMerchant() {
    if (features::IsModeOn() || !(pouch::g_PouchData->mapName == "gor_01") || !pages::IsFieldFree()) {
        return;
    }
    wld::fld::npc::Npc* merchant = wld::fld::g_Manager->m_NpcManager->find(MERCHANT);
    if (merchant != nullptr || (!IsStallOn() && GetStock().empty()) || !pouch::GswEvent().CompareLE(as::string("STG1_00"))) {
        // One who has nothing left to do stays until the player leaves the place.
        return;
    }
    if (s_Script.get() == nullptr) {
        static bool s_IsTried = false;
        if (s_IsTried) {
            return;
        }
        s_IsTried = true;
        s_Script = features::LoadScript("new_items/merchant.as");
    }
    static as::ContextHandle s_Context;
    const as::Context* context = s_Context.get();
    if (s_Script.get() != nullptr && (context == nullptr || context->m_State != as::Context::STATE_RUNNING)) {
        s_Context = as::g_Manager->createNamedContext("new_items", s_Script, "void new_items::Enter()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

void Update() {
    static bool s_HasTexts = false;
    if (!s_HasTexts) {
        s_HasTexts = true;
        WriteTexts();
        directors_cut::WriteTexts();
    }
    TakeMadeBadges();
    WriteFoldedTexts();
    WriteMenuTexts();
    UpdateMerchant();
}
pages::RegisterFrame s_Update(Update);

}  // namespace
}  // namespace new_items
}  // namespace pce

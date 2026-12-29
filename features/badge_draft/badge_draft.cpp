// The badge draft: when a chapter begins, Mario chooses one of three badges as soon as he can walk. Which three depends on
// the remix seed and the chapter, so that the same seed offers the same ones.
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "story_events/story_events.h"
#include "encore/open_world.h"
#include "adventure_core/core.h"
#include "adventure_core/list.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/register.h"
#include "directors_cut/directors_cut.h"
#include "encore/items.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "port/remix2.h"
#include "pouch/pouch.h"
#include "remix/remix.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace {

using namespace pce;
using namespace pce::adventure;
using wld::fld::item::ItemData;

// The file's record: the chapter whose draft is still to come, 0 for none.
const char DUE[] = "DRAFT_CHAPTER";

const size_t CHOICES = 3;

std::vector<const ItemData*> s_Badges;
size_t s_Chosen = 0;
bool s_IsTaken = false;
as::ScriptHandle s_Script;

/** A badge that costs BP and has a place in the list of badges: Triple Dip has none, and nobody ever gets it. */
bool IsDraftable(const ItemData& item) {
    return wld::fld::item::GetItemType(&item) == wld::fld::item::ITEM_TYPE_BADGE && item.needBp > 0 && item.price > 0 && item.kindOrder >= 0 &&
           !GetGameText(item.labelName).empty();
}

void Draw(s32 chapter) {
    std::vector<const ItemData*> badges;
    for (const ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        // The new badges would change what a seed gives, and most players don't have them on.
        const bool isCut = directors_cut::IsOffered(item->id);
        if (isCut || (IsDraftable(*item) && !pce_IsNewItem(static_cast<s32>(item - wld::fld::data::GetItemTable())))) {
            badges.push_back(item);
        }
    }
    s_Badges.clear();
    u32 number = remix::Hash(remix::GetSeed(), "badge draft") + static_cast<u32>(chapter);
    while (s_Badges.size() < CHOICES && !badges.empty()) {
        number = remix::Hash(number, "next");
        const size_t place = number % badges.size();
        s_Badges.push_back(badges[place]);
        badges.erase(badges.begin() + static_cast<ptrdiff_t>(place));
    }
}

std::u16string GetText(const char* label) {
    const std::u16string* text = features::FindText(label);
    return text != nullptr ? *text : std::u16string();
}

std::u16string GetName(const ItemData& badge) {
    return GetGameText(badge.labelName) + u" (" + features::ToWide(std::to_string(badge.needBp)) + u" " + GetText("BADGE_DRAFT_BP") + u")";
}

// The functions of badge_draft.as.

bool ShowBadges() {
    as::Context::current()->done();
    if (s_IsTaken || s_Badges.empty()) {
        SetRecord(DUE, 0);
        return false;
    }
    std::vector<std::u16string> rows;
    for (const ItemData* badge : s_Badges) {
        rows.push_back(GetName(*badge));
    }
    SetListText("BADGE_DRAFT_LIST", GetText("BADGE_DRAFT_CHOOSE"), rows, static_cast<s32>(s_Chosen));
    return true;
}

void ShowBadge(s32 choice) {
    as::Context::current()->done();
    s_Chosen = std::min(static_cast<size_t>(std::max(choice, 0)), s_Badges.size() - 1);
    const ItemData& badge = *s_Badges[s_Chosen];
    SetListText("BADGE_DRAFT_ONE", GetName(badge) + u"\n" + GetGameText(badge.contentsLabel), {GetText("BADGE_DRAFT_TAKE"), GetText("BADGE_DRAFT_BACK")}, 0);
}

void Answer(s32 choice) {
    as::Context::current()->done();
    if (choice == 0) {
        s_IsTaken = true;
        pouch::g_PouchData->getItem(s_Badges[s_Chosen]->id);
        fprintf(stderr, "[adventure] badge draft: %s\n", s_Badges[s_Chosen]->id);
    }
}

as::RegisterNamespace s_Namespace("badge_draft");
as::RegisterGlobalFunction s_ShowBadges("badge_draft", asFUNCTION(ShowBadges), "bool ShowBadges()");
as::RegisterGlobalFunction s_ShowBadge("badge_draft", asFUNCTION(ShowBadge), "void ShowBadge(int choice)");
as::RegisterGlobalFunction s_Answer("badge_draft", asFUNCTION(Answer), "void Answer(int choice)");

void Update() {
    static s32 s_Chapter = -1;  // as last seen in this file
    if (!IsOwnFile()) {
        s_Chapter = -1;
        return;
    }
    const bool isOn = portRemix2Draft() != 0;
    // In an open world the chapters are done in any order: each one done brings the next draft.
    const s32 chapter = pce_IsOpenWorld() ? story_events::CountChapters() + 1 : GetChapter();
    if (isOn && s_Chapter >= 0 && chapter == s_Chapter + 1 && chapter <= 8) {
        SetRecord(DUE, chapter);
    }
    s_Chapter = chapter;
    if (!isOn) {
        SetRecord(DUE, 0);  // else turning the option on much later would bring an old chapter's draft
    }
    // Not while Peach or Bowser is played.
    if (!isOn || GetRecord(DUE) == 0 || pouch::g_PouchData->side != 0 || !IsFieldFree()) {
        return;
    }
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("badge_draft/badge_draft.as");
    }
    if (s_Script.get() == nullptr) {
        SetRecord(DUE, 0);
        return;
    }
    if (StartTalk(s_Script, "void badge_draft::main()")) {
        Draw(GetRecord(DUE));
        s_Chosen = 0;
        s_IsTaken = false;
    }
}
FrameFunction s_Update(Update);

}  // namespace

#include "encore/open_world.h"
#include "core.h"

#include <stdio.h>
#include <string.h>

#include <deque>
#include <random>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "encore/adventure.h"
#include "encore/steady.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "framework/scripts.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/field_game.h"
#include "pce/testing.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/ui/ui_caption.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

namespace pce {
namespace adventure {
namespace {

std::vector<void (*)()>& GetFunctions() {
    static std::vector<void (*)()> s_Functions;
    return s_Functions;
}

struct Notice {
    std::string label;
    std::u16string name;
    s32 number;
};
std::deque<Notice> s_Notices;
as::ScriptHandle s_Script;
as::ContextHandle s_Context;

void Replace(std::u16string* text, const std::u16string& from, const std::u16string& to) {
    for (size_t at = 0; (at = text->find(from, at)) != std::u16string::npos; at += to.size()) {
        text->replace(at, from.size(), to);
    }
}

/** For notice.as: puts the next notice into the text ADVENTURE_CORE_NOTICE. False: there is none. */
bool TakeNotice() {
    as::Context::current()->done();
    if (s_Notices.empty()) {
        return false;
    }
    const Notice notice = s_Notices.front();
    s_Notices.pop_front();
    const std::u16string* found = features::FindText(notice.label.c_str());
    std::u16string text = found != nullptr ? *found : features::ToWide(notice.label);
    Replace(&text, u"{name}", notice.name);
    Replace(&text, u"{number}", features::ToWide(std::to_string(notice.number)));
    features::SetText("ADVENTURE_CORE_NOTICE", text);
    fprintf(stderr, "[adventure] notice %s %d\n", notice.label.c_str(), notice.number);
    return true;
}

as::RegisterNamespace s_Namespace("adventure");
as::RegisterGlobalFunction s_TakeNotice("adventure", asFUNCTION(TakeNotice), "bool TakeNotice()");

void ShowNotices() {
    if (s_Notices.empty() || !IsFieldFree()) {
        return;
    }
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("adventure_core/notice.as");
    }
    if (s_Script.get() == nullptr) {
        s_Notices.clear();
        return;
    }
    StartTalk(s_Script, "void adventure_notice::main()");
}

}  // namespace

FrameFunction::FrameFunction(void (*function)(), const char* file) {
    if (features::IsReadyFile(file)) {
        GetFunctions().push_back(function);
    }
}

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr && pouch::g_PouchData != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

bool IsFieldFree() {
    const wld::fld::StateManager* states = IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    if (states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN ||
        wld::fld::g_Manager->isBattle() || wld::fld::player::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<wld::fld::player::Player&>(chr).isFree();
    }
    return false;
}

bool IsInBattle() { return IsInGame() && wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active; }

bool IsLesson() {
    using namespace wld::btl;
    const u32 lessons = BATTLEFLAG_LECTURE_ATTACK_AUDIENCE | BATTLEFLAG_LECTURE_JUMP | BATTLEFLAG_LECTURE_HAMMER | BATTLEFLAG_LECTURE_SAC |
                        BATTLEFLAG_LECTURE_FREE | BATTLEFLAG_LECTURE_ETERNAL | BATTLEFLAG_BADGE_SWITCH;
    return g_BattleWork != nullptr && (g_BattleWork->m_BattleFlags & lessons) != 0;
}

bool IsOwnFile() { return IsInGame() && !field::IsTitleDemo() && !features::IsModeOn(); }

s32 GetChapter() {
    if (pce_IsOpenWorld()) {
        return pce_GetOpenChapter();
    }
    // The events are called STG0_00 to STG9_..: the digit is the chapter.
    const char* event = pouch::g_PouchData->gswEvent;
    return strncmp(event, "STG", 3) == 0 && event[3] >= '0' && event[3] <= '9' ? event[3] - '0' : 0;
}

bool StartTalk(const as::ScriptHandle& script, const char* function) {
    const as::Context* context = s_Context.get();
    if ((context != nullptr && context->m_State == as::Context::STATE_RUNNING) || !IsFieldFree()) {
        return false;
    }
    s_Context = as::g_Manager->createNamedContext("adventure", script, function, 0, 0, as::CONTEXT_MAIN_THREAD);
    return true;
}

void ShowNotice(const char* label, const std::u16string& name, s32 number) { s_Notices.push_back({label, name, number}); }

bool ShowBanner(const char* label, bool isGood) {
    namespace ui = wld::btl::ui;
    const wld::btl::BattleWork* work = wld::btl::g_BattleWork;
    ui::UICaption* caption = IsInBattle() && work->m_UIManager != nullptr
                                 ? static_cast<ui::UICaption*>(work->m_UIManager->m_UIs[ui::UI_INDEX_CAPTION].get())
                                 : nullptr;
    if (caption == nullptr || caption->m_State != ui::CAPTION_STATE_READY || caption->m_Step != ui::CAPTION_STEP_NONE) {
        return false;
    }
    if (isGood) {
        caption->startSuccess();
    } else {
        caption->startReceived();
    }
    caption->m_Text = label;
    testing::Say("banner", features::ToWide(label));
    return true;
}

std::u16string GetPartnerName(s32 partner) {
    const char* label = pouch::g_PouchData->getPartyName(partner);
    const u16* text = label != nullptr ? msg::g_Manager->getText(label) : nullptr;
    std::u16string name = text != nullptr ? std::u16string(msg::AsChar16(text)) : std::u16string();
    // (a file whose Yoshi hasn't hatched has no name for him yet)
    return name.empty() && partner == pouch::PARTY_YOSHI ? u"Yoshi" : name;
}

s32 GetRecord(const char* name) { return pouch::g_Switch->getGsw((std::string("PCE_") + name).c_str()); }

void SetRecord(const char* name, s32 value) {
    if (GetRecord(name) != value) {
        pouch::g_Switch->setGsw((std::string("PCE_") + name).c_str(), value);
        fprintf(stderr, "[adventure] record %s = %d\n", name, value);
    }
}

s32 Random(s32 count) {
    static std::mt19937 s_Engine{std::random_device{}()};
    return count > 1 ? static_cast<s32>(pce_GetSeed(s_Engine()) % static_cast<u32>(count)) : 0;
}

}  // namespace adventure
}  // namespace pce

void pce_AdventureFrame() {
    using namespace pce::adventure;
    for (void (*function)() : GetFunctions()) {
        function();
    }
    if (!IsInGame()) {
        s_Notices.clear();
        return;
    }
    ShowNotices();
}

// Paper Cut's "Second language under the text": shows the page that a message window is at a second time, in another language, in a smaller window at the bottom. The
// other language's text comes from the message files that the game has for it, found by the message's label.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../framework/package.h"
#include "../paper_cut/comfort_setting.h"
#include "../shared/shared.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "msg/message_file.h"
#include "msg/tag.h"
#include "port/dual_text.h"
#include "port/labs.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace second_language {
namespace {

// The folders of the message files, in the order of the setting's choices (port/dual_text.h). Only languages in Latin
// letters: the game loads the font of its own language, and the Japanese letters are not in the others, nor are
// the Korean and Chinese ones.
const char* const FOLDERS[PORT_DUAL_TEXT_REMAKE_COUNT] = {nullptr,     "US_English_Final", nullptr,      "EU_German",
                                                          "EU_French", "EU_Spanish",       "EU_Italian", "EU_Dutch"};
const paper_cut::Setting s_Choice("second_text");
const char LABEL[] = "SECOND_LANGUAGE_PAGE";

int s_Language = 0;
// The other language's file for each file the game has loaded; null when there is none.
std::map<std::string, msg::MessageFile*> s_Files;

struct Shown {
    std::string label;
    size_t page = 0;
    bool operator==(const Shown& other) const { return label == other.label && page == other.page; }
};
Shown s_Shown;  // what the second window says; no label when there is none
msg::Handle<msg::Message> s_Window;

void CloseWindow() {
    if (msg::Message* window = s_Window.get()) {
        window->m_StopOnFinish = true;
        window->close();
    }
    s_Window = msg::Handle<msg::Message>();
    s_Shown = Shown();
}

/** Loads the files of the other language that belong to those the game has now, and gives the others back. */
void UpdateFiles() {
    std::set<std::string> wanted;
    if (s_Language != 0) {
        for (const msg::Manager::FileEntry& entry : msg::g_Manager->m_Files) {
            wanted.insert(entry.first->m_Name);
        }
    }
    for (auto it = s_Files.begin(); it != s_Files.end();) {
        if (wanted.count(it->first) == 0) {
            if (it->second != nullptr) {
                it->second->m_Manager->release(it->second);
            }
            it = s_Files.erase(it);
        } else {
            ++it;
        }
    }
    for (const std::string& name : wanted) {
        if (s_Files.count(name) == 0) {
            const std::string path = std::string("contents:/msg/") + FOLDERS[s_Language] + "/" + name + ".msbt";
            s_Files[name] = fs::g_Manager->exists(path.c_str()) ? fs::g_Manager->open<msg::MessageFile>(path.c_str(), &fs::g_Memory) : nullptr;
        }
    }
}

/** The pages of a text without its tags. */
std::vector<std::u16string> SplitPages(const u16* text, size_t count) {
    std::vector<std::u16string> pages(1);
    for (size_t i = 0; i < count && text[i] != 0; i++) {
        if (text[i] == LMS_CHAR_TAG && i + 3 < count) {
            if (text[i + 1] == msg::TAG_GROUP_SYSTEM && text[i + 2] == msg::TAG_PAGE_BREAK) {
                pages.emplace_back();
            }
            i += 3 + text[i + 3] / sizeof(u16);
        } else if (text[i] == LMS_CHAR_TAG_END) {
            i += 2;
        } else {
            pages.back().push_back(static_cast<char16_t>(text[i]));
        }
    }
    return pages;
}

/** The pages of the label in the other language; none when it has no such text (yet). */
std::vector<std::u16string> FindPages(const char* label) {
    for (const auto& entry : s_Files) {
        const msg::MessageFile* file = entry.second;
        if (file != nullptr && file->isFlag(fs::File::FLAG_READY)) {
            const s32 index = LMS_GetTextIndexByLabel(file->m_Binary, label);
            if (index >= 0) {
                return SplitPages(static_cast<const u16*>(LMS_GetTextByLabel(file->m_Binary, label)),
                                  LMS_GetTextSize(file->m_Binary, index) / sizeof(u16));
            }
        }
    }
    return {};
}

/** Whether the window shows text. The states of turning a page come after those of closing. */
bool IsOpen(const msg::Message& message) {
    return !message.m_Stopped && message.m_State >= msg::Message::STATE_OPEN &&
           (message.m_State < msg::Message::STATE_CLOSE || message.m_State > msg::Message::STATE_FINISH);
}

/** The message the player reads: the newest open one that isn't a remark in passing. */
const msg::Message* FindMessage() {
    const msg::Message* found = nullptr;
    for (const msg::Message& message : msg::g_Manager->m_Messages) {
        if (IsOpen(message) && strcmp(message.m_Label, LABEL) != 0 && !message.isSmallTalk()) {
            found = &message;
        }
    }
    return found;
}

/** The page the message is at: the page breaks before the first letter it shows. */
size_t GetPage(const msg::Message& message) {
    const size_t top = std::max(message.m_PageTop, 0);
    return SplitPages(message.m_Text, std::min(top, sizeof(message.m_Text) / sizeof(message.m_Text[0]))).size() - 1;
}

void OpenWindow(const std::u16string& text) {
    features::SetText(LABEL, text);
    msg::MessageParam param = {};
    param.clipScroll = true;
    param.label = LABEL;
    param.scene = g_Wld->m_GfxObj->m_Scenes[0].m_SceneObj2d;
    msg::Message* window = new msg::Message(msg::g_Manager, param);
    msg::g_Manager->m_Messages.push_back(*window);
    // Unproven: the place and the size. The picture is 1920 x 1080 with 0 in the middle, going by the places that the
    // scripts give their windows, and most balloons are in its upper half.
    window->m_Follow = false;
    window->setPos(0.0f, -400.0f);
    window->m_Pos.set_z(-5.0f);
    window->m_PosZSet = true;
    window->setScale(math::Vec3(0.7f, 0.7f, 1.0f));
    window->m_Toge.m_Visible = false;
    window->m_Star.m_KeyWaitDisabled = true;
    window->m_PrintAtOnce = true;
    window->m_PrintSpeed = 0;
    window->m_VoiceDisabled = true;
    for (std::string* sound : {&window->m_OpenSE, &window->m_CloseSE, &window->m_PageSE, &window->m_PageLastSE}) {
        sound->clear();
    }
    window->m_OpenRequest = true;
    s_Window = msg::Handle<msg::Message>(window);
}

void Update() {
    if (msg::g_Manager == nullptr || g_Wld == nullptr) {
        return;
    }
    const int chosen = portLabOn("second_text") ? s_Choice.Get() : PORT_DUAL_TEXT_OFF;
    const int language = FOLDERS[chosen] != nullptr ? chosen : PORT_DUAL_TEXT_OFF;
    if (language != s_Language) {
        CloseWindow();
        s_Language = 0;
        UpdateFiles();
        s_Language = language;
    }
    if (language == 0) {
        return;
    }
    UpdateFiles();
    const msg::Message* message = shared::IsInGame() ? FindMessage() : nullptr;
    if (message == nullptr) {
        if (!s_Shown.label.empty()) {
            CloseWindow();
        }
        return;
    }
    const Shown now = {message->m_Label, GetPage(*message)};
    if (now == s_Shown) {
        return;
    }
    CloseWindow();
    s_Shown = now;
    const std::vector<std::u16string> pages = FindPages(message->m_Label);
    // A translation may have fewer pages; then the last one stays.
    const std::u16string text = pages.empty() ? u"" : pages[std::min(now.page, pages.size() - 1)];
    if (text.find_first_not_of(u" \n") != std::u16string::npos) {
        OpenWindow(text);
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace second_language
}  // namespace pce

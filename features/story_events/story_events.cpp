#include "story_events.h"

#include <string>

#include "encore/open_world.h"
#include "pcc/story_events.h"
#include "port/open_world.h"
#include "pouch/pouch.h"

s32 story_events::GetNumber(const char* name) {
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (std::string(name) == event.name) {
            return event.number;
        }
    }
    return 100000;
}

s32 story_events::GetNow() {
    static std::string s_Name;
    static s32 s_Number = 0;
    if (pouch::g_PouchData == nullptr) {
        return 0;
    }
    if (s_Name == pouch::g_PouchData->gswEvent) {
        return s_Number;
    }
    s_Name = pouch::g_PouchData->gswEvent;
    // This version has two events more than the GameCube version. Each counts as the one before it, whose name is a part
    // of its own.
    std::string name = s_Name;
    s_Number = 0;
    while (!name.empty()) {
        const s32 number = GetNumber(name.c_str());
        if (number < 100000) {
            s_Number = number;
            break;
        }
        const size_t end = name.find_last_of('_');
        name.resize(end == std::string::npos ? 0 : end);
    }
    return s_Number;
}

s32 story_events::GetHere() {
    return pouch::g_PouchData != nullptr && pce_IsOpenWorld() ? portOpenChapterStory(pce_GetOpenChapter()) : GetNow();
}

bool story_events::IsAtOrPast(const char* name) {
    return pouch::g_PouchData != nullptr && pce_IsOpenWorld() ? portStoryReached(GetNumber(name)) != 0 : GetNow() >= GetNumber(name);
}

s32 story_events::CountChapters() {
    static const s32 ENDS[] = {70, 126, 177, 229, 281, 351, 381, 402};
    const bool isOpen = pouch::g_PouchData != nullptr && pce_IsOpenWorld();
    s32 count = 0;
    for (s32 i = 0; i < 8; i++) {
        count += (isOpen ? portOpenChapterStory(i + 1) : GetNow()) >= ENDS[i] ? 1 : 0;
    }
    return count;
}

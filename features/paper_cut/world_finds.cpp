// The finds of a seed of Paper Cut's randomizer (port/rando_seeds.h): a notice in the colour of what a find is worth, and the
// list of the seeds that were played.
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <deque>
#include <iterator>
#include <string>

#include "encore/features.h"
#include "field_game.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "nn/os/os_Tick.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/open_world.h"
#include "port/rando_seeds.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "randomizer/places.h"
#include "shared/shared.h"
#include "story_events/story_events.h"
#include "world_places.h"

namespace {

using namespace pce;

// As in Paper Cut: how often it looks for finds and notes the seed, and how long a line stays.
const int LOOK_FRAMES = 20, SEED_FRAMES = 300, FILLER_FRAMES = 150, OTHER_FRAMES = 270;
const int MOST_AT_ONCE = 4;  // more come from another save, not from the play
const size_t MOST_NOTICES = 6;

const char* const WORDS[] = {"Filler", "Useful", "Needed to win", "Trap"};
/** Archipelago's colours, so pale that the ink on them stays readable. */
const unsigned TINTS[] = {0xcff5f5ff, 0xd2deffff, 0xe2d2ffff, 0xffd6ccff};

struct Notice {
    int kind;
    std::string text;
};
std::deque<Notice> s_Notices;
int s_Age = 0;

void Queue(int kind, const std::string& name) {
    if (kind >= 0 && kind < static_cast<int>(std::size(WORDS)) && s_Notices.size() < MOST_NOTICES && !name.empty()) {
        s_Notices.push_back({kind, std::string(portTrGame(WORDS[kind])) + "\n" + portUiGameTextMade(name.c_str())});
    }
}

void ShowNotices() {
    if (s_Notices.empty()) {
        return;
    }
    const Notice& notice = s_Notices.front();
    const int last = notice.kind == PORT_RANDO_FILLER ? FILLER_FRAMES : OTHER_FRAMES;  // (there is a lot of filler)
    if (!features::IsFieldFree()) {
        if (s_Age == 0) {
            return;  // after the game's own window about the item, never over it
        }
        s_Age = last;  // a menu or a scene over it: on to the next
    }
    if (++s_Age > last) {
        s_Notices.pop_front();
        s_Age = 0;
        return;
    }
    portUiPostNoticeTint("rando-find", PORT_UI_AT_TOP, PORT_UI_TITLED | (s_Age == 1 ? PORT_UI_SOUND : 0), TINTS[notice.kind],
                         notice.text.c_str());
}

void LookForFinds() {
    long long items[8];
    int kinds[8];
    const int count = portRandoNewFinds(items, kinds, 8);
    for (int i = 0; count <= MOST_AT_ONCE && i < count && portRandoImportanceOn(); i++) {
        const int number = portRandoGameItem(items[i]);
        const char* const item = number > 0 ? paper_cut::FindSeedItemName(number) : nullptr;
        Queue(kinds[i], item != nullptr ? shared::ToUtf8(randomizer::GetItemName(item)) : portRandoItemApName(items[i]));
        portDiscoverUsed("rando_importance");
    }
}

void NoteSeed() {
    PortRandoPlayed played = {};
    const char* const link = portRandoPlayedLink(&played.open);
    if (link == nullptr || link[0] == '\0' || !portLabOn("seeds_played")) {
        return;
    }
    const time_t now = time(nullptr);
    if (const tm* local = localtime(&now)) {
        strftime(played.first, sizeof(played.first), "%Y-%m-%d", local);
    }
    played.last = now;
    snprintf(played.link, sizeof(played.link), "%s", link);
    played.slot = field::GetSlot() + 1;
    played.chapters = story_events::CountChapters();
    played.stars = portOpenStarsIn();
    // (not "all eight chapters": an open world's seed can end with fewer)
    played.finished = story_events::IsAtOrPast("STG8_END");
    played.seconds = static_cast<int>(nn::os::ConvertToTimeSpan(nn::os::Tick{pouch::g_PouchData->playTime}).m_NanoSeconds / 1000000000);
    portRandoPlayedNote(&played);
    portDiscoverReady("seeds_played");
    portDiscoverReady("rando_importance");
}

features::EachFrame s_Frame([] {
    static unsigned s_Count = 0;
    if (!features::IsInGame() || !paper_cut::HasSeed()) {
        if (!features::IsInGame()) {
            portRandoFindsForget();  // what a file loaded next has found already isn't new
            s_Notices.clear();
            s_Age = 0;
        }
        return;
    }
    if (features::IsModeOn() || portReplayActive()) {
        return;
    }
    s_Count++;
    if (s_Count % LOOK_FRAMES == 0) {
        LookForFinds();
    }
    if (s_Count % SEED_FRAMES == 0) {
        NoteSeed();
    }
    ShowNotices();
});

}  // namespace

extern "C" {

int portRandoImportanceOn(void) {
    static int* s_IsOn = nullptr;
    if (s_IsOn == nullptr) {
        s_IsOn = portSettingsDeclare("rando_importance", 1, 0, 1);
    }
    return portLabOn("rando_importance") && s_IsOn != nullptr && *s_IsOn != 0 && !portReplayActive() ? 1 : 0;
}

void portRandoImportanceNotice(int kind, const char* name) {
    if (name != nullptr && portRandoImportanceOn()) {
        Queue(kind, name);
    }
}

}  // extern "C"

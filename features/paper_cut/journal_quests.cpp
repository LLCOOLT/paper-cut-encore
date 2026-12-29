// Paper Cut's "Map pins and quests" (port/journal_quests.h) and "where next" (port/journal_hint.h) in the game's Journal: up to
// twelve numbered pins on its map, marks for the Troubles that are held and for the week's treasure, a page with what there is
// to do, and the next step of the story when Y asks for it. The pins are in the save, so each file has its own.
#include "encore/open_world.h"
#include "encore/journal_quests.h"
#include "encore/story.h"

#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "achievements/achievements.h"
#include "adventure_book/book.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "gfx/lct/locator.h"
#include "hud/hud.h"
#include "journal_quests.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/settings_tab.h"
#include "port/labs.h"
#include "port/qol.h"
#include "port/rando_tracker.h"
#include "port/tr.h"
#include "port/troubles_more.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "ui/hud/hud.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"
#include "wld/fld/data/ui_data.h"

namespace {

using namespace pce;
using namespace ui::hud;

const int PIN_COUNT = 12;
const f32 PIN_REACH = 45.0f;                                    // the pin under the glove
const f32 LEFT = -880.0f, RIGHT = 880.0f, LOW = -205.0f, HIGH = 330.0f;  // the map's window, from the picture's middle
const int SAID_FRAMES = 60;

int s_MapFrames = 0, s_SaidFrames = 0, s_HintFrames = 0;
std::u16string s_Said;

/** The map's places as they lie on the screen now, which the pins are kept by: the map scrolls and zooms. */
struct Frame {
    f32 left = 1.0e9f, right = -1.0e9f, low = 1.0e9f, high = -1.0e9f;
    bool isKnown() const { return right > left + 1.0f && high > low + 1.0f; }
};

bool GetAreaPlace(const wld::fld::data::UIMapData* place, hud::Point* at) {
    const ::gfx::lct::Locator* const locator = place != nullptr && place->locator != nullptr ? g_WinModel.m_LogMapWorld.findLocator(place->locator) : nullptr;
    if (locator == nullptr) {
        return false;
    }
    const math::Vec3 world(locator->m_WorldPos);
    *at = {world.get_x(), world.get_y()};
    return true;
}

Frame GetFrame() {
    Frame frame;
    for (s32 i = 0; i < wld::fld::data::AREA_NUM; i++) {
        hud::Point at;
        if (GetAreaPlace(wld::fld::data::GetUIMapData(i), &at)) {
            frame.left = std::min(frame.left, at.x);
            frame.right = std::max(frame.right, at.x);
            frame.low = std::min(frame.low, at.y);
            frame.high = std::max(frame.high, at.y);
        }
    }
    return frame;
}

// A pin is one number in the save: 1, then how far right and how far up it is between the outermost places.
const f32 PARTS = 8192.0f;
std::string GetWord(int pin) { return "GSW_PCE_PIN_" + std::to_string(pin + 1); }

std::vector<int> GetPins() {
    std::vector<int> pins;
    for (int i = 0; i < PIN_COUNT; i++) {
        const int pin = pouch::g_Switch->getGsw(GetWord(i).c_str());
        if (pin != 0) {
            pins.push_back(pin);
        }
    }
    return pins;
}
void SetPins(const std::vector<int>& pins) {
    for (int i = 0; i < PIN_COUNT; i++) {
        pouch::g_Switch->setGsw(GetWord(i).c_str(), i < static_cast<int>(pins.size()) ? pins[i] : 0);
    }
}
hud::Point GetPinPlace(const Frame& frame, int pin) {
    const f32 across = static_cast<f32>(pin >> 15 & 0x7fff) / PARTS - 1.0f, up = static_cast<f32>(pin & 0x7fff) / PARTS - 1.0f;
    return {frame.left + across * (frame.right - frame.left), frame.low + up * (frame.high - frame.low)};
}
int MakePin(const Frame& frame, f32 x, f32 y) {
    const f32 across = std::clamp((x - frame.left) / (frame.right - frame.left), -1.0f, 2.9f);
    const f32 up = std::clamp((y - frame.low) / (frame.high - frame.low), -1.0f, 2.9f);
    return 1 << 30 | static_cast<int>((across + 1.0f) * PARTS) << 15 | static_cast<int>((up + 1.0f) * PARTS);
}

/** The place nearest to a pin, of those that the map shows. */
std::u16string GetPinName(const Frame& frame, int pin) {
    const hud::Point at = GetPinPlace(frame, pin);
    const wld::fld::data::UIMapData* nearest = nullptr;
    f32 least = 0.0f;
    const auto look = [&](const wld::fld::data::UIMapData* place) {
        hud::Point other;
        if (GetAreaPlace(place, &other)) {
            const f32 distance = hypotf(other.x - at.x, other.y - at.y);
            if (nearest == nullptr || distance < least) {
                nearest = place;
                least = distance;
            }
        }
    };
    for (const wld::fld::data::UIMapData& place : g_WinWork.logEntries) {
        look(&place);
    }
    if (nearest == nullptr) {  // (the menu is closed, and has forgotten which places the map shows)
        for (s32 i = 0; i < wld::fld::data::AREA_NUM; i++) {
            look(wld::fld::data::GetUIMapData(i));
        }
    }
    return nearest != nullptr ? hud::GetGameText(nearest->texts[0]) : u"?";
}

void Say(const std::string& text) {
    s_Said = features::ToWide(text);
    s_SaidFrames = SAID_FRAMES;
}
void PlaySe(const char* name) { snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f); }

void TogglePin(const Frame& frame, f32 x, f32 y) {
    std::vector<int> pins = GetPins();
    for (size_t i = 0; i < pins.size(); i++) {
        const hud::Point at = GetPinPlace(frame, pins[i]);
        if (hypotf(at.x - x, at.y - y) < PIN_REACH) {
            pins.erase(pins.begin() + static_cast<long>(i));
            SetPins(pins);
            PlaySe("SE_SYS_Menu_Cancel");
            Say(portTrGame("Pin taken away."));
            fprintf(stderr, "[journal] pin %d taken away (%d left)\n", static_cast<int>(i) + 1, static_cast<int>(pins.size()));
            return;
        }
    }
    char line[200];
    if (static_cast<int>(pins.size()) >= PIN_COUNT) {
        PlaySe("SE_SYS_Menu_Error");
        snprintf(line, sizeof(line), portTrGame("Up to %d pins: take one away first."), PIN_COUNT);
        Say(line);
        return;
    }
    pins.push_back(MakePin(frame, x, y));
    SetPins(pins);
    PlaySe("SE_SYS_Menu_Decide");
    const std::string name = shared::ToUtf8(GetPinName(frame, pins.back()));
    snprintf(line, sizeof(line), portTrGame("Pin %d: %s"), static_cast<int>(pins.size()), name.c_str());
    Say(line);
    fprintf(stderr, "[journal] pin %d at %.0f,%.0f (%s)\n", static_cast<int>(pins.size()), x, y, name.c_str());
}

std::vector<hud::Point> s_Marks;  // of this frame

/** A mark on a place that has one already stands beside it. */
void DrawMark(hud::Canvas& canvas, hud::Point at, const std::u16string& text, hud::Color color) {
    const f32 ASIDE = 62.0f;
    for (bool isTaken = true; isTaken;) {
        isTaken = false;
        for (const hud::Point& other : s_Marks) {
            isTaken |= fabsf(other.x - at.x) < ASIDE - 1.0f && fabsf(other.y - at.y) < 34.0f;
        }
        at.x += isTaken ? ASIDE * 0.5f : 0.0f;
    }
    s_Marks.push_back(at);
    if (at.x > LEFT && at.x < RIGHT && at.y > LOW && at.y < HIGH) {
        canvas.plate(960.0f + at.x, 540.0f - at.y - 62.0f, text, {.size = 24.0f, .color = color, .align = hud::ALIGN_CENTER}, hud::PAPER);
    }
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (s_MapFrames <= 0) {
        return;
    }
    s_MapFrames--;
    const Frame frame = GetFrame();
    if (!frame.isKnown()) {
        return;
    }
    s_Marks.clear();
    const auto mark = [&](const std::string& area, const std::u16string& text, hud::Color color) {
        hud::Point at;
        const s32 index = wld::fld::data::GetAreaIndex(area);
        if (index < wld::fld::data::AREA_NUM && GetAreaPlace(wld::fld::data::GetUIMapPlace(index), &at)) {
            DrawMark(canvas, at, text, color);
        }
    };
    if (portTroubleNotesOn()) {
        int held[PORT_TROUBLES_MAX];
        const int most = portTroublesHeld(held);
        for (int i = 0; i < most; i++) {
            const char* area;
            for (int k = 0; (area = portTroubleNoteArea(held[i], k)) != nullptr; k++) {
                mark(std::string(area).substr(0, 3), u"#" + hud::ToText(held[i]), 0x2060c0ff);
            }
        }
    }
    if (!side_jobs::GetTreasureArea().empty()) {
        mark(side_jobs::GetTreasureArea(), u"X", hud::RED);
    }
    const std::vector<int> pins = GetPins();
    for (size_t i = 0; i < pins.size(); i++) {
        DrawMark(canvas, GetPinPlace(frame, pins[i]), hud::ToText(static_cast<s32>(i) + 1), hud::RED);
    }
    const hud::TextStyle key = {.size = 30.0f, .color = hud::WHITE, .align = hud::ALIGN_CENTER, .outline = 0x1c3c78c0};
    canvas.text(1300.0f, 68.0f, features::ToWide("{L} " + std::string(portTrGame("Pin"))), key);
    if (s_SaidFrames > 0) {
        s_SaidFrames--;
        canvas.plate(960.0f, 660.0f, s_Said, {.size = 32.0f, .color = hud::INK, .align = hud::ALIGN_CENTER}, hud::PAPER);
    }
});

const struct Step {
    const char *event, *area, *name;
} STEPS[] = {
#include "story_steps.inc"
};

/** Where the story goes next: the place of the first step past where it is now, and in English its name too. */
std::string GetNext() {
    const s32 now = pce_GetOpenStory(pouch::pce_FindStoryEvent(pouch::g_PouchData->gswEvent));  // (the room's chapter's, in an open world)
    for (const Step& step : STEPS) {
        if (pouch::pce_FindStoryEvent(step.event) <= now) {
            continue;
        }
        const std::string place = shared::ToUtf8(shared::GetGameAreaName(step.area)), name = portTrGame(step.name);
        std::string text = std::string(portTrGame("Where next:")) + " " + place;
        if ((portTrLanguage() == 0 || name != step.name) && name != place) {
            text += " (" + name + ")";
        }
        return text;
    }
    return portTrGame("The story is over: go wherever you like.");
}

features::EachFrame s_Frame([] {
    if (s_HintFrames > 0 && (--s_HintFrames == 0 || g_WinWork.logState != WIN_LOG_STATE_PAGES || pouch::g_PouchData == nullptr)) {
        s_HintFrames = 0;
        game_ui::HideHelp();
    }
});

int s_Shown = 0;  // which of the Tracker's places: a place in SHOWN
const char* const SHOWN[] = {"Every place", "Reachable now", "Not found yet"};
bool IsShown(int state) { return s_Shown == 0 || state == PORT_TRACKER_REACHABLE || (s_Shown == 2 && state == PORT_TRACKER_LOCKED); }

/** The row by which the Tracker's lists switch between them: A or right, and left. */
game_ui::ListRow MakeShownRow() {
    game_ui::ListRow row = {features::ToWide(portTrGame("Show")), features::ToWide(portTrGame(SHOWN[s_Shown]))};
    row.turn = [](int dir) { s_Shown = (s_Shown + dir + 3) % 3; };
    row.choose = [] { s_Shown = (s_Shown + 1) % 3; };
    return row;
}

int s_WhyArea = -1, s_WhyPlace = -1;  // the place whose reason was asked for: it takes a moment to be worked out

features::EachFrame s_Why([] {
    if (s_WhyArea < 0) {
        return;
    }
    if (!game_ui::IsListOpen()) {
        s_WhyArea = -1;
    } else if (const char* const why = portTrackerPlaceWhy(s_WhyArea, s_WhyPlace, 0)) {
        s_WhyArea = -1;
        adventure_book::ShowText(why);
    }
});

/** The places of one area of the randomizer's, those that can be reached first; A says what one needs. */
void OpenArea(int area) {
    game_ui::ListPage page;
    page.title = [area] { return features::ToWide(area < portTrackerAreaCount() ? portTrackerArea(area)->name : ""); };
    page.rows = [area] {
        std::vector<game_ui::ListRow> rows = {MakeShownRow()};
        for (const int state : {PORT_TRACKER_REACHABLE, PORT_TRACKER_LOCKED, PORT_TRACKER_FOUND}) {
            for (int i = 0; IsShown(state) && area < portTrackerAreaCount() && i < portTrackerPlaceCount(area); i++) {
                if (portTrackerPlaceState(area, i) != state) {
                    continue;
                }
                // (the page's title says the area already, and the row has no room for it)
                std::string room = portTrackerPlaceRoom(area, i);
                const std::string whole = std::string(portTrackerArea(area)->name) + " ";
                room = room.compare(0, whole.size(), whole) == 0 ? room.substr(whole.size()) : room;
                game_ui::ListRow row = {features::ToWide(room + ": " + portTrackerPlaceName(area, i))};
                row.isDim = state == PORT_TRACKER_LOCKED;
                if (state == PORT_TRACKER_FOUND) {
                    row.help = features::ToWide(portTrGame("Found"));
                } else if (state == PORT_TRACKER_REACHABLE && portTrackerHasLogic()) {
                    row.help = features::ToWide(portTrGame("Reachable now"));
                    row.help += s_WhyArea == area && s_WhyPlace == i ? features::ToWide(std::string("\n") + portTrGame("Working out why...")) : u"";
                    row.choose = [area, i] {
                        s_WhyArea = area;
                        s_WhyPlace = i;
                    };
                }
                rows.push_back(row);
            }
        }
        return rows;
    };
    game_ui::OpenList(page);
}

void OpenTracker() {
    game_ui::ListPage page;
    page.title = [] { return features::ToWide(portTrGame("Tracker")); };
    page.rows = [] {
        std::vector<game_ui::ListRow> rows = {MakeShownRow()};
        for (int i = 0; i < portTrackerAreaCount(); i++) {
            const PortTrackerArea& area = *portTrackerArea(i);
            if ((s_Shown == 1 && area.reachable == 0) || (s_Shown == 2 && area.found >= area.total)) {
                continue;
            }
            game_ui::ListRow row = {features::ToWide(area.name), features::ToWide(std::to_string(area.found) + " / " + std::to_string(area.total))};
            row.help = features::ToWide(std::string(portTrGame("Reachable now")) + ": " + std::to_string(area.reachable));
            row.choose = [i] { OpenArea(i); };
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

}  // namespace

namespace pce {
namespace journal_quests {

std::vector<game_ui::ListRow> MakeMoreRows() {
    std::vector<game_ui::ListRow> rows;
    if (portTrackerAvailable()) {
        rows.push_back({features::ToWide(portTrGame("Tracker")), u"", features::ToWide(portTrGame("The randomizer's places: found, reachable now, or not yet.")), OpenTracker});
    }
    rows.push_back({features::ToWide(portTrGame("Message log")), u"",
                    features::ToWide(portTrGame("The last 200 pages of the message windows, to read again at your own pace: newest at the bottom.")),
                    [] {
                        game_ui::CloseAllLists();  // (it would lie over the settings)
                        pce_OpenPaperCutSettings("Accessibility", "Message log");
                    }});
    return rows;
}

bool IsOn() { return portLabOn("quests") != 0; }

std::string GetNextStep() { return GetNext(); }

/** Whether the board has it by now: they come three at a time, after a chapter, some a step of the story later. */
bool IsPosted(int number) {
    static const int POSTED_AT[] = {0, 0, 0, 0, 0, 0, 56, 56, 56, 112, 112, 112, 164, 164, 164, 215, 215, 215, 281, 261, 261, 339, 339, 339, 373, 373, 373, 401, 401, 401};
    return field::GetStory() >= POSTED_AT[number - 1];
}

/** The page's book: the story, the Troubles that are taken and those that are open, the map's pins, and what there is to find. */
void Open() {
    const auto say = [](const std::string& text) { return game_ui::BookLine{features::ToWide(text)}; };
    game_ui::Book book;
    book.name = features::ToWide(portTrGame("Quests"));
    book.parts.push_back({features::ToWide(portTrGame("Story")), {say(GetNext())}});

    int held[PORT_TROUBLES_MAX];
    const int taken = portTroublesHeld(held);
    const auto ask = [](int number, std::string* contents) {
        char client[128], words[512];
        portNotesTroubleText(number, client, sizeof(client), words, sizeof(words));
        *contents = words;
        return "#" + std::to_string(number) + " " + client;
    };
    game_ui::BookPart jobs = {features::ToWide(portTrGame(taken > 1 ? "Troubles taken" : "Trouble taken")), {}};
    for (int i = 0; i < taken; i++) {
        std::string contents;
        jobs.lines.push_back(say(ask(held[i], &contents)));
        if (const char* const place = portTroublePlace(held[i])) {
            jobs.lines.push_back(say(std::string(portTrGame("Where:")) + " " + portTrGame(place)));
        }
        if (!contents.empty()) {
            jobs.lines.push_back(say(contents));
        }
    }
    if (taken == 0) {
        jobs.lines.push_back(say(portTrGame("None: the Trouble Center in Rogueport has jobs.")));
    }
    book.parts.push_back(jobs);

    const int TROUBLES = 30;
    game_ui::BookPart open = {features::ToWide(portTrGame("Open Troubles")), {}};
    for (int number = 1; number <= TROUBLES; number++) {
        std::string contents;
        if (IsPosted(number) && portNotesTroubleSolved(number) == 0 && !portTroubleHeld(number)) {
            open.lines.push_back(say(ask(number, &contents)));
        }
    }
    if (open.lines.empty()) {
        open.lines.push_back(say(portTrGame(IsPosted(TROUBLES) ? "Every Trouble is solved." : "None open now: more are posted as the story goes on.")));
    }
    book.parts.push_back(open);

    game_ui::BookPart marked = {features::ToWide(portTrGame("Map pins")), {}};
    const std::vector<int> pins = GetPins();
    const Frame frame = GetFrame();
    for (size_t i = 0; i < pins.size(); i++) {
        marked.lines.push_back(say(std::to_string(i + 1) + ". " + (frame.isKnown() ? shared::ToUtf8(GetPinName(frame, pins[i])) : "")));
    }
    if (pins.empty()) {
        std::string none = portTrGame("None yet: {Y} on the Journal's map puts one where the glove points.");
        if (const size_t key = none.find("{Y}"); key != std::string::npos) {
            none.replace(key, 3, "{L}");  // (Y asks for the next step on this game's map)
        }
        marked.lines.push_back(say(none));
    }
    book.parts.push_back(marked);

    const achievements::Totals totals = achievements::GetTotals();
    game_ui::BookPart finds = {features::ToWide(portTrGame("Progress")), {}};
    const auto count = [&](const char* label, const auto& total) {
        finds.lines.push_back({hud::GetText(label), features::ToWide(std::to_string(total.count) + " / " + std::to_string(total.all))});
    };
    count("ADVENTURE_BOOK_BAR_TROUBLES", totals.troubles);
    count("ADVENTURE_BOOK_BAR_BADGES", totals.badges);
    count("ADVENTURE_BOOK_BAR_STAR_PIECES", totals.starPieces);
    count("ADVENTURE_BOOK_BAR_SHINES", totals.shines);
    book.parts.push_back(finds);
    game_ui::OpenBooks({book});
}

}  // namespace journal_quests
}  // namespace pce

extern "C" int portTroubleNotesOn(void) {
    static const paper_cut::Setting s_HasNotes("trouble_notes");
    return s_HasNotes.IsOn() ? 1 : 0;
}

u32 pce_JournalPins(WinWork* wp, u32 trigger) {
    if (!journal_quests::IsOn() || !features::IsInGame() || features::IsModeOn()) {
        return trigger;
    }
    s_MapFrames = 2;
    if ((trigger & WIN_KEY_L) != 0) {
        const Frame frame = GetFrame();
        if (frame.isKnown() && wp->logMapState == WIN_LOG_MAP_STATE_MOVE) {
            // The glove points at the zoom's middle.
            TogglePin(frame, wp->logMapZoomFrom.get_x(), wp->logMapZoomFrom.get_y());
        }
    }
    return trigger & ~WIN_KEY_L;
}

void pce_JournalHint(WinWork* wp) {
    if (!journal_quests::IsOn() || (wp->trigger & WIN_KEY_Y) == 0 || wp->logState != WIN_LOG_STATE_PAGES) {
        return;
    }
    PlaySe("SE_SYS_Menu_Decide");
    game_ui::ShowHelp(features::ToWide(GetNext()));
    s_HintFrames = 180;
    fprintf(stderr, "[journal] hint: %s\n", GetNext().c_str());
}

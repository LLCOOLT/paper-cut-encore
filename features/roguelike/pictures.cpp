// The run's windows with pictures: the reward's cards, the shop, the offers of inns and events, and the tour drawn as a map
// with the ways between its stops. They look and are worked as Paper Cut's are (its port/src/aurora/rogue_draft_aurora.c,
// rogue_shop_aurora.c, rogue_route_aurora.c), drawn with its kit. What they say and do is in stops.cpp.
#include <dolphin/pad.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop/coop.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hid/manager.h"
#include "mode_kit/party_pads.h"
#include "online/online.h"
#include "paper_cut/kit_window.h"
#include "pce/touch.h"
#include "port/item_wheel.h"
#include "port/pou.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "pouch/pouch.h"
#include "roguelike/run.h"
#include "roguelike/shared_run.h"

extern "C" {
int portSettingsIsOpen(void);
float portModeHudBottom(void);
}

namespace pce {
namespace rogue {
namespace {

const int GUARD_FRAMES = 12;  // opening: no press chooses anything unseen
const float TOP = 150.0f;
const float MARGIN = 24.0f;

Window s_Shown;               // stays until it has faded out
bool s_IsUp = false;
unsigned s_ShownNumber = 0;
int s_Cursor = 0, s_Frames = 0, s_Picker = 0, s_Drafts = 0;
PortUiOpen s_Open = {};
modes::PartyPads s_Pads;
modes::PartyPointer s_Pointer;

/** Where each choice was drawn last, for the pointer; the last one leaves or skips. */
struct Box {
    float left = 0.0f, top = 0.0f, width = 0.0f, height = 0.0f;
    bool isIn(float x, float y) const { return width > 0.0f && x >= left && x <= left + width && y <= top && y >= top - height; }
};
std::vector<Box> s_Boxes;

int GetChoiceCount() { return static_cast<int>(s_Shown.rows.size()); }

/** What is under the box of the run's floor and clock. */
float GetTop() {
    const float bottom = portModeHudBottom();
    return bottom > 0.0f ? std::min(TOP, 240.0f - bottom * 480.0f - 10.0f) : TOP;
}

float GetWidth(float most) { return std::min(most, 2.0f * portUiSafeHalfWidth() - 24.0f); }

void Write(float x, float y, float scale, unsigned colour, int flags, float width, const std::string& text, float alpha) {
    portUiText(x, y, scale, portUiFade(colour, alpha), flags, width, text.c_str());
}

float GetLines(float scale, float width, const std::string& text) {
    return static_cast<float>(portUiTextLines(scale, width, text.c_str())) * 24.0f * scale;
}

// ---------------------------------------------------------------------------------------------------------------------
// Cards and wares
// ---------------------------------------------------------------------------------------------------------------------

/** Things beside each other, each with its picture; what the chosen one does stands under them. */
void DrawCards() {
    const bool isShop = s_Shown.look == Window::LOOK_SHOP;
    const int count = GetChoiceCount(), columns = count + (isShop ? 1 : 0);
    const float width = GetWidth(isShop || count > 3 ? 600.0f : 520.0f), left = -width / 2.0f, top = GetTop();
    const float column = (width - 16.0f) / static_cast<float>(std::max(columns, 1));
    const float iconY = top - 78.0f, nameY = top - 108.0f, aboutY = nameY - 52.0f;
    float about = 0.0f;  // as high as the longest, whichever is chosen
    for (const Card& card : s_Shown.cards) {
        about = std::max(about, GetLines(0.7f, width - 2.0f * MARGIN, ToNarrow(card.about)));
    }
    const float height = top - aboutY + about + (isShop ? 18.0f : 64.0f);
    s_Open.sound = 1;
    const float alpha = portUiDialogFade(&s_Open, s_IsUp, left, top, width, height, 0);
    if (alpha <= 0.0f) {
        return;
    }
    const auto toByte = static_cast<unsigned char>(alpha * 255.0f);
    s_Boxes.assign(static_cast<size_t>(count) + 1, Box());
    Write(left + MARGIN - 4.0f, top - 12.0f, 0.75f, PORT_UI_INK, PORT_UI_SQUEEZE, isShop ? width - 200.0f : width - 48.0f, s_Shown.title, alpha);
    if (isShop) {
        Write(left + width - 20.0f, top - 12.0f, 0.65f, PORT_UI_GOLD, PORT_UI_RIGHT, 0.0f, portUiGameFormat("Coins: %d", pouch::g_PouchData->coin), alpha);
    }
    for (int i = 0; i < columns; i++) {
        const float middle = column * (static_cast<float>(i) - static_cast<float>(columns - 1) * 0.5f);
        const bool isChosen = i == s_Cursor;
        const Box box = {middle - column / 2.0f + 3.0f, top - 40.0f, column - 6.0f, top - 40.0f - aboutY - 6.0f};
        s_Boxes[static_cast<size_t>(i)] = box;
        if (isChosen) {
            portUiKey(box.left, box.top, box.width, box.height, 1, toByte);
        }
        if (i == count) {
            Write(middle, nameY + 14.0f, 0.7f, isChosen ? PORT_UI_RED : PORT_UI_HEAD, PORT_UI_CENTRE | PORT_UI_SQUEEZE, column - 12.0f,
                  portTrGame("Leave"), alpha);
            continue;
        }
        const Card& card = s_Shown.cards[static_cast<size_t>(i)];
        portKitIcon(middle, iconY, card.icon, isChosen ? 1.4f : 1.1f, toByte);
        Write(middle, nameY, 0.62f, card.isSold ? PORT_UI_GREY : card.isRare ? PORT_UI_GOLD : isChosen ? PORT_UI_RED : PORT_UI_HEAD,
              PORT_UI_CENTRE | PORT_UI_SQUEEZE, column - 12.0f, ToNarrow(card.name), alpha);
        std::string under = card.kind;
        unsigned colour = card.isRare ? PORT_UI_GOLD : PORT_UI_DIM;
        if (card.isRare) {
            under = portUiGameFormat("Rare: %s", card.kind.c_str());
        }
        if (isShop) {
            const bool isDear = card.price > pouch::g_PouchData->coin;
            under = card.isSold ? portTrGame("Sold") : portUiGameFormat("%d coins", card.price);
            colour = card.isSold || isDear ? PORT_UI_GREY : PORT_UI_GOLD;
        }
        Write(middle, nameY - 22.0f, 0.58f, colour, PORT_UI_CENTRE | PORT_UI_SQUEEZE, column - 12.0f, under, alpha);
    }
    const std::string text = s_Cursor < count ? ToNarrow(s_Shown.cards[static_cast<size_t>(s_Cursor)].about) : portTrGame("Back to the run's floors.");
    Write(left + MARGIN, aboutY, 0.7f, PORT_UI_INK, PORT_UI_LEFT, width - 2.0f * MARGIN, text, alpha);
    if (!isShop) {
        // The skip is a key at the foot: B, a click or a tap.
        const Box skip = {-130.0f, top - height + 48.0f, 260.0f, 34.0f};
        s_Boxes.back() = skip;
        char line[96];
        snprintf(line, sizeof(line), portTrGame("{B} Skip: +%d coins"), s_Shown.skipCoins);
        portUiKey(skip.left, skip.top, skip.width, skip.height, 0, toByte);
        Write(0.0f, skip.top - 8.0f, 0.62f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, skip.width - 16.0f, line, alpha);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Offers
// ---------------------------------------------------------------------------------------------------------------------

/** A text with its answers as keys beside each other: the last one is the window's own last row. */
void DrawOffer() {
    const int count = GetChoiceCount() + 1;
    const std::string text = ToNarrow(s_Shown.text);
    const float width = GetWidth(520.0f), left = -width / 2.0f, top = GetTop(), textLeft = s_Shown.icon >= 0 ? 74.0f : MARGIN;
    const float lines = std::max(GetLines(0.72f, width - textLeft - MARGIN, text), s_Shown.icon >= 0 ? 48.0f : 0.0f);
    const float height = 18.0f + lines + 14.0f + 36.0f + 18.0f;
    s_Open.sound = 1;
    const float alpha = portUiDialogFade(&s_Open, s_IsUp, left, top, width, height, 0);
    if (alpha <= 0.0f) {
        return;
    }
    const auto toByte = static_cast<unsigned char>(alpha * 255.0f);
    if (s_Shown.icon >= 0) {
        portKitIcon(left + 42.0f, top - 18.0f - lines / 2.0f, s_Shown.icon, 1.4f, toByte);
    }
    Write(left + textLeft, top - 18.0f, 0.72f, PORT_UI_INK, PORT_UI_LEFT, width - textLeft - MARGIN, text, alpha);
    s_Boxes.assign(static_cast<size_t>(count), Box());
    const float key = std::min(230.0f, (width - 32.0f) / static_cast<float>(count) - 12.0f), y = top - 18.0f - lines - 14.0f;
    for (int i = 0; i < count; i++) {
        const float middle = (key + 12.0f) * (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f);
        const std::u16string& name = i < count - 1 ? s_Shown.rows[static_cast<size_t>(i)].text : s_Shown.last;
        s_Boxes[static_cast<size_t>(i)] = {middle - key / 2.0f, y, key, 36.0f};
        portUiKey(middle - key / 2.0f, y, key, 36.0f, i == s_Cursor, toByte);
        Write(middle, y - 9.0f, 0.64f, i == s_Cursor ? PORT_UI_RED : PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, key - 14.0f, ToNarrow(name), alpha);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The tour
// ---------------------------------------------------------------------------------------------------------------------

int GetStopIcon(int stop) {
    // A hammer, the Fright Mask, a coin, the Sleepy Sheep, the Mystery, a Gold Bar, the Magical Map, a Shooting Star: their numbers in
    // the GameCube game.
    static const int ITEMS[] = {0x9, 0x9, 0xa2, 0x79, 0x8a, ITEM_MYSTERY, 0x7e, 0x32, 0x82};
    return portItemIcon(ITEMS[stop]);
}

const char* GetStopTitle(int stop) {
    static const char* const NAMES[] = {"",           "A fight",       "A tough fight",    "A shop",     "A Toad inn",
                                        "Something odd", "A treasure chest", "On location", "A Crystal Star boss"};
    return portTrGame(NAMES[stop]);
}

const char* GetStopNote(int stop) {
    static const char* const NOTES[] = {
        "",
        "A fight with the Pit's foes of this depth, then a pick of one of three.",
        "Stronger foes from deeper in the Pit: twice the coins, and a better pick after.",
        "A merchant's stand: wares for coins.",
        "Stay the night (HP and FP back) or train (a pick of partners and upgrades).",
        "Who knows? A fountain, a game of chance, a stranger with an offer...",
        "A treasure chest: choose one of three badges, rarer than the depth's.",
        "On location: a few rooms of one of the chapters, its foes, and its boss.",
        "The act's last stage: one of the Crystal Star bosses.",
    };
    return portTrGame(NOTES[stop]);
}

struct Map {
    float left, top, width;
    int first, count;

    float getX(int floor) const {
        const float in = 80.0f;
        return count <= 1 ? 0.0f : left + in + (width - 2.0f * in) * static_cast<float>(floor - first) / static_cast<float>(count - 1);
    }
    float getY(int lane) const { return top - 72.0f - 54.0f * static_cast<float>(lane); }
};

void DrawDots(float fromX, float fromY, float toX, float toY, unsigned colour, float size) {
    const int COUNT = 6;
    for (int i = 1; i < COUNT; i++) {
        const float part = static_cast<float>(i) / COUNT;
        portUiFlat(fromX + (toX - fromX) * part - size / 2.0f, fromY + (toY - fromY) * part + size / 2.0f, size, size, colour, size / 2.0f);
    }
}

/** The act's floors from left to right: dotted ways as on the game's world map, the one taken in red. */
void DrawTour() {
    const Run& run = GetRun();
    const float width = GetWidth(600.0f), height = 336.0f, left = -width / 2.0f, top = GetTop();
    s_Open.sound = 1;
    const float alpha = portUiDialogFade(&s_Open, s_IsUp, left, top, width, height, 0);
    if (alpha <= 0.0f || run.floor < 1 || static_cast<size_t>(run.floors) >= run.tour.size()) {
        return;
    }
    const auto toByte = static_cast<unsigned char>(alpha * 255.0f);
    const int first = (run.floor - 1) / 10 * 10 + 1;
    const Map map = {left, top, width, first, std::min(run.floors - first + 1, 10)};
    const std::string title = portUiGameFormat("The tour: act %d", (run.floor - 1) / 10 + 1);
    portUiTitleTab(0.0f, top + 14.0f, portUiMeasure(title.c_str(), 0.75f) + 60.0f, title.c_str(), toByte);
    const int focus = s_Cursor < static_cast<int>(s_Shown.lanes.size()) ? s_Shown.lanes[static_cast<size_t>(s_Cursor)] : 1;
    for (int floor = first; floor < first + map.count; floor++) {
        Write(map.getX(floor), top - 24.0f, 0.55f, floor == run.floor ? PORT_UI_GOLD : PORT_UI_DIM, PORT_UI_CENTRE, 0.0f, std::to_string(floor), alpha);
    }
    for (int floor = first; floor < first + map.count - 1; floor++) {
        for (int lane = 0; lane < LANES; lane++) {
            for (int next = 0; next < LANES; next++) {
                if (run.tour[floor].stops[lane] == STOP_NONE || run.tour[floor + 1].stops[next] == STOP_NONE || !IsReachable(lane, next)) {
                    continue;
                }
                const bool isTaken = floor + 1 < run.floor && run.lanes[floor] == lane && run.lanes[floor + 1] == next;
                const bool isAhead = floor + 1 > run.floor || (floor + 1 == run.floor && run.lanes[floor] == lane);
                DrawDots(map.getX(floor), map.getY(lane), map.getX(floor + 1), map.getY(next),
                         portUiFade(isTaken ? PORT_UI_RED : isAhead ? 0x8C8C8CFFu : 0xD0D0D0FFu, alpha), isTaken ? 6.0f : 4.0f);
            }
        }
    }
    s_Boxes.assign(s_Shown.rows.size() + 1, Box());
    for (int floor = first; floor < first + map.count; floor++) {
        for (int lane = 0; lane < LANES; lane++) {
            const int stop = run.tour[floor].stops[lane];
            if (stop == STOP_NONE) {
                continue;
            }
            const float x = map.getX(floor), y = map.getY(lane);
            const auto choice = std::find(s_Shown.lanes.begin(), s_Shown.lanes.end(), lane);
            const bool isHere = floor == run.floor && lane == focus, isTaken = run.lanes[floor] == lane;
            const bool isOpen = floor != run.floor || choice != s_Shown.lanes.end();
            if (floor == run.floor && choice != s_Shown.lanes.end()) {
                s_Boxes[static_cast<size_t>(choice - s_Shown.lanes.begin())] = {x - 27.0f, y + 27.0f, 54.0f, 54.0f};
            }
            if (isHere) {
                portUiKey(x - 25.0f, y + 25.0f, 50.0f, 50.0f, 1, toByte);
            } else if (floor < run.floor && isTaken) {
                portUiFlat(x - 22.0f, y + 22.0f, 44.0f, 44.0f, portUiFade(0xF2D8D8FFu, alpha), 22.0f);
            }
            const float strength = floor < run.floor && !isTaken ? 0.3f : isOpen ? 1.0f : 0.35f;
            portKitIcon(x, y, GetStopIcon(stop), isHere ? 1.1f : 0.85f, static_cast<unsigned char>(alpha * strength * 255.0f));
        }
    }
    const int stop = run.tour[run.floor].stops[focus];
    const float textY = top - 214.0f;
    portUiCursor(map.getX(run.floor) - 26.0f, map.getY(focus));
    Write(left + MARGIN, textY, 0.75f, PORT_UI_GOLD, PORT_UI_SQUEEZE, width * 0.5f, GetStopTitle(stop), alpha);
    Write(left + width - MARGIN, textY, 0.62f, PORT_UI_DIM, PORT_UI_RIGHT, 0.0f, portUiGameFormat("Floor %d of %d", run.floor, run.floors), alpha);
    Write(left + MARGIN, textY - 26.0f, 0.62f, PORT_UI_INK, PORT_UI_LEFT, width - 2.0f * MARGIN, GetStopNote(stop), alpha);
    // Mario's things and the way out are keys at the foot, each with its button.
    const float footY = top - height + 44.0f, key = (width - 48.0f) / 3.0f - 8.0f;
    const size_t things = s_Shown.lanes.size();
    const std::string words[] = {"{B} " + ToNarrow(s_Shown.last), "{X} " + ToNarrow(s_Shown.rows[things].text),
                                 portTrGame(s_Shown.lanes.size() > 1 ? "{A} Go this way" : run.floor == 1 ? "{A} Curtain up!" : "{A} Go on")};
    for (int i = 0; i < 3; i++) {
        const Box box = {left + 24.0f + (key + 12.0f) * static_cast<float>(i), footY, key, 32.0f};
        if (i < 2) {
            s_Boxes[i == 0 ? things + 1 : things] = box;
        }
        portUiKey(box.left, box.top, box.width, box.height, 0, toByte);
        Write(box.left + key / 2.0f, footY - 8.0f, 0.6f, PORT_UI_HEAD, PORT_UI_CENTRE | PORT_UI_SQUEEZE, key - 12.0f, words[i], alpha);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The controls
// ---------------------------------------------------------------------------------------------------------------------

/** With three or four players each reward is chosen by the next one, in turn. */
int ChoosePicker() {
    if (GetChooserSeat() >= 0) {
        return 0;  // (a seat of the room, not a controller here)
    }
    const int players = coop::GetPlayerCount();
    if (players < 3) {
        return 0;
    }
    std::vector<int> seats;
    for (int player = 0; player < coop::PLAYER_COUNT; player++) {
        if (coop::IsPlaying(player)) {
            seats.push_back(player);
        }
    }
    return seats.empty() ? 0 : seats[static_cast<size_t>(s_Drafts++) % seats.size()];
}

/** What the picker pressed just now, as PAD_BUTTON_*. */
unsigned ReadPressed() {
    if (GetChooserSeat() >= 0 && GetChooserSeat() != online::GetRoom().getSeat()) {
        return 0;  // another player's to choose (a click or a tap still counts, shared_run.cpp)
    }
    if (s_Picker == 0) {
        return s_Pads.getPressed(0);
    }
    static u32 s_Held = ~0u;
    const u32 held = static_cast<u32>(coop::GetPlayerPad(s_Picker).m_Hold);
    const u32 fresh = held & ~s_Held;
    s_Held = held;
    return ((fresh & hid::PAD_A) != 0 ? PAD_BUTTON_A : 0u) | ((fresh & hid::PAD_B) != 0 ? PAD_BUTTON_B : 0u) |
           ((fresh & hid::PAD_X) != 0 ? PAD_BUTTON_X : 0u) | ((fresh & hid::PAD_LEFT) != 0 ? PAD_BUTTON_LEFT : 0u) |
           ((fresh & hid::PAD_RIGHT) != 0 ? PAD_BUTTON_RIGHT : 0u) | ((fresh & hid::PAD_UP) != 0 ? PAD_BUTTON_UP : 0u) |
           ((fresh & hid::PAD_DOWN) != 0 ? PAD_BUTTON_DOWN : 0u);
}

/** Answers with this choice; -1: the last row. */
void Choose(int choice) {
    const int count = GetChoiceCount();
    portUiSfx(choice < 0 || choice >= count ? PORT_UI_SFX_BACK : PORT_UI_SFX_OK);
    s_IsUp = IsFollowing();  // (there the answer comes back from the host)
    AnswerWindow(choice >= count ? -1 : choice);
}

void Work() {
    const int count = GetChoiceCount();
    const bool isTour = s_Shown.look == Window::LOOK_TOUR;
    // How many the cursor goes over: on the map only the stops, among the cards not the skip.
    const int stops = isTour ? static_cast<int>(s_Shown.lanes.size()) : s_Shown.look == Window::LOOK_DRAFT ? count : count + 1;
    const unsigned pressed = ReadPressed();
    if (stops > 1 && (pressed & (PAD_BUTTON_LEFT | PAD_BUTTON_UP)) != 0) {
        s_Cursor = (s_Cursor + stops - 1) % stops;
        portUiSfx(PORT_UI_SFX_MOVE);
    } else if (stops > 1 && (pressed & (PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN)) != 0) {
        s_Cursor = (s_Cursor + 1) % stops;
        portUiSfx(PORT_UI_SFX_MOVE);
    } else if ((pressed & PAD_BUTTON_A) != 0) {
        Choose(s_Cursor);
        return;
    } else if ((pressed & PAD_BUTTON_B) != 0) {
        if (!s_Shown.mustChoose) {
            Choose(-1);
        }
        return;
    } else if (isTour && (pressed & PAD_BUTTON_X) != 0) {
        Choose(stops);  // Mario's things, the row after the stops
        return;
    }
    if (s_Pointer.kind == 0) {
        return;
    }
    for (size_t i = 0; i < s_Boxes.size(); i++) {
        if (s_Boxes[i].isIn(s_Pointer.x, s_Pointer.y)) {
            const int choice = static_cast<int>(i);
            if (s_Pointer.kind == 1) {
                Choose(choice);
                return;
            }
            if (choice < stops && choice != s_Cursor) {
                s_Cursor = choice;
                portUiSfx(PORT_UI_SFX_MOVE);
            }
        }
    }
}

bool Step() {
    static bool s_WasTaken = false;
    const Window* const window = features::IsModeOn() ? GetWindow() : nullptr;
    const bool isWanted = window != nullptr && window->look != Window::LOOK_LIST;
    if (!isWanted) {
        s_IsUp = false;
    } else if (!s_IsUp || s_ShownNumber != window->number) {
        const bool isSame = s_ShownNumber != 0 && s_Shown.look == window->look && window->look == Window::LOOK_SHOP;
        s_Shown = *window;
        s_ShownNumber = window->number;
        s_Cursor = isSame ? std::min(s_Cursor, GetChoiceCount()) : std::max(window->cursor, 0);
        s_Boxes.clear();
        s_Frames = 0;
        s_IsUp = true;
        s_Picker = window->look == Window::LOOK_DRAFT ? ChoosePicker() : 0;
        s_Pads.start();
    }
    const bool isTaken = s_IsUp && portSettingsIsOpen() == 0;
    if (s_IsUp) {
        s_Pads.read(isTaken && s_WasTaken);
        s_Pointer.kind = 0;
        if (isTaken) {
            s_Pointer.read();
            input::SetOverlayMenuOpen(true);  // (the mouse and the fingers are the window's)
            if (s_Picker > 0) {
                static const char* const SEATS[] = {"1P", "2P", "3P", "4P"};
                portUiPostNotice("rogue-picker", PORT_UI_AT_TOP, 0, portUiGameFormat("%s picks this reward.", SEATS[s_Picker]));
            }
            if (online::GetRoom().getPlayerCount() > 2 && s_Shown.look == Window::LOOK_DRAFT && GetChooserSeat() >= 0) {
                char name[64];
                portStateSyncPlayerNameShown(GetChooserSeat() + 1, name, sizeof(name));
                portUiPostNotice("rogue-picker", PORT_UI_AT_TOP, 0, portUiGameFormat("%s picks this reward.", name));
            }
            if (++s_Frames > GUARD_FRAMES) {
                const int cursor = TakeCursor();
                if (GetChooserSeat() >= 0 && GetChooserSeat() != online::GetRoom().getSeat() && cursor >= 0 && cursor <= GetChoiceCount()) {
                    s_Cursor = cursor;
                }
                Work();
                if (s_IsUp) {
                    TellCursor(s_Cursor);
                }
            }
        }
    }
    if (s_WasTaken && !isTaken && portSettingsIsOpen() == 0) {
        input::SetOverlayMenuOpen(false);  // (else no other mode begins, as over an open page)
    }
    s_WasTaken = isTaken;
    return (s_IsUp || s_Open.live != 0 || s_Open.closing != 0) && portSettingsIsOpen() == 0;
}

void Draw() {
    switch (s_Shown.look) {
    case Window::LOOK_DRAFT:
    case Window::LOOK_SHOP:
        DrawCards();
        break;
    case Window::LOOK_OFFER:
        DrawOffer();
        break;
    case Window::LOOK_TOUR:
        DrawTour();
        break;
    default:
        break;
    }
}

paper_cut::KitWindow s_Window(Step, Draw);

}  // namespace
}  // namespace rogue
}  // namespace pce

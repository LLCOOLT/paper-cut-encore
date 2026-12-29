// The host's lists of items and badges (a shop, storage, a cook, the badge shops, a full bag) on the screens of those who play in his
// game or watch it: what is for sale, for how much, and where the hand is. As in Paper Cut (docs/STATE_SYNC.md) whoever plays Mario
// chooses, or whose character began the talk: his buttons reach the host's game (coop/players.cpp), and the others are told whose
// choice it is. Lists of tales, troubles and people are shown by their texts, and the counter of coins, Star Pieces or Shine Sprites
// that stands beside a shop or a game of chance comes along.
#include <stdio.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "encore/online_lists.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "online.h"
#include "paper_cut/online_seats.h"
#include "port/tr.h"
#include "tool_kit/tools.h"
#include "ui/hud/select_window.h"
#include "ui/manager.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace online {
namespace {

using namespace ::ui::hud;

const int ROWS = 7;
const double AGAIN_SECONDS = 2.0, LOST_SECONDS = 6.0, COUNTER_SECONDS = 0.3;

struct Row {
    std::string item;   // an item,
    std::string label;  // or the label of a text
    s32 price = -1;
    bool isDim = false;
};
struct List {
    bool isOpen = false;
    std::string title;
    s32 chosen = 0;  // of the rows here
    bool isMoreAbove = false, isMoreBelow = false;
    std::vector<Row> rows;
    u8 chooser = 0;  // the place in the room of who chooses
    s32 counter = -1, count = 0;  // COUNTER_* of the counter that is up
};
struct Text {
    std::string label;
    s32 price = -1;
};
std::map<s32, Text> s_Texts;  // of the rows that the game has drawn since the list came up
s32 s_Counter = -1, s_Count = 0;
double s_CounterAt = -100.0;
List s_Shown;
double s_HeardAt = -100.0;

bool HasItems(s32 kind) {
    return kind <= WINMGR_SELECT_SHOP_RECEIVE || (kind >= WINMGR_SELECT_MODE_BADGEBUY && kind <= WINMGR_SELECT_MODE_BTERESACHANGE) ||
           kind == WINMGR_SELECT_ITEM_COOK || kind == WINMGR_SELECT_BADGE_DISCARD;
}

/** As SelectWindow::drawRow has them; -1: no price stands there. */
s32 GetPrice(s32 kind, const ::wld::fld::item::ItemData& item, const SelectWork::Item& entry) {
    switch (kind) {
    case WINMGR_SELECT_SHOP_SELL:
    case WINMGR_SELECT_SHOP_RECEIVE:
    case WINMGR_SELECT_MODE_BADGESELL:
        return item.tradePrice;
    case WINMGR_SELECT_MODE_BADGEBUY:
        return item.price;
    case WINMGR_SELECT_MODE_BADGECHANGE:
        return item.starPiecePrice;
    case WINMGR_SELECT_MODE_BOTTAKURUCHANGE:
    case WINMGR_SELECT_MODE_BOTTAKURU100:
    case WINMGR_SELECT_MODE_BOTTAKURU_WIN:
    case WINMGR_SELECT_MODE_BOTTAKURU_DOU:
    case WINMGR_SELECT_MODE_BTERESACHANGE:
        return entry.value;
    default:
        return -1;
    }
}

List ReadOwn() {
    List list;
    if (GetTime() - s_CounterAt < COUNTER_SECONDS) {
        list.counter = s_Counter;
        list.count = s_Count;
    }
    SelectWindow* const window = ::ui::g_Manager != nullptr ? ::ui::g_Manager->m_SelectWindow : nullptr;
    const SelectWork* const work = window != nullptr ? window->m_Work : nullptr;
    if (work == nullptr || work->step != SELECT_STEP_SELECT) {
        if (work == nullptr) {
            s_Texts.clear();
        }
        return list;
    }
    list.isOpen = true;
    list.chooser = static_cast<u8>(GetChooserSeat());
    list.title = window->getTitle().substr(0, 200);
    const s32 kind = work->getKindIndex();
    const s32 count = std::clamp<s32>(work->itemCount, 0, 300);
    const s32 first = std::clamp<s32>(work->cursor - ROWS / 2, 0, std::max<s32>(count - ROWS, 0));
    list.chosen = work->cursor - first;
    list.isMoreAbove = first > 0;
    list.isMoreBelow = first + ROWS < count;
    for (s32 i = first; i < std::min(first + ROWS, count); i++) {
        const SelectWork::Item& entry = work->items[i];
        if (!HasItems(kind)) {
            // (in place even without a text, as the hand counts the rows)
            const auto text = s_Texts.find(i);
            list.rows.push_back({"", text != s_Texts.end() ? text->second.label : "", text != s_Texts.end() ? text->second.price : -1, (entry.flags & ITEM_UNSELECTABLE) != 0});
            continue;
        }
        const ::wld::fld::item::ItemData* const item = entry.itemId >= 0 ? ::wld::fld::data::GetItemData(entry.itemId) : nullptr;
        if (item == nullptr || item->id == nullptr) {
            continue;
        }
        list.rows.push_back({item->id, "", GetPrice(kind, *item, entry), (entry.flags & ITEM_UNSELECTABLE) != 0});
    }
    return list;
}

Bytes Pack(const List& list) {
    Writer writer;
    writer.put<u8>(list.isOpen).text(list.title).put(list.chosen).put<u8>(list.isMoreAbove).put<u8>(list.isMoreBelow).put<u8>(static_cast<u8>(list.rows.size()));
    writer.put(list.counter).put(list.count).put(list.chooser);
    for (const Row& row : list.rows) {
        writer.text(row.item).text(row.label).put(row.price).put<u8>(row.isDim);
    }
    return writer.bytes;
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    List list;
    list.isOpen = reader.get<u8>() != 0;
    list.title = reader.text();
    list.chosen = reader.get<s32>();
    list.isMoreAbove = reader.get<u8>() != 0;
    list.isMoreBelow = reader.get<u8>() != 0;
    const int count = reader.get<u8>();
    list.counter = reader.get<s32>();
    list.count = std::clamp<s32>(reader.get<s32>(), 0, 99999);
    list.chooser = reader.get<u8>();
    for (int i = 0; i < count && i < ROWS && reader.isGood; i++) {
        Row row;
        row.item = reader.text();
        row.label = reader.text();
        row.price = std::clamp<s32>(reader.get<s32>(), -1, 9999);
        row.isDim = reader.get<u8>() != 0;
        if (reader.isGood && (row.item.empty() || ::wld::fld::data::GetItemData(row.item.c_str()) != nullptr)) {
            list.rows.push_back(row);
        }
    }
    if (message.from != 0 || !reader.isGood || count > ROWS) {
        return;
    }
    s_Shown = std::move(list);
    s_HeardAt = GetTime();
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_LIST, Take);
        return true;
    }();
    (void)s_IsListening;
    static Bytes s_Told;
    static double s_ToldAt = 0.0;
    if (!GetRoom().isHost() || !HasRiders() || !tools::IsInGame()) {
        s_Told.clear();
        return;
    }
    const List own = ReadOwn();
    const Bytes now = Pack(own);
    // (an open one again now and then: somebody may have come in, and nobody shows it longer than he hears of it)
    if (now != s_Told || ((own.isOpen || own.counter >= 0) && GetTime() - s_ToldAt > AGAIN_SECONDS)) {
        if (own.isOpen || own.counter >= 0 || !s_Told.empty()) {
            GetRoom().send(MESSAGE_LIST, now, EVERYONE, true);
        }
        s_Told = now;
        s_ToldAt = GetTime();
    }
});

/** At the lower left, where the game has its own coins. */
void DrawCounter(hud::Canvas& canvas) {
    static const char* const ICONS[] = {"ICON_ID_ITEM_COIN", "ICON_ID_EVENT_SUPER_COIN", "ITEM_USE_STARPIECE"};
    if (s_Shown.counter < 0 || s_Shown.counter >= static_cast<s32>(sizeof(ICONS) / sizeof(ICONS[0]))) {
        return;
    }
    const f32 LEFT = 80.0f, TOP = hud::HEIGHT - 170.0f, WIDTH = 230.0f, HEIGHT = 84.0f;
    canvas.window(LEFT, TOP, WIDTH, HEIGHT);
    canvas.icon(LEFT + 60.0f, TOP + HEIGHT * 0.5f, 52.0f, ICONS[s_Shown.counter]);
    hud::TextStyle style;
    style.color = hud::INK;
    style.size = 38.0f;
    style.align = hud::ALIGN_RIGHT;
    canvas.text(LEFT + WIDTH - 40.0f, TOP + 20.0f, hud::ToText(s_Shown.count), style);
}

/** A message by its name, of the features or of the game; what has none is a text itself. */
std::u16string GetLabelText(const std::string& label) {
    if (const std::u16string* const text = features::FindText(label.c_str())) {
        return *text;
    }
    const std::u16string text = hud::GetGameText(label.c_str());
    return text.empty() ? features::ToWide(label) : text;
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if ((!s_Shown.isOpen && s_Shown.counter < 0) || !IsRiding() || tools::IsInBattle() || GetTime() - s_HeardAt > LOST_SECONDS) {
        return;
    }
    DrawCounter(canvas);
    if (!s_Shown.isOpen) {
        return;
    }
    const bool isOwn = s_Shown.chooser == GetRoom().getSeat();
    const f32 WIDTH = 720.0f, ROW = 62.0f, EDGE = 44.0f, HEAD = 86.0f, FOOT = isOwn ? 40.0f : 70.0f;
    const f32 height = HEAD + FOOT + ROW * static_cast<f32>(s_Shown.rows.size());
    const f32 left = hud::WIDTH - WIDTH - 90.0f, top = std::max((hud::HEIGHT - height) * 0.42f, 40.0f);
    canvas.window(left, top, WIDTH, height);
    hud::TextStyle style;
    style.color = hud::INK;
    const auto print = [&canvas, &style](f32 x, f32 y, f32 room, f32 size, const std::u16string& text, hud::Align align) {
        style.size = size;
        style.align = align;
        const f32 wide = hud::Canvas::Measure(text, style).x;
        style.size = wide > room ? size * room / wide : size;
        canvas.text(x, y + (size - style.size) * 0.5f, text, style);
    };
    print(left + WIDTH * 0.5f, top + 30.0f, WIDTH - 2.0f * EDGE, 34.0f, GetLabelText(s_Shown.title), hud::ALIGN_CENTER);
    for (size_t i = 0; i < s_Shown.rows.size(); i++) {
        const Row& row = s_Shown.rows[i];
        const f32 y = top + HEAD + ROW * static_cast<f32>(i);
        if (static_cast<s32>(i) == s_Shown.chosen) {
            canvas.window(left + EDGE - 20.0f, y, WIDTH - 2.0f * EDGE + 40.0f, ROW, 0xffe9a8ff);
        }
        style.color = row.isDim ? 0x2a223080 : hud::INK;
        if (!row.item.empty()) {
            canvas.icon(left + EDGE + 24.0f, y + ROW * 0.5f, 44.0f, row.item.c_str());
            print(left + EDGE + 60.0f, y + 14.0f, WIDTH - 2.0f * EDGE - 170.0f, 30.0f, features::ToWide(modes::GetItemName(row.item)), hud::ALIGN_LEFT);
        } else if (!row.label.empty()) {
            print(left + EDGE + 6.0f, y + 14.0f, WIDTH - 2.0f * EDGE - 116.0f, 30.0f, GetLabelText(row.label), hud::ALIGN_LEFT);
        }
        if (row.price >= 0) {
            print(left + WIDTH - EDGE - 6.0f, y + 14.0f, 90.0f, 30.0f, hud::ToText(row.price), hud::ALIGN_RIGHT);
        }
        style.color = hud::INK;
    }
    if (s_Shown.isMoreAbove) {
        print(left + WIDTH - 40.0f, top + HEAD - 26.0f, 40.0f, 26.0f, u"...", hud::ALIGN_CENTER);
    }
    if (s_Shown.isMoreBelow) {
        print(left + WIDTH - 40.0f, top + height - FOOT - 4.0f, 40.0f, 26.0f, u"...", hud::ALIGN_CENTER);
    }
    if (!isOwn) {
        const bool isGuests = s_Shown.chooser > 0 && s_Shown.chooser < MAX_PLAYERS;
        print(left + WIDTH * 0.5f, top + height - FOOT + 14.0f, WIDTH - 2.0f * EDGE, 26.0f,
              isGuests ? GetShownName(s_Shown.chooser) : features::ToWide(portTr("The host makes this choice.")), hud::ALIGN_CENTER);
    }
});

}  // namespace
}  // namespace online
}  // namespace pce

void pce_TellListRow(s32 index, const char* label, s32 price) {
    if (pce::online::GetRoom().isHost() && index >= 0 && index < 300) {
        pce::online::s_Texts[index] = {label, price};
    }
}

void pce_TellCounter(s32 kind, s32 value) {
    pce::online::s_Counter = kind;
    pce::online::s_Count = value;
    pce::online::s_CounterAt = pce::online::GetTime();
}

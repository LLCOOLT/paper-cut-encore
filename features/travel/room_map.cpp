#include "room_map.h"

#include <float.h>
#include <math.h>

#include <algorithm>
#include <memory>
#include <utility>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/sheets.h"
#include "port/area_maps.h"
#include "port/speech.h"
#include "port/tr.h"
#include "shared/shared.h"

namespace pce {
namespace travel {
namespace {

using namespace game_ui;

// The part of the menu's window that the rooms may fill, and the most room that one gets.
const f32 WIDTH = 1500.0f, HEIGHT = 560.0f, MIDDLE_Y = -20.0f;
const f32 MOST_WIDTH = 300.0f, MOST_HEIGHT = 130.0f;
const f32 TITLE_Y = 370.0f;
const f32 THUMB_X = 690.0f, THUMB_Y = 330.0f;
const int THUMB_SIZE = 384;

struct Shown {
    MapRoom room;
    int column = 0, row = 0;
    f32 x = 0.0f, y = 0.0f;
    std::unique_ptr<Button> button;
};

class RoomMap : public Sheet {
public:
    RoomMap(std::u16string title, std::vector<Shown> rooms, std::function<void()> openList)
        : m_Title(std::move(title)), m_Rooms(std::move(rooms)), m_OpenList(std::move(openList)) {
        int left = 1000, right = -1000, top = 1000, bottom = -1000;
        for (const Shown& shown : m_Rooms) {
            left = std::min(left, shown.column);
            right = std::max(right, shown.column);
            top = std::min(top, shown.row);
            bottom = std::max(bottom, shown.row);
        }
        m_CellWidth = std::min(WIDTH / static_cast<f32>(right - left + 1), MOST_WIDTH);
        m_CellHeight = std::min(HEIGHT / static_cast<f32>(bottom - top + 1), MOST_HEIGHT);
        for (size_t i = 0; i < m_Rooms.size(); i++) {
            Shown& shown = m_Rooms[i];
            shown.x = (static_cast<f32>(shown.column) - static_cast<f32>(left + right) * 0.5f) * m_CellWidth;
            shown.y = MIDDLE_Y - (static_cast<f32>(shown.row) - static_cast<f32>(top + bottom) * 0.5f) * m_CellHeight;
            m_At = shown.room.isHere ? i : m_At;
        }
    }

    bool load(Layouts* layouts, ui::Layer* window) override {
        m_Window = window;
        bool isLoaded = m_Heading.load(layouts) && m_Hand.load(layouts) && layouts->add(&m_Thumb, "Unit_ArtGallery");
        for (Shown& shown : m_Rooms) {
            isLoaded = isLoaded && shown.button->load(layouts);
        }
        return isLoaded;
    }

    void open() override { say(); }

    void work(const SheetInput& input) override {
        const Pointer& pointer = input.pointer;
        size_t to = m_At;
        bool isChosen = (input.pressed & SHEET_A) != 0;
        for (size_t i = 0; i < m_Rooms.size(); i++) {
            if ((pointer.isPress || pointer.isHover) && m_Rooms[i].button->getPlace().isHit(pointer.x, pointer.y)) {
                isChosen = isChosen || (pointer.isPress && (i == m_At || pointer.isMouse));
                to = i;
            }
        }
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack) {
            Play(SOUND_BACK);
            CloseSheet();
            return;
        }
        if ((input.pressed & SHEET_Y) != 0) {
            CloseSheet();
            m_IsListWanted = true;
            return;
        }
        const f32 x = (input.pressed & SHEET_RIGHT) != 0 ? 1.0f : (input.pressed & SHEET_LEFT) != 0 ? -1.0f : 0.0f;
        const f32 y = (input.pressed & SHEET_UP) != 0 ? 1.0f : (input.pressed & SHEET_DOWN) != 0 ? -1.0f : 0.0f;
        if (x != 0.0f || y != 0.0f) {
            to = findNext(x, y);
        }
        if (to != m_At) {
            m_At = to;
            Play(SOUND_MOVE);
            say();
        }
        if (isChosen) {
            if (!m_Rooms[m_At].room.choose) {
                Play(SOUND_CANT);
                return;
            }
            Play(SOUND_CHOOSE);
            m_Chosen = m_Rooms[m_At].room.choose;
            CloseSheet();
        }
    }

    void draw(f32 z) override {
        m_Heading.setDepth(z);
        m_Heading.set(m_Title, u"", 0.0f, TITLE_Y, 0.9f, 0.9f, false, false);
        m_Heading.draw(m_Window);
        for (size_t i = 0; i < m_Rooms.size(); i++) {
            const Shown& shown = m_Rooms[i];
            const bool isWide = m_CellWidth > 200.0f;  // enough for the name of the room
            shown.button->setDepth(z);
            shown.button->set(shown.room.isUnseen ? u"???" : isWide ? shown.room.name : u"", u"", shown.x, shown.y,
                              m_CellWidth * 0.92f / ROW.width, m_CellHeight * 0.8f / ROW.height, i == m_At, shown.room.isUnseen);
            shown.button->draw(m_Window);
        }
        drawThumb(z);
        m_Hand.pointAt(m_Rooms[m_At].x - m_CellWidth * 0.3f, m_Rooms[m_At].y, z + 40.0f);
        m_Hand.draw();
    }

    // What was chosen begins once the map has gone.
    void closed() override {
        HideHelp();
        if (m_Chosen) {
            m_Chosen();
        } else if (m_IsListWanted && m_OpenList) {
            m_OpenList();
        }
    }

private:
    /** The small picture of the room that is picked, once it has been read; those never seen have none. */
    void drawThumb(f32 z) {
        const std::string& room = m_Rooms[m_At].room.room;
        if (m_ThumbRoom != room) {
            m_ThumbRoom = room;
            const std::string path = m_Rooms[m_At].room.isUnseen ? "" : GetThumb(room);
            m_Picture = path.empty() ? nullptr : LoadPicture(path, THUMB_SIZE, true);
            m_IsThumbUp = false;
            m_Thumb.hide();
        }
        if (m_Picture != nullptr && !m_IsThumbUp && m_Picture->put(m_Thumb, nullptr, "Cmn_Dummy_AM")) {
            m_IsThumbUp = true;
            m_ShownPicture = m_Picture;  // (the layout still has the last one until now)
            m_Thumb.show();
            m_Thumb.playPartAnim("Lct_New", "Info_New_Off", 0, false, false, false);
            m_Thumb.playAnim("Unit_ArtGallery_Default", 0, false, false, false);
        }
        SetPlace(m_Thumb, THUMB_X, THUMB_Y, z + 20.0f);
        m_Thumb.update();
    }

    /** The nearest one in that direction, or the same. */
    size_t findNext(f32 x, f32 y) const {
        size_t best = m_At;
        f32 least = FLT_MAX;
        for (size_t i = 0; i < m_Rooms.size(); i++) {
            const f32 ahead = (m_Rooms[i].x - m_Rooms[m_At].x) * x / m_CellWidth + (m_Rooms[i].y - m_Rooms[m_At].y) * y / m_CellHeight;
            const f32 aside = fabsf((m_Rooms[i].x - m_Rooms[m_At].x) * y / m_CellWidth) + fabsf((m_Rooms[i].y - m_Rooms[m_At].y) * x / m_CellHeight);
            if (i != m_At && ahead > 0.1f && ahead + aside * 2.0f < least) {
                least = ahead + aside * 2.0f;
                best = i;
            }
        }
        return best;
    }
    void say() const {
        const MapRoom& room = m_Rooms[m_At].room;
        const char* const about = room.isUnseen ? "Mario hasn't been here yet." : room.isHere ? "Mario is here." : room.choose ? "" : "Mario can't go there now.";
        const std::u16string text = (room.isUnseen ? std::u16string(u"???") : room.name) + (about[0] != '\0' ? u"\n" + features::ToWide(portTr(about)) : u"");
        ShowHelp(text, IsStartMenuUp());
        portSpeechMenu(shared::ToUtf8(text).c_str());
    }

    std::u16string m_Title;
    std::vector<Shown> m_Rooms;
    std::function<void()> m_OpenList, m_Chosen;
    Button m_Heading{KEY};
    Hand m_Hand;
    ui::Layer* m_Window = nullptr;
    ui::Layer m_Thumb;
    std::shared_ptr<Picture> m_Picture, m_ShownPicture;
    std::string m_ThumbRoom;
    bool m_IsThumbUp = false;
    size_t m_At = 0;
    f32 m_CellWidth = 1.0f, m_CellHeight = 1.0f;
    bool m_IsListWanted = false;
};

}  // namespace

bool OpenRoomMap(const std::u16string& title, const std::vector<MapRoom>& rooms, std::function<void()> openList) {
    std::vector<Shown> all;
    for (const MapRoom& room : rooms) {
        const PortAreaRoom* const end = portAreaRooms + portAreaRoomCount;
        const PortAreaRoom* const found = std::find_if(portAreaRooms, end, [&](const PortAreaRoom& known) { return room.room.compare(0, 6, known.map) == 0; });
        const bool isTwice = found != end && std::any_of(all.begin(), all.end(), [&](const Shown& other) { return other.column == found->x && other.row == found->y; });
        if (found == end || isTwice) {
            if (room.choose) {
                return false;
            }
            continue;
        }
        Shown shown;
        shown.room = room;
        shown.column = found->x;
        shown.row = found->y;
        shown.button = std::make_unique<Button>(ROW);
        all.push_back(std::move(shown));
    }
    if (all.size() < 2) {
        return false;
    }
    OpenSheet(std::make_unique<RoomMap>(title, std::move(all), std::move(openList)));
    return true;
}

}  // namespace travel
}  // namespace pce

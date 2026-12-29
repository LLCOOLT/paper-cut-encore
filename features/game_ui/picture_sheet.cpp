// The player's pictures in the game's own menus (sheets.h): as letters of the mailbox, in the frames of the art gallery, and as
// large as the screen the way the gallery shows its drawings.
#include <math.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "framework/package.h"
#include "gfx/lct/locator.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "port/speech.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "sheets.h"
#include "snd/fade.h"
#include "snd/manager.h"
#include "snd/snd.h"

namespace pce {
namespace game_ui {
namespace {

const int FULL_SIZE = 1920, SMALL_SIZE = 384;

void PlaySe(const char* name) {
    if (snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

/** Sets a bone's size and place: from then on it is ours, not the animation's. */
void SetBone(ui::Layer& layer, const char* name, f32 scaleX, f32 scaleY, f32 x, f32 y) {
    ::gfx::lct::Locator* const bone = layer.m_Model != nullptr ? layer.findLocator(name) : nullptr;
    if (bone != nullptr) {
        bone->m_IsEnabled = true;
        bone->m_Scale->setX(scaleX);
        bone->m_Scale->setY(scaleY);
        bone->m_Translate->setX(x);
        bone->m_Translate->setY(y);
    }
}

void Say(const PictureItem& item, size_t at, size_t count) {
    portSpeechMenu(shared::ToUtf8(item.title + (item.note.empty() ? u"" : u", " + item.note) + u", " + features::ToWide(std::to_string(at + 1)) + u" / " +
                                  features::ToWide(std::to_string(count)))
                       .c_str());
}

/** One picture over everything: Unit_Artview, a sheet that takes any picture, with the gallery's line of keys. */
class View {
public:
    bool load(Layouts* layouts) {
        return layouts->add(&m_Ground, "Fade") && layouts->add(&m_Layer, "Unit_Artview") && layouts->add(&m_Keys, "Info_System_Key");
    }
    bool isUp() const { return m_IsUp; }
    void show(std::shared_ptr<Picture> picture, bool isFirst) {
        m_Picture = std::move(picture);
        m_IsPut = m_IsNear = false;
        m_X = m_Y = 0.0f;
        if (isFirst) {
            m_IsUp = true;
            m_Near = 0.0f;
            m_Ground.show();
            m_Ground.playAnim("Fade_Black_In", 0, false, false, false);
            m_Keys.show();
            m_Keys.playAnim("Info_System_Key_TypeL", 1, false, false, false);
            m_Keys.playAnim("Info_System_Key_In", 0, false, false, false);
            PlaySe("SE_SYS_Menu_ArtGallery_Art_In");
        }
    }
    /** Closer or back; true: it was turned to another picture by `turn`, false: it is up still, or has gone. */
    void work(const SheetInput& input, int* turn, bool* isGone) {
        const bool isTap = input.pointer.isPress;
        const bool isKeys = isTap && input.pointer.y < -460.0f && input.pointer.x > 150.0f;
        if ((input.pressed & SHEET_B) != 0 || input.pointer.isBack || (isKeys && input.pointer.x > 700.0f)) {
            *isGone = true;
            m_IsUp = false;
            m_Ground.playAnim("Fade_Black_Out", 0, false, false, false);
            m_Keys.playAnim("Info_System_Key_Out", 0, false, false, false);
            PlaySe("SE_SYS_Menu_ArtGallery_Art_Out");
            return;
        }
        if ((input.pressed & (SHEET_Y | SHEET_A)) != 0 || (isTap && !(isKeys && input.pointer.x < 480.0f))) {
            m_IsNear = !m_IsNear;
            PlaySe(m_IsNear ? "SE_SYS_Menu_ArtGallery_Art_ZoomIn" : "SE_SYS_Menu_ArtGallery_Art_ZoomOut");
        }
        const u32 back = SHEET_L | (m_IsNear ? 0 : SHEET_LEFT), on = SHEET_R | (m_IsNear ? 0 : SHEET_RIGHT);
        *turn = (input.pressed & back) != 0 || input.pointer.side > 0 ? -1
                : (input.pressed & on) != 0 || input.pointer.side < 0 || (isKeys && input.pointer.x < 480.0f) ? 1 : 0;
        if (m_IsNear) {
            m_X -= input.stickX * 24.0f;
            m_Y -= input.stickY * 24.0f;
            m_Y -= static_cast<f32>(input.pointer.rows) * 80.0f;
        }
    }
    void draw(f32 z) {
        if (!m_IsUp && !m_Layer.isShown() && !m_Ground.isShown()) {
            return;
        }
        if (m_IsUp && m_Picture != nullptr && !m_IsPut && m_Picture->put(m_Layer, nullptr, "Cmn_Dummy_AM")) {
            m_IsPut = true;
            m_Layer.show();
            m_Layer.playAnim("Unit_Artview_In", 0, false, false, false);
            m_Shown = m_Picture;
        } else if (!m_IsUp && m_Layer.isShown()) {
            m_Layer.hide();
        }
        if (!m_IsUp && m_Frames++ > 12) {
            m_Ground.hide();
            m_Keys.hide();
            m_Frames = 0;
        }
        m_Near += ((m_IsNear ? 1.0f : 0.0f) - m_Near) * 0.35f;
        if (m_Shown != nullptr && m_Shown->getWidth() > 0) {
            const f32 width = static_cast<f32>(m_Shown->getWidth()), height = static_cast<f32>(m_Shown->getHeight());
            const f32 scale = std::min(1920.0f / width, 1080.0f / height) * (1.0f + m_Near);
            const f32 farX = std::max((width * scale - 1920.0f) * 0.5f, 0.0f), farY = std::max((height * scale - 1080.0f) * 0.5f, 0.0f);
            m_X = std::clamp(m_X, -farX, farX);
            m_Y = std::clamp(m_Y, -farY, farY);
            SetPlace(m_Layer, m_X, m_Y, z + 1.0f, width * scale, height * scale);
        }
        SetPlace(m_Ground, 0.0f, 0.0f, z, 2.0f, 2.0f);
        SetPlace(m_Keys, 0.0f, 0.0f, z + 2.0f);
        m_Ground.update();
        m_Layer.update();
        m_Keys.update();
    }

private:
    ui::Layer m_Ground, m_Layer, m_Keys;
    std::shared_ptr<Picture> m_Picture, m_Shown;
    bool m_IsUp = false, m_IsPut = false, m_IsNear = false;
    f32 m_Near = 0.0f, m_X = 0.0f, m_Y = 0.0f;
    int m_Frames = 0;
};

// ---------------------------------------------------------------------------------------------------------------------
// Letters
// ---------------------------------------------------------------------------------------------------------------------

/** The mailbox's open letter, whose picture is one of the player's. */
class LetterSheet : public Sheet {
public:
    LetterSheet(const std::vector<PictureItem>& items, size_t at) : m_Items(items), m_At(std::min(at, items.size() - 1)) {}

    bool load(Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Letter, "MainMenu_Mail_OpenWdw") || !m_View.load(layouts)) {
            return false;
        }
        window->attach("Lct_IO", &m_Letter);
        return true;
    }

    void open() override {
        m_Letter.show();
        m_Letter.playAnim("MainMenu_Mail_OpenWdw_IconSender_Off", 0, false, false, false);
        m_Letter.playAnim("MainMenu_Mail_OpenWdw_IconMail_Nomal", 1, false, false, false);
        m_Letter.playAnim("MainMenu_Mail_OpenWdw_Image_Off", 3, false, false, false);
        m_Letter.hideLocator("Lct_Scroll");
        m_Letter.hideLocator("Line");
        Print(m_Letter, nullptr, "Txt_MailBody", "mail_00", {});
        // (the letters' own look for this line is of another colour)
        const std::u16string keys = (m_Items.size() > 1 ? u"\ue0e4\ue0e5 " + features::ToWide(portTr("Next")) + u"  " : u"") + u"\ue0e0 " +
                                    features::ToWide(portTr("Full screen")) + u"  \ue0e1 " + features::ToWide(portTr("Back"));
        Print(m_Letter, nullptr, "Txt_Close_Keyassign", "MainMenuCommon_Key_Select",
              {{keys, 0.0f, 690.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT}});
        print();
    }

    void work(const SheetInput& input) override {
        int turn = 0;
        if (m_View.isUp()) {
            bool isGone = false;
            m_View.work(input, &turn, &isGone);
            if (turn != 0 && move(turn)) {
                PlaySe(turn < 0 ? "SE_SYS_Menu_ArtGallery_Art_Select_L" : "SE_SYS_Menu_ArtGallery_Art_Select_R");
                m_View.show(m_Picture, false);
            }
            return;
        }
        const Pointer& pointer = input.pointer;
        const bool isKeys = pointer.isPress && pointer.y < -400.0f, isClose = isKeys && pointer.x > 510.0f;
        const bool isNext = isKeys && pointer.x < 210.0f;
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack || isClose || (pointer.isPress && (fabsf(pointer.x) > 800.0f || fabsf(pointer.y) > 535.0f))) {
            CloseSheet();
            return;
        }
        if ((input.pressed & (SHEET_A | SHEET_Y)) != 0 || (pointer.isPress && !isNext)) {
            if (m_Picture->getState() == Picture::STATE_READY) {
                m_View.show(m_Picture, true);
            } else {
                Play(SOUND_CANT);
            }
            return;
        }
        turn = (input.pressed & (SHEET_L | SHEET_LEFT | SHEET_UP)) != 0 || pointer.side > 0 || pointer.rows > 0   ? -1
               : (input.pressed & (SHEET_R | SHEET_RIGHT | SHEET_DOWN)) != 0 || pointer.side < 0 || pointer.rows < 0 || isNext ? 1
                                                                                                                      : 0;
        if (turn != 0 && move(turn)) {
            Play(SOUND_MOVE);
        }
    }

    void draw(f32 z) override {
        if (!m_IsPut && m_Picture->put(m_Letter, nullptr, "Mail_Temp.01")) {
            m_IsPut = true;
            m_Shown = m_Picture;
            m_Letter.playAnim("MainMenu_Mail_OpenWdw_Image_On", 3, false, false, false);
            m_Letter.showLocator("Temp_Image");
        }
        if (m_Picture->getState() == Picture::STATE_FAILED && !m_IsSaid) {
            m_IsSaid = true;
            Print(m_Letter, nullptr, "Txt_MailBody", "mail_00",
                  {{paper_cut::ToGameText(portTr("This picture can't be read.")), 50.0f, 900.0f, msg::DRAW_FLAG_ORIGIN_CENTER}});
        }
        if (m_Shown != nullptr) {
            // As large as the paper has room for it.
            const f32 width = static_cast<f32>(m_Shown->getWidth()), height = static_cast<f32>(m_Shown->getHeight());
            const f32 scale = std::min(1120.0f / width, 690.0f / height);
            SetBone(m_Letter, "Temp_Image", width * scale / 860.0f, height * scale / 580.0f, 30.0f, -62.0f);  // (its paper isn't in the bone's middle)
        }
        m_View.draw(z + 50.0f);
    }

private:
    bool move(int by) {
        if (m_Items.size() < 2) {
            return false;
        }
        m_At = (m_At + m_Items.size() + static_cast<size_t>(by + static_cast<int>(m_Items.size()))) % m_Items.size();
        print();
        return true;
    }
    void print() {
        const PictureItem& item = m_Items[m_At];
        m_Picture = LoadPicture(item.path, FULL_SIZE);
        m_IsPut = m_IsSaid = false;
        const std::u16string number = m_Items.size() < 2 ? u"" : u"  " + features::ToWide(std::to_string(m_At + 1) + "/" + std::to_string(m_Items.size()));
        Print(m_Letter, nullptr, "Txt_Title", "mail_name_00", {{item.title + number, 0.0f, 690.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE}});
        m_Letter.playAnim(item.note.empty() ? "MainMenu_Mail_OpenWdw_Sender_Off" : "MainMenu_Mail_OpenWdw_Sender_On", 5, false, false, false);
        Print(m_Letter, nullptr, "Txt_Sender", "mail_name_00_from",
              {{item.note, 0.0f, 370.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT}});
        Say(item, m_At, m_Items.size());
    }

    const std::vector<PictureItem> m_Items;
    size_t m_At;
    ui::Layer m_Letter;
    View m_View;
    std::shared_ptr<Picture> m_Picture, m_Shown;  // the one before stays until the next is there
    bool m_IsPut = false, m_IsSaid = false;
};

// ---------------------------------------------------------------------------------------------------------------------
// The gallery
// ---------------------------------------------------------------------------------------------------------------------

/** The Journal's art gallery with pictures of the player: four frames in a row, two rows and what comes in from above and below. */
class GallerySheet : public Sheet {
public:
    GallerySheet(const std::vector<Gallery>& galleries, size_t at) : m_Galleries(galleries), m_Which(std::min(at, galleries.size() - 1)) {}

    bool load(Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Sheet, "MainMenu_Log_Gallery") || !m_Hand.load(layouts) || !m_View.load(layouts)) {
            return false;
        }
        window->attach("Lct_IO", &m_Sheet);
        for (Unit& unit : m_Units) {
            if (!layouts->add(&unit.layer, "Unit_ArtGallery")) {
                return false;
            }
            m_Sheet.attach("Lct_ArtTmb_1", &unit.layer);
        }
        return true;
    }

    void open() override {
        m_Sheet.setScissor("Lct_ScissorTop", "Lct_ScissorBottom");
        m_Sheet.show();
        m_Sheet.playAnim("MainMenu_Log_Gallery_Type_Art", 0, false, false, false);
        m_Sheet.playAnim("MainMenu_Log_Gallery_Art_In", 1, false, false, false);
        m_Sheet.playAnim("MainMenu_Log_Gallery_Artview_Hide", 2, false, false, false);
        m_Sheet.playPartAnim("Lct_Artview", "Unit_Artview_Hide", 0, false, false, false);
        m_Sheet.playPartAnim("Lct_Scroll_Art", "Scroll_L_Type_Log", 0, false, false, false);
        begin();
    }

    void work(const SheetInput& input) override {
        const Gallery& gallery = m_Galleries[m_Which];
        const int count = static_cast<int>(gallery.items.size());
        if (m_View.isUp()) {
            int turn = 0;
            bool isGone = false;
            m_View.work(input, &turn, &isGone);
            if (turn != 0 && count > 1) {
                m_Cursor = (m_Cursor + turn + count) % count;
                PlaySe(turn < 0 ? "SE_SYS_Menu_ArtGallery_Art_Select_L" : "SE_SYS_Menu_ArtGallery_Art_Select_R");
                m_View.show(m_Full = LoadPicture(gallery.items[static_cast<size_t>(m_Cursor)].path, FULL_SIZE), false);
                printName();
            }
            return;
        }
        const Pointer& pointer = input.pointer;
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack || (pointer.isPress && pointer.y < -340.0f && pointer.x > 400.0f)) {
            CloseSheet();
            return;
        }
        const int turn = (input.pressed & SHEET_L) != 0 || pointer.side > 0 ? -1 : (input.pressed & SHEET_R) != 0 || pointer.side < 0 ? 1 : 0;
        if (turn != 0 && m_Galleries.size() > 1) {
            m_Which = (m_Which + m_Galleries.size() + static_cast<size_t>(turn + 1) - 1) % m_Galleries.size();
            Play(SOUND_CHOOSE);
            begin();
            return;
        }
        if (count == 0) {
            return;
        }
        if (pointer.isPress || pointer.isHover) {
            for (int i = 0; i < count; i++) {
                const f32 x = m_X + m_StepX * static_cast<f32>(i % COLUMNS), y = m_Y - m_StepY * static_cast<f32>(i / COLUMNS) + m_Scroll;
                if (fabsf(pointer.x - x) < 175.0f && fabsf(pointer.y - y) < 185.0f && y > -330.0f) {
                    choose(i);
                    if (pointer.isPress) {
                        look();
                    }
                    return;
                }
            }
        }
        if ((input.pressed & SHEET_A) != 0) {
            look();
            return;
        }
        if ((input.pressed & SHEET_X) != 0 && gallery.onX) {
            gallery.onX(gallery.items[static_cast<size_t>(m_Cursor)].path);
            return;
        }
        int to = m_Cursor - pointer.rows * COLUMNS;
        if ((input.pressed & SHEET_LEFT) != 0) {
            to = m_Cursor - 1;
        } else if ((input.pressed & SHEET_RIGHT) != 0) {
            to = m_Cursor + 1;
        } else if ((input.pressed & SHEET_UP) != 0 && m_Cursor >= COLUMNS) {
            to = m_Cursor - COLUMNS;
        } else if ((input.pressed & SHEET_DOWN) != 0 && m_Cursor / COLUMNS < (count - 1) / COLUMNS) {
            to = m_Cursor + COLUMNS;
        }
        choose(std::clamp(to, 0, count - 1));
    }

    void draw(f32 z) override {
        const std::vector<PictureItem>& items = m_Galleries[m_Which].items;
        const int count = static_cast<int>(items.size());
        const nn::util::Vector3f &first = m_Sheet.getLocatorPos("Lct_ArtTmb_1", nullptr), &second = m_Sheet.getLocatorPos("Lct_ArtTmb_2", nullptr),
                                 &third = m_Sheet.getLocatorPos("Lct_ArtTmb_3", nullptr);
        if (second.GetX() - first.GetX() > 100.0f && first.GetY() - third.GetY() > 100.0f) {
            m_X = first.GetX();
            m_Y = first.GetY();
            m_StepX = second.GetX() - first.GetX();
            m_StepY = first.GetY() - third.GetY();
        }
        const f32 target = m_StepY * static_cast<f32>(m_Row);
        m_Scroll += fabsf(target - m_Scroll) < 1.0f ? target - m_Scroll : (target - m_Scroll) * 0.3f;
        const int top = static_cast<int>(floorf(m_Scroll / m_StepY)) - 1;
        for (int i = 0; i < UNITS; i++) {
            // Each frame keeps its picture while its row is near; one that has gone out comes in again at the other side.
            const int row = top + ((i / COLUMNS - top) % ROWS + ROWS) % ROWS, at = row * COLUMNS + i % COLUMNS;
            Unit& unit = m_Units[i];
            if (row < 0 || at >= count) {
                unit.layer.hide();
                unit.at = -1;
                continue;
            }
            if (unit.at != at) {
                unit.at = at;
                unit.isShown = unit.isSelected = false;
                unit.picture = LoadPicture(items[static_cast<size_t>(at)].path, SMALL_SIZE, true);
                unit.layer.hide();
            }
            if (!unit.isShown && unit.picture->put(unit.layer, nullptr, "Cmn_Dummy_AM")) {
                unit.isShown = true;
                unit.shown = unit.picture;
                unit.layer.show();
                unit.layer.playPartAnim("Lct_New", "Info_New_Off", 0, false, false, false);
                unit.layer.playAnim("Unit_ArtGallery_Default", 0, false, false, false);
            }
            const bool isSelected = at == m_Cursor;
            if (unit.isShown && unit.isSelected != isSelected) {
                unit.isSelected = isSelected;
                unit.layer.playAnim(isSelected ? "Unit_ArtGallery_Select" : "Unit_ArtGallery_Default", 0, false, false, false);
            }
            SetPlace(unit.layer, m_StepX * static_cast<f32>(i % COLUMNS), m_Scroll - m_StepY * static_cast<f32>(row), 0.0f);
        }
        SetScrollBar(m_Sheet, "Lct_Scroll_Art", "Scroll_L", m_Row, (count + COLUMNS - 1) / COLUMNS, 1);
        if (count > 0 && !m_View.isUp()) {
            m_Hand.pointAt(m_X + m_StepX * static_cast<f32>(m_Cursor % COLUMNS) - 160.0f,
                           m_Y - m_StepY * static_cast<f32>(m_Cursor / COLUMNS) + m_Scroll, z + 10.0f);
        } else {
            m_Hand.hide();
        }
        m_Hand.draw();
        m_View.draw(z + 50.0f);
    }

private:
    static const int COLUMNS = 4, ROWS = 4, UNITS = COLUMNS * ROWS;
    struct Unit {
        ui::Layer layer;
        std::shared_ptr<Picture> picture, shown;
        int at = -1;
        bool isShown = false, isSelected = false;
    };

    void begin() {
        m_Cursor = m_Row = 0;
        m_Scroll = 0.0f;
        for (Unit& unit : m_Units) {
            unit.at = -1;
            unit.layer.hide();
        }
        std::u16string keys = m_Galleries.size() > 1 ? u"\ue0e4\ue0e5 " + m_Galleries[(m_Which + 1) % m_Galleries.size()].title : u"";
        if (m_Galleries[m_Which].onX && !m_Galleries[m_Which].items.empty()) {
            keys += (keys.empty() ? u"\ue0e2 " : u"  \ue0e2 ") + m_Galleries[m_Which].xName;
        }
        if (!keys.empty()) {
            Print(m_Sheet, nullptr, "Txt_Select_Keyassign", "MainMenuCommon_Key_Select", {{keys, 0.0f, 420.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE}});
        }
        printName();
    }
    void printName() {
        const Gallery& gallery = m_Galleries[m_Which];
        std::u16string title = gallery.title, text = gallery.empty;
        if (!gallery.items.empty()) {
            const PictureItem& item = gallery.items[static_cast<size_t>(m_Cursor)];
            title += features::ToWide("  " + std::to_string(m_Cursor + 1) + "/" + std::to_string(gallery.items.size()));
            text = item.title;
            if (CountLetters(text + item.note) < 30) {  // (the place holds 32)
                text += item.note.empty() ? u"" : u"  " + item.note;
            } else {
                title += u"  " + item.note;
            }
            Say(item, static_cast<size_t>(m_Cursor), gallery.items.size());
        } else {
            portSpeechMenu(shared::ToUtf8(gallery.title + u". " + text).c_str());
        }
        Print(m_Sheet, nullptr, "Txt_Title_Art", "MainMenuLog_List_Title07", {{title, 0.0f, 620.0f, msg::DRAW_FLAG_CENTERED}});
        Print(m_Sheet, nullptr, "Txt_Art_Stage_title", "MainMenuLog_Gallery_Art_Stage", {{text, 0.0f, 530.0f, msg::DRAW_FLAG_CENTERED}});
        m_Row = m_Cursor / COLUMNS;
    }
    void choose(int at) {
        if (at != m_Cursor) {
            m_Cursor = at;
            Play(SOUND_MOVE);
            printName();
        }
    }
    void look() { m_View.show(m_Full = LoadPicture(m_Galleries[m_Which].items[static_cast<size_t>(m_Cursor)].path, FULL_SIZE), true); }

    const std::vector<Gallery> m_Galleries;
    size_t m_Which;
    ui::Layer m_Sheet;
    Unit m_Units[UNITS];
    Hand m_Hand;
    View m_View;
    std::shared_ptr<Picture> m_Full;
    int m_Cursor = 0, m_Row = 0;
    f32 m_Scroll = 0.0f, m_X = -600.0f, m_Y = 88.0f, m_StepX = 390.0f, m_StepY = 400.0f;
};

}  // namespace

void OpenPictures(const std::vector<PictureItem>& items, size_t at) {
    if (!items.empty()) {
        OpenSheet(std::make_unique<LetterSheet>(items, at));
    }
}

void OpenGalleries(const std::vector<Gallery>& galleries, size_t at) {
    if (!galleries.empty()) {
        OpenSheet(std::make_unique<GallerySheet>(galleries, at));
    }
}

}  // namespace game_ui
}  // namespace pce

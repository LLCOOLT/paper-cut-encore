// The Wardrobe's page (wardrobe_page.h).
#include "wardrobe_page.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "features/cosmetics_rules.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/anim/anim_set.h"
#include "hud/hud.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "port/cosmetics.h"
#include "port/costume.h"
#include "port/luigi.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/speech.h"
#include "port/tr.h"
#include "port/wardrobe_rows.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "ui/manager.h"
#include "ui/ui.h"
#include "wardrobe/picker.h"
#include "wardrobe/stage.h"

namespace pce {
namespace wardrobe_page {
namespace {

using namespace game_ui;
using features::GetText;
using paper_cut::ToGameText;

const int LINES = 5;
const f32 LINE_TOP = 26.0f, LINE_STEP = 62.0f, LINE_X = -22.0f;
const f32 SCALE_X = 0.885f, SCALE_Y = 0.56f;
const f32 VALUE_LEFT = 90.0f, VALUE_MIDDLE = 300.0f;  // where a row's value begins, and between its two sides
// The window with the rows, that of the game's own lists, over the lower half of the sheet: as wide as ever, but lower.
const f32 LIST_Y = -135.0f, LIST_SCALE_X = 1.02f, LIST_SCALE_Y = 0.62f, LIST_DEPTH = 45.0f;
const f32 LINE_DEPTH = 60.0f, SLIDER_DEPTH = 80.0f, HAND_DEPTH = 120.0f;
const int LIST_PARTS = 10;  // rows of its own, which these aren't
const f32 STAGE_X = 32.0f, STAGE_FEET = 126.0f;  // the middle of the curtains and the floor

/** What the partners' page has and this one hasn't. */
const char* const NOT_HERE[] = {"Txt_Name", "Common_Hp", "Rank", "Skill", "Arrow", "Arrow_L", "Arrow_R", "Txt_Skill_Title", "Txt_Rank", "Icon_Rank_Party",
                                "Arrow_Party", "PartyChange_Access", "Base_PartyChange", "Txt_Perty_Change", "Txt_Key"};
/** The button of the rows without its body: a line of text. */
const char* const ROW_BODY[] = {"Default", "Btn_Default", "Btn_Select", "Btn_Light", "Btn_Light_Disable", "Btn_SoundOn", "Sdw"};
ButtonKind MakeHeading() {
    ButtonKind kind = ROW;
    kind.hidden.insert(kind.hidden.end(), std::begin(ROW_BODY), std::end(ROW_BODY));
    return kind;
}
const ButtonKind& GetHeading() {
    static const ButtonKind s_Kind = MakeHeading();
    return s_Kind;
}

/** Any one colour of the settings, such as the controller's light: the picker is there for it alone. */
struct Other {
    const char* label = nullptr;  // English; null: it is a part of the Wardrobe
    unsigned (*get)() = nullptr;
    void (*set)(unsigned rgb) = nullptr;
};

struct Line {
    Button button{ROW}, heading{GetHeading()};
};

struct Colour {
    f32 hue = 0.0f, saturation = 0.0f, brightness = 0.0f;  // 0 to 360, 0 to 1, 0 to 1
};
unsigned ToRgb(const Colour& colour) {
    const auto part = [&](f32 n) {
        const f32 k = fmodf(n + colour.hue / 60.0f, 6.0f);
        const f32 v = colour.brightness * (1.0f - colour.saturation * std::max(0.0f, std::min({k, 4.0f - k, 1.0f})));
        return static_cast<unsigned>(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f));
    };
    return part(5.0f) << 16 | part(3.0f) << 8 | part(1.0f);
}
/** `was`: what a grey has no hue of its own for. */
Colour FromRgb(unsigned rgb, const Colour& was) {
    const f32 r = (rgb >> 16 & 255) / 255.0f, g = (rgb >> 8 & 255) / 255.0f, b = (rgb & 255) / 255.0f;
    const f32 high = std::max({r, g, b}), range = high - std::min({r, g, b});
    Colour colour = {was.hue, high > 0.0f ? range / high : was.saturation, high};
    if (range > 0.001f) {
        colour.hue = high == r ? 60.0f * fmodf((g - b) / range + 6.0f, 6.0f) : high == g ? 60.0f * ((b - r) / range + 2.0f) : 60.0f * ((r - g) / range + 4.0f);
    }
    return colour;
}

const PortWardrobeRow* GetRows(int* count) {
    int changed = 0;
    return portWardrobeRows(count, &changed);
}

/** Whether left and right do something on the row. */
bool CanTurn(const PortWardrobeRow& row) {
    switch (row.kind) {
    case PORT_WARD_PICKER:
    case PORT_WARD_STICK:
    case PORT_WARD_PEEL:
    case PORT_WARD_LOOK_SAVE:
    case PORT_WARD_LOOK_OVER:
    case PORT_WARD_LOOK_RENAME:
    case PORT_WARD_LOOK_DELETE:
        return false;
    }
    return true;
}

// The field beside the figure: every shade of the hue, the saturation to the right and the brightness upwards, as Paper Cut's
// own picker has it. A press takes the colour there; the ring is on the one that is worn.
const f32 FIELD_X = -640.0f, FIELD_Y = 255.0f, FIELD_WIDTH = 240.0f, FIELD_HEIGHT = 130.0f, FIELD_EDGE = 5.0f;  // its upper left corner
const int FIELD_FINE = 48;
int s_FieldFrames = 0;  // it is painted for as long as the page asks for it
Colour s_FieldColour;

void PaintField(hud::Canvas& canvas) {
    if (s_FieldFrames <= 0) {
        return;
    }
    s_FieldFrames--;
    static std::shared_ptr<const std::vector<u8>> s_Shades;
    static f32 s_Hue = -1.0f;
    static u64 s_Number = 0x57415244u << 8;
    if (s_Shades == nullptr || s_Hue != s_FieldColour.hue) {
        s_Hue = s_FieldColour.hue;
        s_Number++;
        auto shades = std::make_shared<std::vector<u8>>(FIELD_FINE * FIELD_FINE * 4);
        for (int y = 0; y < FIELD_FINE; y++) {
            for (int x = 0; x < FIELD_FINE; x++) {
                const unsigned rgb = ToRgb({s_Hue, x / (FIELD_FINE - 1.0f), 1.0f - y / (FIELD_FINE - 1.0f)});
                u8* const p = &(*shades)[(y * FIELD_FINE + x) * 4];
                p[0] = static_cast<u8>(rgb >> 16);
                p[1] = static_cast<u8>(rgb >> 8);
                p[2] = static_cast<u8>(rgb);
                p[3] = 255;
            }
        }
        s_Shades = shades;
    }
    const f32 left = 960.0f + FIELD_X, top = 540.0f - FIELD_Y;
    hud::ImageStyle style;
    style.cacheId = s_Number;
    canvas.setPlain(true);
    canvas.box(left - FIELD_EDGE, top - FIELD_EDGE, FIELD_WIDTH + 2.0f * FIELD_EDGE, FIELD_HEIGHT + 2.0f * FIELD_EDGE, 0.0f, 0x302820ff);
    canvas.image(left, top, FIELD_WIDTH, FIELD_HEIGHT, FIELD_FINE, FIELD_FINE, s_Shades, style);
    const f32 x = left + s_FieldColour.saturation * FIELD_WIDTH, y = top + (1.0f - s_FieldColour.brightness) * FIELD_HEIGHT;
    canvas.box(x - 11.0f, y - 11.0f, 22.0f, 22.0f, 11.0f, ToRgb(s_FieldColour) << 8 | 0xffu, 0xffffffff, 4.0f);
    canvas.setPlain(false);
}
hud::Painter s_FieldPainter(PaintField);

enum PickerRow { PICK_HUE, PICK_SATURATION, PICK_BRIGHTNESS, PICK_NAMED, PICK_OWN, PICK_COUNT };
const int SLIDERS = 3;

class Page : public Sheet {
public:
    explicit Page(const char* section) : m_Section(section != nullptr ? section : "") {}
    explicit Page(int slot) : m_Slot(slot), m_IsForPicker(true) {}
    explicit Page(const Other& other) : m_IsForPicker(true), m_Other(other) {}

    bool load(Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Page, "MainMenu_Party") || !layouts->add(&m_List, "Wdw_Select_ItemL") || !m_Hand.load(layouts)) {
            return false;
        }
        window->attach("Lct_IO", &m_Page);
        for (Line& line : m_Lines) {
            if (!line.button.load(layouts) || !line.heading.load(layouts)) {
                return false;
            }
        }
        if (!layouts->add(&m_Bar, "Info_Status")) {
            return false;
        }
        for (ui::Layer& slider : m_Sliders) {
            if (!layouts->add(&slider, "Wdw_Setting_Bright")) {
                return false;
            }
        }
        return true;
    }

    void open() override {
        m_List.show();
        for (int i = 1; i <= LIST_PARTS; i++) {
            char name[16];
            snprintf(name, sizeof(name), "Lct_Pos_%02d", i);
            m_List.hideLocator(name);
        }
        m_List.hideLocator("Txt_Key");
        m_List.playAnim("Wdw_Select_ItemL_In", 0, false, false, false);
        m_List.playAnim("Wdw_Select_ItemL_Scroll_In", 4, false, false, false);
        for (Line& line : m_Lines) {
            line.button.setDepth(LINE_DEPTH);
            line.heading.setDepth(LINE_DEPTH);
        }
        m_Page.show();
        for (const char* part : NOT_HERE) {
            m_Page.hideLocator(part);
        }
        portWardrobeRowsOpened();
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        for (int i = 0; i < count; i++) {
            if (!m_Section.empty() && strstr(rows[i].label, m_Section.c_str()) != nullptr) {
                m_Cursor = i;
                break;
            }
        }
        m_First = std::clamp(m_Cursor, 0, std::max(count - LINES, 0));
        if (m_Cursor < count && portWardrobeHeading(&rows[m_Cursor]) != 0) {
            move(1);
        }
        if (m_IsForPicker) {
            openPicker(m_Slot);
        }
    }

    void work(const SheetInput& input) override {
        m_Slot >= 0 ? workPicker(input) : workRows(input);
    }

    void draw(f32 z) override {
        for (const char* part : NOT_HERE) {
            m_Page.hideLocator(part);
        }
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        m_Cursor = std::clamp(m_Cursor, 0, std::max(count - 1, 0));
        m_First = std::clamp(m_First, std::max(m_Cursor - LINES + 1, 0), std::max(m_Cursor, 0));
        m_Slot >= 0 ? showPicker() : showRows(rows, count);
        bool isPointed = false;
        for (Line& line : m_Lines) {
            line.button.draw(&m_Page);
            line.heading.draw(&m_Page);
        }
        const int at = m_Slot >= 0 ? m_Pick : m_Cursor - m_First;
        f32 x = 0.0f, y = 0.0f;
        if (at >= 0 && at < LINES && m_Lines[at].button.getHandPlace(&x, &y)) {
            m_Hand.pointAt(x, y, z + HAND_DEPTH);
            isPointed = true;
        }
        if (!isPointed) {
            m_Hand.hide();
        }
        m_Hand.draw();
        m_List.m_Matrix = m_Page.m_Matrix;
        SetPlace(m_List, 0.0f, LIST_Y, LIST_DEPTH, LIST_SCALE_X, LIST_SCALE_Y);
        m_Slot >= 0 ? SetScrollBar(m_List, "Lct_Scroll", "Scroll_S", 0, LINES, LINES) : SetScrollBar(m_List, "Lct_Scroll", "Scroll_S", m_First, count, LINES);
        m_List.update();
        drawSliders();
        if (m_Slot >= 0) {
            s_FieldColour = m_Colour;
            s_FieldFrames = 2;
        }
        const PortWardrobeRow* const row = count > 0 ? &rows[m_Cursor] : nullptr;
        if (row != nullptr) {
            const int who = row->show == PORT_WARD_SHOW_HUD       ? static_cast<int>(wardrobe::STAGE_NOBODY)
                            : row->show == PORT_WARD_SHOW_PARTNER ? row->party
                            : row->show == PORT_WARD_SHOW_PEACH   ? static_cast<int>(wardrobe::STAGE_PEACH)
                                                                  : static_cast<int>(wardrobe::STAGE_PLAYER);
            drawBar(who == wardrobe::STAGE_NOBODY && m_Other.label == nullptr);
            if (who != wardrobe::STAGE_NOBODY && m_Other.label == nullptr) {  // (nobody wears the controller's light)
                // (Flurrie and Bowser fill it)
                const bool isBig = who == pouch::PARTY_CLOUD || (who == wardrobe::STAGE_PLAYER && portPlayAs() == PORT_PLAY_AS_BOWSER);
                wardrobe::ShowOnStage(who, 960.0f + STAGE_X, 540.0f - STAGE_FEET, isBig ? 30.0f : 52.0f, z + 40.0f);
            }
        }
    }

    void closed() override {
        s_FieldFrames = 0;
        m_Hand.hide();
        s_IsOpen = false;
    }

    static bool s_IsOpen;

private:
    /** Whose rows these are, or which part's colour is mixed, on the plate over them. */
    void showTitle(const std::u16string& title) {
        if (title != m_Title && Print(m_List, nullptr, "Txt_Title", "Wdw_Select_Item_Title_00", {{title, 0.0f, 760.0f, msg::DRAW_FLAG_CENTERED}},
                                      LIST_SCALE_X / LIST_SCALE_Y)) {
            m_Title = title;
        }
    }

    /** The picture of the partner that the game's own bar has. */
    static f32 GetPartnerIcon() {
        ui::Layer* const own = ui::g_Manager != nullptr ? ui::g_Manager->findBind("Info_Status") : nullptr;
        ui::BindModel* const model = own != nullptr && own->m_Model != nullptr ? own->findPartModel("Lct_Hp_Party") : nullptr;
        ::gfx::ModelAnim* const anim = model != nullptr ? model->m_Obj->m_AnimSet->m_Anims[2].get() : nullptr;
        return anim != nullptr && anim->m_FrameCtrl != nullptr ? anim->m_FrameCtrl->m_Frame : 1.0f;
    }

    /** The status bar on the stage, a second one of the game's with the file's own numbers: the colours are on its pictures. */
    void drawBar(bool isShown) {
        if (!isShown || pouch::g_PouchData == nullptr) {
            if (m_IsBarUp) {
                m_IsBarUp = false;
                m_Bar.hide();
            }
            return;
        }
        if (!m_IsBarUp) {
            m_IsBarUp = true;
            const pouch::PouchData& pouch = *pouch::g_PouchData;
            m_Bar.show();
            const auto still = [&](const char* anim, s32 channel) {
                m_Bar.playAnim(anim, channel, false, false, false);
                m_Bar.setAnimEnd(channel);
            };
            still("Info_Status_In", 0);
            still("Info_Status_Coin_Out", 1);
            still("Info_Status_Change_SpSkill", 6);
            m_Bar.playAnim("Info_Status_SpSkill_Open", 2, false, false, false);
            m_Bar.setAnimFrame(2, static_cast<f32>(pouch.maxAp / 100));
            m_Bar.playAnim("Info_Status_SpSkill_Use", 3, false, false, false);
            m_Bar.setAnimFrame(3, 0.0f);
            const auto piece = [&](const char* part, const char* anim, s32 now, s32 most) {
                m_Bar.playPartAnim(part, anim, 0, false, false, false);
                m_Bar.playPartAnim(part, "Unit_Status_Change", 1, false, false, false);
                m_Bar.setPartAnimEnd(part, 1);
                for (const char* node : {"Txt_1", "Txt_1_Sdw"}) {
                    m_Bar.setPartText(part, node, "Info_Status_00", most, 0, 0, 0);
                }
                for (const char* node : {"Txt_2", "Txt_2_Sdw"}) {
                    m_Bar.setPartText(part, node, "Info_Status_01", now, 0, 0, 0);
                }
            };
            piece("Lct_Hp_MAR", "Unit_Status_Hp", pouch.hp, pouch.maxHp);
            m_Bar.playPartAnim("Lct_Hp_MAR", "Unit_Status_Hp_Icon", 2, false, false, false);
            m_Bar.setPartAnimSpeed("Lct_Hp_MAR", 2, 0.0f);
            m_Bar.setPartAnimFrame("Lct_Hp_MAR", 2, 0.0f);
            piece("Lct_Fp", "Unit_Status_FP", pouch.fp, pouch.maxFp);
            const s32 party = pouch.followingParty;
            if (party > 0 && party < pouch::PARTY_COUNT) {
                piece("Lct_Hp_Party", "Unit_Status_Hp", pouch.party[party].hp, pouch.party[party].maxHp);
                m_Bar.playPartAnim("Lct_Hp_Party", "Unit_Status_Hp_Icon", 2, false, false, false);
                m_Bar.setPartAnimSpeed("Lct_Hp_Party", 2, 0.0f);
                m_Bar.setPartAnimFrame("Lct_Hp_Party", 2, GetPartnerIcon());
            } else {
                m_Bar.hideLocator("Lct_Hp_Party");
            }
            m_Bar.playPartAnim("Lct_Sp", "Info_Status_Gauge_SpSkill_Hide", 0, false, false, false);
            for (const char* part : {"Lct_Key", "Lct_KeyAssign_1", "Lct_KeyAssign_2", "Sp_Base", "Sp_Sdw", "Glow_Sp", "Txt_Sp", "Txt_Sp_Sdw", "IO_Coin", "Sdw"}) {
                m_Bar.hideLocator(part);
            }
        }
        m_Bar.m_Matrix = m_Page.m_Matrix;
        SetPlace(m_Bar, BAR_X, BAR_Y + (m_Slot >= 0 ? BAR_OVER_FIELD : 0.0f), SLIDER_DEPTH, BAR_SCALE, BAR_SCALE);
        m_Bar.update();
    }
    static constexpr f32 BAR_X = 160.0f, BAR_Y = -100.0f, BAR_SCALE = 0.75f, BAR_OVER_FIELD = 33.0f;

    // --- The rows -------------------------------------------------------------------------------------------------------

    void say(const char* text) {
        m_Said = text;
        m_SaidRow = text != nullptr ? m_Cursor : -1;
    }

    bool move(int by) {
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        for (int to = m_Cursor + by; to >= 0 && to < count; to += by) {
            if (portWardrobeHeading(&rows[to]) == 0) {
                m_Cursor = to;
                return true;
            }
        }
        return false;
    }

    /** To the next heading's rows. */
    void jump(int by) {
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        int at = m_Cursor;
        while (at > 0 && rows[at].kind != PORT_WARD_HEADING) {
            at--;
        }
        for (int left = by < 0 ? 1 : count; at + by >= 0 && at + by < count && left > 0;) {
            at += by;
            left = rows[at].kind == PORT_WARD_HEADING ? 0 : left;
        }
        if (at >= 0 && at < count && rows[at].kind == PORT_WARD_HEADING) {
            m_Cursor = at;
            move(1);
            m_First = std::clamp(at, 0, std::max(count - LINES, 0));
            Play(SOUND_MOVE);
        }
    }

    void turn(const PortWardrobeRow& row, int by) {
        const char* said = nullptr;
        const bool isDone = features::IsInGame() && portWardrobeRowStep(&row, by, &said) != 0;
        say(said);
        Play(isDone ? SOUND_MOVE : SOUND_CANT);
    }

    void choose(const PortWardrobeRow& row) {
        int isDone = 0;
        const char* said = nullptr;
        switch (row.kind) {
        case PORT_WARD_PICKER:
            openPicker(-1);
            return;
        case PORT_WARD_LOOK_SAVE:
        case PORT_WARD_LOOK_OVER:
        case PORT_WARD_LOOK_RENAME:
        case PORT_WARD_LOOK_DELETE:
            said = portWardrobeLookAct(m_Cursor, &isDone);
            break;
        case PORT_WARD_STICK:
        case PORT_WARD_PEEL: {
            // (A only: left and right never stick one)
            const bool isPeel = row.kind == PORT_WARD_PEEL;
            said = portStickerWhyNot(isPeel);
            isDone = said == nullptr && (isPeel ? portStickerPeel() : portStickerStick()) != 0;
            said = isDone != 0 || said != nullptr ? said : "Can't do that now.";
            break;
        }
        default:
            if (row.kind == PORT_WARD_SLOT && portCosmeticsChoice(row.slot) == cosmetics::kCustom) {
                openPicker(row.slot);  // the part's own colour is mixed there
            } else {
                turn(row, 1);
            }
            return;
        }
        say(said);
        Play(isDone != 0 ? SOUND_CHOOSE : SOUND_CANT);
    }

    void workRows(const SheetInput& input) {
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        const Pointer& pointer = input.pointer;
        if (count == 0 || (input.pressed & SHEET_B) != 0 || pointer.isBack) {
            CloseSheet();
            return;
        }
        const int wasRow = m_Cursor;
        if ((input.pressed & (SHEET_L | SHEET_R)) != 0 || pointer.side != 0) {
            jump((input.pressed & SHEET_R) != 0 || pointer.side < 0 ? 1 : -1);
        } else if (pointer.rows != 0) {
            for (int i = 0; i < abs(pointer.rows); i++) {
                move(pointer.rows > 0 ? -1 : 1);
            }
        } else if ((input.pressed & (SHEET_UP | SHEET_DOWN)) != 0) {
            if (move((input.pressed & SHEET_UP) != 0 ? -1 : 1)) {
                Play(SOUND_MOVE);
            }
        } else if ((input.pressed & (SHEET_LEFT | SHEET_RIGHT)) != 0) {
            if (CanTurn(rows[m_Cursor])) {
                turn(rows[m_Cursor], (input.pressed & SHEET_LEFT) != 0 ? -1 : 1);
            }
        } else if ((input.pressed & SHEET_A) != 0) {
            choose(rows[m_Cursor]);
        } else if (const int line = findLine(pointer); line >= 0 && m_First + line < count && portWardrobeHeading(&rows[m_First + line]) == 0) {
            const bool isNew = m_Cursor != m_First + line;
            m_Cursor = m_First + line;
            if (pointer.isPress && pointer.x > VALUE_LEFT && CanTurn(rows[m_Cursor])) {
                turn(rows[m_Cursor], pointer.x < VALUE_MIDDLE ? -1 : 1);
            } else if (pointer.isPress && !isNew) {
                choose(rows[m_Cursor]);
            } else if (isNew) {
                Play(SOUND_MOVE);
            }
        }
        if (m_Cursor < m_First || m_Cursor >= m_First + LINES) {
            m_First = m_Cursor < m_First ? m_Cursor : m_Cursor - LINES + 1;
        }
        if (wasRow != m_Cursor) {
            say(nullptr);
        }
        if (m_Slot < 0) {
            char text[512];
            portWardrobeRowHelp(m_Cursor, m_SaidRow == m_Cursor ? m_Said : nullptr, text, sizeof(text));
            help(ToGameText(text), rows[m_Cursor].label);
        }
    }

    int findLine(const Pointer& pointer) const {
        for (int i = 0; i < LINES && (pointer.isPress || pointer.isHover); i++) {
            if (Place{LINE_X, LINE_TOP - LINE_STEP * i, ROW.width * SCALE_X, LINE_STEP}.isHit(pointer.x, pointer.y)) {
                return i;
            }
        }
        return -1;
    }

    /** The help window's text, and the row's name with it read aloud when it is another. */
    void help(const std::u16string& text, const char* name) {
        ShowHelp(text, true);
        if (text != m_Help) {
            m_Help = text;
            portSpeechMenu((std::string(portTrGame(name)) + ". " + paper_cut::ToSpoken(text.c_str(), text.size())).c_str());
        }
    }

    void showLine(int i, const std::u16string& name, const std::u16string& value, bool isHeading, bool isSelected, bool isDim) {
        Line& line = m_Lines[i];
        Button& used = isHeading ? line.heading : line.button;
        (isHeading ? line.button : line.heading).hide();
        used.set(name, value, LINE_X, LINE_TOP - LINE_STEP * i, SCALE_X, SCALE_Y, isSelected, isDim);
    }
    void hideLine(int i) {
        m_Lines[i].button.hide();
        m_Lines[i].heading.hide();
    }

    void showRows(const PortWardrobeRow* rows, int count) {
        static const char* const s_Partners[8] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
        if (count > 0) {
            const PortWardrobeRow& row = rows[m_Cursor];
            showTitle(ToGameText(portTrGame(row.show == PORT_WARD_SHOW_HUD                                              ? "Status bar"
                                            : row.show == PORT_WARD_SHOW_PARTNER && row.party >= 1 && row.party <= 7 ? s_Partners[row.party]
                                            : row.show == PORT_WARD_SHOW_PEACH                                       ? "Peach"
                                                                                                                     : portPlayAsName())));
        }
        for (int i = 0; i < LINES; i++) {
            if (m_First + i >= count) {
                hideLine(i);
                continue;
            }
            const PortWardrobeRow& row = rows[m_First + i];
            const bool isHeading = portWardrobeHeading(&row) != 0;
            // (Mario's rows are those of whoever is played)
            const char* const label = isHeading && strcmp(row.label, "Mario") == 0 ? portPlayAsName() : row.label;
            const char* const value = isHeading ? nullptr : portWardrobeRowValue(&row);
            showLine(i, ToGameText(portTrGame(label)), value != nullptr ? ToGameText(value) : u"", isHeading, m_First + i == m_Cursor,
                     !features::IsInGame() && !isHeading);
        }
    }

    // --- The colour picker ----------------------------------------------------------------------------------------------

    void openPicker(int slot) {
        if (m_Other.label != nullptr) {
            m_Slot = 0;
            m_Colour = FromRgb(m_Other.get(), m_Colour);
            return;
        }
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        for (int i = m_Cursor; slot < 0 && i < count; i++) {
            slot = rows[i].kind == PORT_WARD_SLOT ? rows[i].slot : slot;
        }
        for (int i = 0; slot < 0 && i < count; i++) {
            slot = rows[i].kind == PORT_WARD_SLOT ? rows[i].slot : slot;
        }
        if (slot < 0) {
            Play(SOUND_CANT);
            m_IsForPicker = false;
            return;
        }
        Play(SOUND_CHOOSE);
        takePart(slot);
        m_Pick = PICK_HUE;
    }

    void takePart(int slot) {
        m_Slot = slot;
        m_Colour = FromRgb(portCosmeticsSlotRgb(slot), m_Colour);
        // Whom it dresses stands on the stage.
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        for (int i = 0; i < count; i++) {
            if (rows[i].kind == PORT_WARD_SLOT && rows[i].slot == slot) {
                m_Cursor = i;
            }
        }
    }

    void turnPart(int by) {
        if (m_Other.label != nullptr) {
            return;
        }
        int count = 0;
        const PortWardrobeRow* const rows = GetRows(&count);
        for (int n = 0, i = m_Cursor; n < count; n++) {
            i = (i + by + count) % count;
            if (rows[i].kind == PORT_WARD_SLOT) {
                takePart(rows[i].slot);
                Play(SOUND_MOVE);
                return;
            }
        }
    }

    const char* getLabel() const { return m_Other.label != nullptr ? m_Other.label : portCosmeticsSlotLabel(m_Slot); }
    unsigned getWorn() const { return m_Other.label != nullptr ? m_Other.get() : portCosmeticsSlotRgb(m_Slot); }
    void wear() { m_Other.label != nullptr ? m_Other.set(ToRgb(m_Colour)) : static_cast<void>(portCosmeticsSetRgb(m_Slot, ToRgb(m_Colour))); }
    int countPicks() const { return m_Other.label != nullptr ? static_cast<int>(PICK_OWN) : static_cast<int>(PICK_COUNT); }

    /** The slider's value from 0 to 1. */
    f32& getPart(int slider) { return slider == 0 ? m_Colour.hue : slider == 1 ? m_Colour.saturation : m_Colour.brightness; }
    static f32 getMost(int slider) { return slider == 0 ? 360.0f : 1.0f; }

    void turnPicker(int by) {
        if (m_Pick >= PICK_HUE && m_Pick <= PICK_BRIGHTNESS) {
            const int slider = m_Pick - PICK_HUE;
            f32& value = getPart(slider);
            const f32 step = slider == 0 ? 5.0f : 0.02f;
            value = slider == 0 ? fmodf(value + by * step + 360.0f, 360.0f) : std::clamp(value + by * step, 0.0f, 1.0f);
            wear();
            Play(SOUND_MOVE);
        } else if (m_Pick == PICK_NAMED) {
            // (without the game's own colour, the first, and the one mixed here, the last)
            const int named = cosmetics::kCustom - 1;
            m_Named = (m_Named + by + named) % named;
            m_Colour = FromRgb(cosmetics::kPalette[m_Named + 1].rgb, m_Colour);
            wear();
            Play(SOUND_MOVE);
        }
    }

    /** The part as it is without a choice: the game's own colour, a line by its parts. */
    void takeOff() {
        if (m_Other.label != nullptr) {
            return;
        }
        portCosmeticsSetSlot(m_Slot, cosmetics::outlineSlot(m_Slot) ? cosmetics::kAuto : 0, -1);
        portSettingsSave();
        takePart(m_Slot);
        Play(SOUND_CHOOSE);
    }

    void workPicker(const SheetInput& input) {
        const Pointer& pointer = input.pointer;
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack) {
            Play(SOUND_BACK);
            portSettingsSave();
            m_Slot = -1;
            if (m_IsForPicker) {
                CloseSheet();
            }
            return;
        }
        if ((input.pressed & (SHEET_L | SHEET_R)) != 0 || pointer.side != 0) {
            turnPart((input.pressed & SHEET_R) != 0 || pointer.side < 0 ? 1 : -1);
        } else if ((input.pressed & SHEET_X) != 0) {
            takeOff();
        } else if ((input.pressed & (SHEET_UP | SHEET_DOWN)) != 0 || pointer.rows != 0) {
            const int to = std::clamp(m_Pick + ((input.pressed & SHEET_UP) != 0 || pointer.rows > 0 ? -1 : 1), 0, countPicks() - 1);
            if (to != m_Pick) {
                m_Pick = to;
                Play(SOUND_MOVE);
            }
        } else if ((input.pressed & (SHEET_LEFT | SHEET_RIGHT)) != 0) {
            turnPicker((input.pressed & SHEET_LEFT) != 0 ? -1 : 1);
        } else if ((input.pressed & SHEET_A) != 0) {
            m_Pick == PICK_OWN ? takeOff() : turnPicker(1);
        } else if (pointer.isPress && Place{FIELD_X + FIELD_WIDTH * 0.5f, FIELD_Y - FIELD_HEIGHT * 0.5f, FIELD_WIDTH, FIELD_HEIGHT}.isHit(pointer.x, pointer.y)) {
            m_Colour.saturation = std::clamp((pointer.x - FIELD_X) / FIELD_WIDTH, 0.0f, 1.0f);
            m_Colour.brightness = std::clamp(1.0f - (FIELD_Y - pointer.y) / FIELD_HEIGHT, 0.0f, 1.0f);
            wear();
            Play(SOUND_MOVE);
        } else if (const int line = findLine(pointer); line >= 0 && line < countPicks()) {
            const bool isNew = m_Pick != line;
            m_Pick = line;
            if (pointer.isPress && line >= PICK_HUE && line <= PICK_BRIGHTNESS && pointer.x > SLIDER_X - SLIDER_ROOM) {
                const int slider = line - PICK_HUE;
                getPart(slider) = std::clamp((pointer.x - SLIDER_X) / SLIDER_WIDTH + 0.5f, 0.0f, 1.0f) * getMost(slider);
                m_Colour.hue = fmodf(m_Colour.hue, 360.0f);
                wear();
                Play(SOUND_MOVE);
            } else if (pointer.isPress && line == PICK_OWN) {
                takeOff();
            } else if (pointer.isPress && pointer.x > VALUE_LEFT) {
                turnPicker(pointer.x < VALUE_MIDDLE ? -1 : 1);
            } else if (isNew) {
                Play(SOUND_MOVE);
            }
        }
        help(ToGameText(shared::ToUtf8(GetText(m_Other.label != nullptr ? "PAUSE_TABS_COLOR_HELP" : "WARDROBE_PICKER_HELP")).c_str()), getLabel());
    }

    void showPicker() {
        static const char* const s_Names[PICK_COUNT] = {"WARDROBE_PICKER_HUE", "WARDROBE_PICKER_SATURATION", "WARDROBE_PICKER_BRIGHTNESS",
                                                        "WARDROBE_PICKER_NAMED", "WARDROBE_PICKER_OWN"};
        char code[16];
        snprintf(code, sizeof(code), "  %06X", ToRgb(m_Colour));
        showTitle(ToGameText(portTrGame(getLabel())) + features::ToWide(code));
        for (int i = 0; i < PICK_COUNT; i++) {
            if (i >= countPicks()) {
                hideLine(i);
                continue;
            }
            std::u16string value;
            if (i == PICK_NAMED) {
                const bool isIt = cosmetics::kPalette[m_Named + 1].rgb == getWorn();
                value = isIt ? ToGameText(portTrGame(cosmetics::kPalette[m_Named + 1].name)) : u"\u2192";
            }
            showLine(i, GetText(s_Names[i]), value, false, i == m_Pick, false);
        }
    }

    void drawSliders() {
        static const char* const s_NotHere[] = {"Wdw", "Txt_Title", "Test", "Txt_Key_Select", "Txt_Close_Keyassign"};
        for (int i = 0; i < SLIDERS; i++) {
            ui::Layer& slider = m_Sliders[i];
            slider.m_Matrix = m_Page.m_Matrix;
            if (m_Slot >= 0) {
                if (!m_AreSlidersUp) {
                    slider.show();
                    slider.playAnim("Wdw_Setting_Bright_State", 0, false, false, false);
                    ::gfx::ModelAnim* const anim = slider.m_Model->m_Obj->m_AnimSet->m_Anims[0].get();
                    if (anim != nullptr) {
                        anim->m_Speed = 0.0f;
                    }
                    for (const char* part : s_NotHere) {
                        slider.hideLocator(part);
                    }
                    for (int state = 1; state <= 9; state++) {
                        slider.hideLocator(("Txt_State_" + std::to_string(state)).c_str());
                    }
                }
                slider.setAnimFrame(0, getPart(i) / getMost(i) * 8.0f);
                SetPlace(slider, SLIDER_X, LINE_TOP - LINE_STEP * (PICK_HUE + i) + SLIDER_UP, SLIDER_DEPTH, SLIDER_SCALE, SLIDER_SCALE);
            } else {
                slider.hide();
            }
            slider.update();
        }
        m_AreSlidersUp = m_Slot >= 0;
    }
    static constexpr f32 SLIDER_X = 215.0f, SLIDER_WIDTH = 392.0f, SLIDER_ROOM = 221.0f, SLIDER_SCALE = 0.4f;
    static constexpr f32 SLIDER_UP = 133.0f;  // the bar is that far below the middle of its window, which isn't shown

    const std::string m_Section;
    ui::Layer m_Page, m_List, m_Bar, m_Sliders[SLIDERS];
    Hand m_Hand;
    Line m_Lines[LINES];
    int m_Cursor = 0, m_First = 0;
    const char* m_Said = nullptr;  // what the last press on the row `m_SaidRow` had to say, in English
    int m_SaidRow = -1;
    std::u16string m_Help, m_Title;
    int m_Slot = -1;             // the part whose colour is mixed; none: the rows are shown
    bool m_IsForPicker = false;  // the page is only there for the picker
    int m_Pick = PICK_HUE, m_Named = 0;
    Colour m_Colour;
    bool m_AreSlidersUp = false, m_IsBarUp = false;
    Other m_Other;
};
bool Page::s_IsOpen = false;

}  // namespace

void Open(const char* section) {
    Page::s_IsOpen = true;
    OpenSheet(std::make_unique<Page>(section));
}

bool IsOpen() { return Page::s_IsOpen; }

}  // namespace wardrobe_page
}  // namespace pce

void pce::wardrobe::OpenColourPicker(int slot) {
    features::CloseAllPages();
    wardrobe_page::Page::s_IsOpen = true;
    game_ui::OpenSheet(std::make_unique<wardrobe_page::Page>(slot));
}

/** A row of the settings with one colour: the controller's light. */
extern "C" void portPauseColourOpen(const char* label, unsigned (*get)(void), void (*set)(unsigned rgb)) {
    using namespace pce;
    wardrobe_page::Page::s_IsOpen = true;
    game_ui::OpenSheet(std::make_unique<wardrobe_page::Page>(wardrobe_page::Other{label, get, set}));
}

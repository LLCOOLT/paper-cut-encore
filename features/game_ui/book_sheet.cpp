// Something to read as Luigi's books are (sheets.h): two pages side by side, the marks for the pages above them.
#include <math.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "framework/package.h"
#include "gfx/anim/anim_set.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "port/speech.h"
#include "shared/shared.h"
#include "sheets.h"
#include "snd/fade.h"
#include "snd/manager.h"
#include "snd/snd.h"

namespace pce {
namespace game_ui {
namespace {

const char STYLE[] = "msg_luigi_book1_txt3", TITLE_STYLE[] = "mail_name_00";
const f32 LEFT = -340.0f, WIDTH = 690.0f, LINE = 70.3f;  // (the lines that are ruled on the paper)
const size_t LINES = 7;    // on a page
const int MOST_LETTERS = 250;  // (its text place holds 256)
const int MARKS = 6, TYPES = 5;

void PlaySe(const char* name) {
    if (snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

class BookSheet : public Sheet {
public:
    BookSheet(const std::vector<Book>& books, size_t at) : m_Books(books), m_Which(std::min(at, books.size() - 1)) {}

    bool load(Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Layer, "Wdw_LUGbook")) {
            return false;
        }
        window->attach("Lct_IO", &m_Layer);
        return true;
    }

    void open() override {
        m_Layer.show();
        PlaySe("SE_SYS_Menu_Book_Open");
        begin();
    }

    void work(const SheetInput& input) override {
        const Pointer& pointer = input.pointer;
        const bool isClose = pointer.isPress && ((pointer.y < -340.0f && pointer.x > 350.0f) || fabsf(pointer.y) > 500.0f);
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack || isClose) {
            PlaySe("SE_SYS_Menu_Book_Close");
            CloseSheet();
            return;
        }
        const bool isNextBook = pointer.isPress && pointer.x > 150.0f && fabsf(pointer.y + 215.0f) < 40.0f;
        if (m_Books.size() > 1 && ((input.pressed & (SHEET_L | SHEET_R)) != 0 || isNextBook)) {
            m_Which = (m_Which + ((input.pressed & SHEET_L) != 0 ? m_Books.size() - 1 : 1)) % m_Books.size();
            PlaySe("SE_SYS_Menu_Book_Open");
            begin();
            return;
        }
        const int by = (input.pressed & (SHEET_LEFT | SHEET_UP)) != 0 || pointer.rows > 0 || pointer.side > 0     ? -1
                       : (input.pressed & (SHEET_RIGHT | SHEET_DOWN | SHEET_A)) != 0 || pointer.rows < 0 || pointer.side < 0 ? 1
                       : pointer.isPress                                                                            ? (pointer.x < 0.0f ? -1 : 1)
                                                                                                                    : 0;
        if (by == 0) {
            return;
        }
        const int to = std::clamp(m_Spread + by, 0, countSpreads() - 1);
        if (to == m_Spread) {
            PlaySe("SE_SYS_Menu_Book_Page_Next_NG");
            return;
        }
        PlaySe("SE_SYS_Menu_Book_Page_Next");
        m_Spread = to;
        print();
    }

    void draw(f32) override {}

private:
    typedef std::vector<Words> Page;

    int countSpreads() const { return std::max((static_cast<int>(m_Pages.size()) + 1) / 2, 1); }

    void stopAt(int channel, const char* anim, int frame) {
        m_Layer.playAnim(anim, channel, false, false, false);
        m_Layer.setAnimSpeed(channel, 0.0f);
        m_Layer.setAnimFrame(channel, static_cast<f32>(frame));
    }

    /** Lays the lines out on pages: each part begins one of its own, unless it fits under the one before. */
    void begin() {
        const Book& book = m_Books[m_Which];
        m_Pages.clear();
        m_Said.clear();
        m_Spread = 0;
        for (const BookPart& part : book.parts) {
            size_t row = LINES;
            int letters = 0;
            const auto put = [&](std::vector<Words> words) {
                int more = 0;
                for (const Words& w : words) {
                    more += CountLetters(w.text);
                }
                if (row >= LINES || letters + more > MOST_LETTERS) {
                    m_Pages.emplace_back();
                    m_Said.emplace_back();
                    row = 0;
                    letters = 0;
                }
                letters += more;
                for (Words& w : words) {
                    w.y = -LINE * static_cast<f32>(row);
                    m_Said.back() += w.text + u". ";
                    m_Pages.back().push_back(w);
                }
                row++;
            };
            if (!part.title.empty()) {
                put({{part.title, LEFT, WIDTH, 0, 0.0f, TITLE_STYLE}});
            }
            for (const BookLine& line : part.lines) {
                if (!line.value.empty()) {
                    const f32 valueRoom = CountLetters(line.value) > 12 ? 340.0f : 220.0f;
                    put({{line.text, LEFT, WIDTH - valueRoom - 10.0f, 0},
                         {line.value, LEFT + WIDTH, valueRoom, msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT}});
                    continue;
                }
                for (const std::u16string& piece : BreakLines(m_Layer, nullptr, "Txt_Body_L", STYLE, line.text, WIDTH)) {
                    if (piece.empty() && row >= LINES) {
                        continue;  // (no page begins with an empty line)
                    }
                    put({{piece, LEFT, WIDTH, 0}});
                }
            }
        }
        stopAt(0, "Wdw_LUGbook_Type", static_cast<int>(m_Which) % TYPES);
        const int spreads = countSpreads();
        for (int i = 0; i < MARKS; i++) {
            const std::string mark = "PageIcon_" + std::to_string(i + 1);
            if (spreads > 1 && spreads <= MARKS && i < spreads) {
                m_Layer.showLocator(mark.c_str());
            } else {
                m_Layer.hideLocator(mark.c_str());
            }
        }
        print();
    }

    void print() {
        const Book& book = m_Books[m_Which];
        std::u16string said = book.name + u". ";
        for (int side = 0; side < 2; side++) {
            const size_t at = static_cast<size_t>(m_Spread) * 2 + static_cast<size_t>(side);
            const bool isThere = at < m_Pages.size();
            Print(m_Layer, nullptr, side == 0 ? "Txt_Body_L" : "Txt_Body_R", STYLE, isThere ? m_Pages[at] : Page());
            Print(m_Layer, nullptr, side == 0 ? "Txt_Page_L_Num" : "Txt_Page_R_Num", "Wdw_LUGbook_Page",
                  {{isThere ? features::ToWide(std::to_string(at + 1)) : u"", 0.0f, 100.0f, msg::DRAW_FLAG_CENTERED}});
            said += isThere ? m_Said[at] : u"";
        }
        if (countSpreads() > 1) {
            m_Layer.setText("Txt_Page_Keyassign", "Wdw_LUGbook_Key_Page");
        } else {
            Print(m_Layer, nullptr, "Txt_Page_Keyassign", "Wdw_LUGbook_Key_Page", {});
        }
        stopAt(1, "Wdw_LUGbook_Page", m_Spread);
        const bool hasMore = m_Books.size() > 1;
        m_Layer.playAnim(hasMore ? "Wdw_LUGbook_Closing_On" : "Wdw_LUGbook_Closing_Off", 2, false, false, false);
        if (hasMore) {
            Print(m_Layer, nullptr, "Txt_Closing", "Wdw_LUGbook_Continue",
                  {{u"\ue0e4\ue0e5 " + m_Books[(m_Which + 1) % m_Books.size()].name, 0.0f, 560.0f,
                    msg::DRAW_FLAG_ORIGIN_MIDDLE | msg::DRAW_FLAG_ORIGIN_RIGHT | msg::DRAW_FLAG_ALIGN_RIGHT}});
        }
        portSpeechMenu(paper_cut::ToSpoken(said.c_str(), said.size()).c_str());
    }

    const std::vector<Book> m_Books;
    size_t m_Which;
    ui::Layer m_Layer;
    std::vector<Page> m_Pages;
    std::vector<std::u16string> m_Said;
    int m_Spread = 0;
};

}  // namespace

void OpenBooks(const std::vector<Book>& books, size_t at) {
    if (!books.empty()) {
        OpenSheet(std::make_unique<BookSheet>(books, at));
    }
}

}  // namespace game_ui
}  // namespace pce

// The Gallery (port/postgame_extra.h) of this game's own enemies and bosses: every one of the Tattle Log stands between the
// curtains of the partners' page and turns, chapter by chapter, in the poses that it has in battle. A chapter opens once its
// story is done and half the Star Pieces of its areas are found, as in Paper Cut.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "math/matrix.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "port/postgame_extra.h"
#include "port/speech.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/gsw_event.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "ui/hud/monosiri.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/chr/chr.h"
#include "wld/fld/data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace {

using namespace game_ui;
using paper_cut::ToGameText;

struct Chapter {
    const char* name;      // English; Paper Cut's languages have them
    const char* areas[5];  // as the log and the Star Pieces' table name them
    const char* done;      // the story's event from which it can be open
};
const Chapter CHAPTERS[] = {
    {"Rogueport", {"gor", "tik"}, "STG1_00"},
    {"Chapter 1: Castle and Dragon", {"hei", "nok", "gon"}, "STG1_END"},
    {"Chapter 2: The Great Boggly Tree", {"win", "mri"}, "STG2_END"},
    {"Chapter 3: Of Glitz and Glory", {"tou"}, "STG3_END"},
    {"Chapter 4: For Pigs the Bell Tolls", {"usu", "gra", "jin"}, "STG4_END"},
    {"Chapter 5: The Key to Pirates", {"muj", "dou"}, "STG5_END"},
    {"Chapter 6: 3 Days of Excess", {"rsh", "eki", "pik", "hom"}, "STG6_END"},
    {"Chapter 7: Mario Shoots the Moon", {"bom", "moo", "aji"}, "STG7_END"},
    {"The Palace of Shadow and the Pit", {"las", "jon"}, "STG8_END"},
};
const int CHAPTER_COUNT = static_cast<int>(std::size(CHAPTERS));

int FindChapter(const char* area) {
    for (int i = 0; i < CHAPTER_COUNT; i++) {
        for (const char* const own : CHAPTERS[i].areas) {
            if (own != nullptr && area != nullptr && strncmp(area, own, 3) == 0) {
                return i;
            }
        }
    }
    return -1;
}

/** One of the log with all that is needed to show it. */
struct Exhibit {
    std::string kind;
    const wld::fld::data::ModelSet* model;
    std::vector<std::string> poses;  // the first is how it stands
};

const wld::btl::data::UNITPARTSFIXDATA* GetBody(const wld::btl::data::UNITFIXDATA& unit) {
    const wld::btl::data::UNITPARTSFIXDATA* const parts = wld::btl::data::g_UnitPartsFixDataTable.Find(unit.m_Parts);
    const wld::btl::data::UNITPARTSFIXDATA* first = nullptr;
    for (int i = 0; parts != nullptr && i < unit.m_PartsNum; i++) {
        if (parts[i].m_ModelName == nullptr || parts[i].m_PoseTable == nullptr) {
            continue;
        }
        if ((parts[i].m_Attribute & wld::btl::unit::PARTSATTR_Body) != 0) {
            return &parts[i];
        }
        first = first != nullptr ? first : &parts[i];
    }
    return first;
}

/** Fills in the model and the poses that the unit has in battle. False: it has none. */
bool SetModel(Exhibit* exhibit, const wld::btl::data::UNITFIXDATA& unit) {
    const wld::btl::data::UNITPARTSFIXDATA* const body = GetBody(unit);
    exhibit->model = body != nullptr ? wld::btl::unit::FindModelBattle(body->m_ModelName) : nullptr;
    const wld::btl::data::BATTLEPOSE* const table = body != nullptr ? wld::btl::data::g_PoseTable.Find(body->m_PoseTable) : nullptr;
    if (exhibit->model == nullptr || exhibit->model->m_FileCount == 0 || table == nullptr) {
        return false;
    }
    using namespace wld::btl;
    for (const s32 type : {POSETYPE_NORMAL, POSETYPE_TALK, POSETYPE_WALK, POSETYPE_RUN, POSETYPE_ATTACK, POSETYPE_GUARD, POSETYPE_DMG_DEFAULT}) {
        const char* const pose = SearchPoseTable(table, type);
        if (pose != nullptr && std::find(exhibit->poses.begin(), exhibit->poses.end(), pose) == exhibit->poses.end()) {
            exhibit->poses.push_back(pose);
        }
    }
    return !exhibit->poses.empty();
}

/** The log's entries by chapter, in the log's order. Made when it is first asked for, once the game's tables are there. */
const std::vector<Exhibit>& GetExhibits(int chapter) {
    static std::vector<Exhibit> s_Exhibits[CHAPTER_COUNT];
    static bool s_IsMade = false;
    wld::res::ResElf* const log = s_IsMade ? nullptr : wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    const auto& units = wld::btl::data::g_UnitFixDataTable;
    if (log != nullptr && log->m_File != nullptr && units.m_Sorted != nullptr && g_Wld->m_ModelBattleData.getAs<wld::res::ResElf>() != nullptr) {
        s_IsMade = true;
        const s32 count = *static_cast<const s32*>(log->getSymbol("wld::btl::data::s_DataNum"));
        const auto* const data = static_cast<const ui::hud::MonosiriData*>(log->getSymbol("wld::btl::data::s_Data"));
        std::vector<const ui::hud::MonosiriData*> entries;
        for (s32 i = 0; i < count; i++) {
            if (data[i].picture >= 0 && data[i].kind != nullptr && data[i].name != nullptr && data[i].logText != nullptr) {
                entries.push_back(&data[i]);
            }
        }
        std::stable_sort(entries.begin(), entries.end(), [](const auto* a, const auto* b) { return a->picture < b->picture; });
        int without = 0;
        for (const ui::hud::MonosiriData* const entry : entries) {
            const std::string param = "ENEMY_" + std::string(entry->kind) + "_BASIC_PARAM";
            Exhibit exhibit = {entry->kind, nullptr, {}};
            bool isFound = false;
            for (u32 i = 0; i < static_cast<u32>(units.m_Count) && !isFound; i++) {
                const wld::btl::data::UNITFIXDATA* const unit = units.m_Sorted[i] != nullptr ? units.m_Sorted[i]->m_Data : nullptr;
                isFound = unit != nullptr && unit->m_BasicParam != nullptr && param == unit->m_BasicParam && SetModel(&exhibit, *unit);
            }
            if (!isFound) {
                without++;
                continue;
            }
            static const char PLACE[] = "menu_monosiri_";
            const char* const place = entry->place != nullptr && strncmp(entry->place, PLACE, sizeof(PLACE) - 1) == 0 ? entry->place + sizeof(PLACE) - 1 : nullptr;
            const int at = FindChapter(place);
            s_Exhibits[at >= 0 ? at : CHAPTER_COUNT - 1].push_back(exhibit);
        }
        fprintf(stderr, "[gallery] %d of the log's %d entries have a model\n", static_cast<int>(entries.size()) - without, static_cast<int>(entries.size()));
    }
    return s_Exhibits[chapter];
}

// ---------------------------------------------------------------------------------------------------------------------
// The page
// ---------------------------------------------------------------------------------------------------------------------

const int LINES = 5;
// The list lies over the lower half of the partners' sheet, as on the Wardrobe's (pause_tabs/wardrobe_page.cpp).
const f32 LINE_TOP = 26.0f, LINE_STEP = 62.0f, LINE_X = -22.0f, SCALE_X = 0.885f, SCALE_Y = 0.56f;
const f32 LIST_Y = -135.0f, LIST_SCALE_X = 1.02f, LIST_SCALE_Y = 0.62f, LIST_DEPTH = 45.0f, LINE_DEPTH = 60.0f, HAND_DEPTH = 120.0f;
const int LIST_PARTS = 10;
const f32 STAGE_X = 32.0f, STAGE_FEET = 126.0f, STAGE_HEIGHT = 330.0f, STAGE_WIDTH = 760.0f, FIGURE_DEPTH = 40.0f;
const int FRAMES_A_TURN = 300;  // ten seconds
const f32 NEAREST = 3.0f, FARTHEST = 0.6f, FIRST = 1.6f, NEARER = 0.2f;
const f32 SPHERE_FILLED = 1.4f;  // how high a figure is, counted in radiuses of the sphere round it

const char* const NOT_HERE[] = {"Txt_Name", "Common_Hp", "Rank", "Skill", "Arrow", "Arrow_L", "Arrow_R", "Txt_Skill_Title", "Txt_Rank", "Icon_Rank_Party",
                                "Arrow_Party", "PartyChange_Access", "Base_PartyChange", "Txt_Perty_Change", "Txt_Key"};

class Page;
Page* s_Page = nullptr;

class Page : public Sheet {
public:
    explicit Page(int chapter) : m_Chapter(chapter) { s_Page = this; }
    ~Page() override { s_Page = s_Page == this ? nullptr : s_Page; }

    /** The figure goes before the scene that it stands in. */
    void dropFigure() { m_Figure.reset(); }

    bool load(Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Page, "MainMenu_Party") || !layouts->add(&m_List, "Wdw_Select_ItemL") || !m_Hand.load(layouts)) {
            return false;
        }
        window->attach("Lct_IO", &m_Page);
        for (Button& line : m_Lines) {
            if (!line.load(layouts)) {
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
        for (Button& line : m_Lines) {
            line.setDepth(LINE_DEPTH);
        }
        m_Page.show();
    }

    void work(const SheetInput& input) override {
        const std::vector<Exhibit>& exhibits = GetExhibits(m_Chapter);
        const int count = static_cast<int>(exhibits.size());
        const Pointer& pointer = input.pointer;
        if ((input.pressed & SHEET_B) != 0 || pointer.isBack || count == 0) {
            CloseSheet();
            return;
        }
        if ((input.pressed & (SHEET_L | SHEET_R)) != 0 || pointer.side != 0) {
            turnChapter((input.pressed & SHEET_R) != 0 || pointer.side < 0 ? 1 : -1);
        } else if ((input.pressed & (SHEET_UP | SHEET_DOWN)) != 0) {
            choose((m_Cursor + ((input.pressed & SHEET_UP) != 0 ? count - 1 : 1)) % count);
        } else if (pointer.rows != 0) {
            choose(std::clamp(m_Cursor - pointer.rows, 0, count - 1));
        } else if ((input.pressed & (SHEET_LEFT | SHEET_RIGHT)) != 0) {
            const f32 to = std::clamp(m_Nearness + ((input.pressed & SHEET_RIGHT) != 0 ? NEARER : -NEARER), FARTHEST, NEAREST);
            Play(to != m_Nearness ? SOUND_MOVE : SOUND_CANT);
            m_Nearness = to;
        } else if ((input.pressed & SHEET_A) != 0) {
            takePose(exhibits[m_Cursor]);
        } else if (const int line = findLine(pointer); line >= 0 && m_First + line < count) {
            if (m_First + line != m_Cursor) {
                choose(m_First + line);
            } else if (pointer.isPress) {
                takePose(exhibits[m_Cursor]);
            }
        } else if (pointer.isPress && pointer.y > STAGE_FEET) {
            takePose(exhibits[m_Cursor]);  // (a tap on the stage)
        }
    }

    void draw(f32 z) override {
        for (const char* part : NOT_HERE) {
            m_Page.hideLocator(part);
        }
        const std::vector<Exhibit>& exhibits = GetExhibits(m_Chapter);
        const int count = static_cast<int>(exhibits.size());
        m_Cursor = std::clamp(m_Cursor, 0, std::max(count - 1, 0));
        m_First = std::clamp(m_First, std::max(m_Cursor - LINES + 1, 0), m_Cursor);
        showTitle(ToGameText(portTrGame(CHAPTERS[m_Chapter].name)));
        for (int i = 0; i < LINES; i++) {
            Button& line = m_Lines[i];
            if (m_First + i < count) {
                line.set(ToGameText(modes::GetEnemyName(exhibits[m_First + i].kind).c_str()), u"", LINE_X, LINE_TOP - LINE_STEP * i, SCALE_X, SCALE_Y,
                         m_First + i == m_Cursor, false);
            } else {
                line.hide();
            }
            line.draw(&m_Page);
        }
        f32 x = 0.0f, y = 0.0f;
        if (m_Lines[m_Cursor - m_First].getHandPlace(&x, &y)) {
            m_Hand.pointAt(x, y, z + HAND_DEPTH);
        } else {
            m_Hand.hide();
        }
        m_Hand.draw();
        m_List.m_Matrix = m_Page.m_Matrix;
        SetPlace(m_List, 0.0f, LIST_Y, LIST_DEPTH, LIST_SCALE_X, LIST_SCALE_Y);
        SetScrollBar(m_List, "Lct_Scroll", "Scroll_S", m_First, count, LINES);
        m_List.update();
        ShowHelp(ToGameText(shared::ToUtf8(shared::GetText(countOpen() > 1 ? "GALLERY_HELP" : "GALLERY_HELP_ONE")).c_str()), true);
        if (count > 0) {
            showFigure(exhibits[m_Cursor], z);
        }
    }

    void closed() override {
        dropFigure();
        m_Hand.hide();
    }

private:
    int countOpen() const {
        int count = 0;
        for (int i = 0; i < CHAPTER_COUNT; i++) {
            count += portGalleryOpen(i) != 0 && !GetExhibits(i).empty() ? 1 : 0;
        }
        return count;
    }

    void turnChapter(int by) {
        for (int i = 1; i < CHAPTER_COUNT; i++) {
            const int to = (m_Chapter + by * i + CHAPTER_COUNT * CHAPTER_COUNT) % CHAPTER_COUNT;
            if (portGalleryOpen(to) != 0 && !GetExhibits(to).empty()) {
                m_Chapter = to;
                m_Cursor = m_First = m_Pose = 0;
                Play(SOUND_MOVE);
                return;
            }
        }
        Play(SOUND_CANT);
    }

    void choose(int to) {
        if (to == m_Cursor) {
            return;
        }
        m_Cursor = to;
        m_Pose = 0;
        Play(SOUND_MOVE);
        portSpeechMenu(modes::GetEnemyName(GetExhibits(m_Chapter)[to].kind).c_str());
    }

    void takePose(const Exhibit& exhibit) {
        const int count = static_cast<int>(exhibit.poses.size());
        Play(count > 1 ? SOUND_CHOOSE : SOUND_CANT);
        m_Pose = (m_Pose + 1) % count;
    }

    int findLine(const Pointer& pointer) const {
        for (int i = 0; i < LINES && (pointer.isPress || pointer.isHover); i++) {
            if (Place{LINE_X, LINE_TOP - LINE_STEP * i, ROW.width * SCALE_X, LINE_STEP}.isHit(pointer.x, pointer.y)) {
                return i;
            }
        }
        return -1;
    }

    void showTitle(const std::u16string& title) {
        if (title != m_Title && Print(m_List, nullptr, "Txt_Title", "Wdw_Select_Item_Title_00", {{title, 0.0f, 950.0f, msg::DRAW_FLAG_CENTERED}},
                                      LIST_SCALE_X / LIST_SCALE_Y)) {
            m_Title = title;
        }
    }

    void showFigure(const Exhibit& exhibit, f32 z) {
        if (m_Model != exhibit.model || m_Figure == nullptr) {
            m_Model = exhibit.model;
            m_Figure.reset();  // (its files go before the next one's come)
            m_Figure.reset(new wardrobe::Figure(GetScene(), exhibit.model));
            m_Played.clear();
            m_Turned = 0;
            m_Drawn = 0.0f;
            m_Fitting = NEAREST * 32.0f;
            return;
        }
        if (m_Figure->build()) {
            wld::base::Model* const model = m_Figure->getModel();
            for (size_t i = 0; i < model->m_Objs.size(); i++) {
                gfx::models::DefaultObj* const obj = wardrobe::GetObj(model, i);
                if (obj == nullptr) {
                    continue;
                }
                obj->m_MenuDrawMode = gfx::models::DefaultObj::MENU_DRAW_MODE;
                if (obj->isPeraChara()) {
                    obj->enablePeraShadow(false);  // there is no floor
                    static_cast<gfx::models::PeraChara*>(obj)->m_YFlipBits[7] = true;  // as in the menu: no light falls on it
                }
            }
        }
        if (m_Figure->getModel() == nullptr) {
            return;
        }
        measure(m_Figure->getModel());
        wld::chr::ModelCtrl* const loads = m_Figure->getLoads();
        const f32 angle = static_cast<f32>(m_Turned++ % FRAMES_A_TURN) / FRAMES_A_TURN * 6.2831853f;
        // Those with a picture of their back show it once they have turned that far.
        const bool isBack = cosf(angle) < 0.0f && loads->hasBackModel();
        const std::string& pose = exhibit.poses[static_cast<size_t>(m_Pose) % exhibit.poses.size()];
        const std::string played = pose + (isBack ? "/back" : "");
        if (played != m_Played) {
            m_Played = played;
            loads->m_ModelStyle = isBack ? 1 : 0;
            loads->changeAnime(pose.c_str(), 0, true, 0);
        }
        // Nearer only as far as it stays on the stage. Its thickness is taken from it: the sheet lies close behind.
        const f32 height = std::max(exhibit.model->m_RenderHeight, 0.5f), width = std::max(exhibit.model->m_RenderWidth, 0.5f);
        const f32 size = std::min({m_Nearness * 32.0f, STAGE_HEIGHT / height, STAGE_WIDTH / width, m_Fitting});
        const f32 c = cosf(angle) * size, s = sinf(angle) * size, flat = 0.02f;
        m_Drawn = size;
        m_Figure->setPlace(math::Mtx43(c, 0.0f, -s * flat, 0.0f, size, 0.0f, s, 0.0f, c * flat, STAGE_X, STAGE_FEET, z + FIGURE_DEPTH));
        m_Figure->show(true);
    }

    /** The big bosses are far bigger than their data say: the sphere round what was drawn tells how big. */
    void measure(const wld::base::Model* model) {
        f32 radius = 0.0f;
        for (size_t i = 0; i < model->m_Objs.size(); i++) {
            const gfx::models::DefaultObj* const obj = wardrobe::GetObj(model, i);
            if (obj != nullptr && !obj->isHidden() && obj->m_HasWorldSphere) {
                radius = std::max(radius, obj->m_WorldSphere.radius);
            }
        }
        if (m_Drawn > 0.0f && radius > 0.0f) {
            m_Fitting = std::min(m_Fitting, STAGE_HEIGHT / (radius / m_Drawn * SPHERE_FILLED));
        }
    }

    ui::Layer m_Page, m_List;
    Hand m_Hand;
    Button m_Lines[LINES] = {Button(ROW), Button(ROW), Button(ROW), Button(ROW), Button(ROW)};
    std::unique_ptr<wardrobe::Figure> m_Figure;
    const wld::fld::data::ModelSet* m_Model = nullptr;
    std::string m_Played;
    std::u16string m_Title;
    int m_Chapter, m_Cursor = 0, m_First = 0, m_Pose = 0, m_Turned = 0;
    f32 m_Nearness = FIRST;
    f32 m_Drawn = 0.0f, m_Fitting = 0.0f;  // the size it was drawn in last, and the greatest that stays on the stage
};

SceneEnd s_SceneEnd([] {
    if (s_Page != nullptr) {
        s_Page->dropFigure();
    }
});

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portGalleryChapters(void) { return CHAPTER_COUNT; }
const char* portGalleryChapterName(int chapter) { return chapter >= 0 && chapter < CHAPTER_COUNT ? CHAPTERS[chapter].name : ""; }

/** The fortune teller's table says in which area each Star Piece is. */
int portGalleryStarPieces(int chapter, int* total) {
    int found = 0, all = 0;
    wld::res::ResElf* const elf = features::IsInGame() ? g_Wld->m_UiData.getAs<wld::res::ResElf>() : nullptr;
    const auto* piece = elf != nullptr && elf->m_File != nullptr
                            ? static_cast<const wld::fld::data::UICollectData*>(elf->getSymbol("wld::fld::data::s_UIStarpieceData"))
                            : nullptr;
    for (; piece != nullptr && piece->flag != nullptr; piece++) {
        if (FindChapter(piece->area) == chapter) {
            all++;
            found += pouch::g_Switch->getGswf(piece->flag) ? 1 : 0;
        }
    }
    if (total != nullptr) {
        *total = all;
    }
    return found;
}

int portGalleryOpen(int chapter) {
    if (chapter < 0 || chapter >= CHAPTER_COUNT || !features::IsInGame() || !modes::HasReached(CHAPTERS[chapter].done)) {
        return 0;
    }
    int total = 0;
    const int found = portGalleryStarPieces(chapter, &total);
    return found * 2 >= total ? 1 : 0;
}

int portGalleryModels(int chapter) { return chapter >= 0 && chapter < CHAPTER_COUNT ? static_cast<int>(GetExhibits(chapter).size()) : 0; }
const char* portGalleryModelName(int chapter, int i) {
    static std::string s_Name;
    s_Name = i >= 0 && i < portGalleryModels(chapter) ? modes::GetEnemyName(GetExhibits(chapter)[i].kind) : "?";
    return s_Name.c_str();
}

void portGalleryOpenPage(int chapter) {
    if (portGalleryOpen(chapter) != 0) {
        game_ui::OpenSheet(std::make_unique<Page>(chapter));
    }
}

}  // extern "C"

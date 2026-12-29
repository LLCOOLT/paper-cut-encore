// Loading the game's layouts, and printing on them (game_ui.h).
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "game_ui.h"
#include "gfx/scene_obj.h"
#include "gfx/shapes/text_pane.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "nn/fs/fs_File.h"
#include "nn/util/util_Color.h"
#include "pce/testing.h"
#include "ui/manager.h"
#include "ui/ui.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace game_ui {
namespace {

/** The game's table of layouts, or null while its file isn't there. */
const ui::UIModelData* GetTable() {
    if (g_Wld == nullptr || g_Wld->m_UiData.get() == nullptr) {
        return nullptr;
    }
    const wld::res::ResElf* const elf = g_Wld->m_UiData.getAs<wld::res::ResElf>();
    return elf->m_File != nullptr ? static_cast<const ui::UIModelData*>(elf->m_File->getSymbol("wld::fld::data::s_uiModelData")) : nullptr;
}

bool HasFile(const ui::UIModelData& layout) {
    const std::string path = "contents:/" + std::string(layout.m_Dir) + "/" + layout.m_File + ".bfres.zst";
    nn::fs::FileHandle file;
    if (nn::fs::OpenFile(&file, path.c_str(), nn::fs::OpenMode_Read).IsFailure()) {
        return false;
    }
    nn::fs::CloseFile(file);
    return true;
}

msg::TextWriter* GetWriter(ui::Layer& layer, const char* part, const char* node) {
    if (layer.m_Model == nullptr) {
        return nullptr;
    }
    ui::UI* const ui = part != nullptr ? layer.findUI(part, node) : layer.findUI(node);
    return ui != nullptr && ui->m_TextPane.get() != nullptr ? ui->m_TextPane.get()->m_Writer.get() : nullptr;
}

/** The length of the letter or of the game's tag at `i`. */
size_t GetStep(const std::u16string& text, size_t i) {
    if (text[i] == LMS_CHAR_TAG && i + 3 < text.size()) {
        return 4 + text[i + 3] / 2;
    }
    return text[i] == LMS_CHAR_TAG_END ? 3 : 1;
}

}  // namespace

bool HasLayout(const char* name) {
    static std::map<std::string, bool> s_Known;
    const auto known = s_Known.find(name);
    if (known != s_Known.end()) {
        return known->second;
    }
    const ui::UIModelData* layout = GetTable();
    if (layout == nullptr) {
        return false;
    }
    while (layout->m_Name != nullptr && strcmp(layout->m_Name, name) != 0) {
        layout++;
    }
    const bool isThere = layout->m_Name != nullptr && HasFile(*layout);
    s_Known[name] = isThere;
    if (!isThere) {
        fprintf(stderr, "[game ui] the game has no layout \"%s\"\n", name);
    }
    return isThere;
}

const char* GetPartLayout(const char* name, const char* part) {
    for (const ui::UIModelData* layout = GetTable(); layout != nullptr && layout->m_Name != nullptr; layout++) {
        for (int i = 0; strcmp(layout->m_Name, name) == 0 && i < layout->m_PartCount; i++) {
            if (layout->m_Parts[i].m_Locator != nullptr && strcmp(layout->m_Parts[i].m_Locator, part) == 0) {
                return layout->m_Parts[i].m_Model;
            }
        }
    }
    return nullptr;
}

gfx::SceneObj* GetScene() {
    // (After the end of a game the world still has the address of the scene that is gone.)
    const bool isThere = g_Wld != nullptr && g_Wld->m_InGame && g_Wld->m_GfxObj != nullptr && ui::g_SceneNodes != nullptr;
    return isThere ? g_Wld->m_GfxObj->m_Scenes[0].m_SceneObj2d : nullptr;
}

namespace {

/** Those that have a node now. Never destroyed, as some of them live until the end. */
std::vector<Layouts*>& GetLive() {
    static std::vector<Layouts*>* const s_Live = new std::vector<Layouts*>;
    return *s_Live;
}

std::vector<void (*)()>& GetSceneEnds() {
    static std::vector<void (*)()>* const s_Ends = new std::vector<void (*)()>;
    return *s_Ends;
}

void Forget(Layouts* layouts) {
    std::vector<Layouts*>& live = GetLive();
    live.erase(std::remove(live.begin(), live.end(), layouts), live.end());
}

}  // namespace

SceneEnd::SceneEnd(void (*function)()) { GetSceneEnds().push_back(function); }

Layouts::~Layouts() { Forget(this); }

bool Layouts::add(ui::Layer* layer, const char* name) {
    gfx::SceneObj* const scene = GetScene();
    if (scene == nullptr || !HasLayout(name)) {
        return false;
    }
    if (m_Node == nullptr) {
        m_Node = ui::g_SceneNodes->addNode("PaperCutPage");
        GetLive().push_back(this);
    }
    layer->setup(name, m_Node, scene, false);
    m_Layers.push_back(layer);
    return true;
}

bool IsBuilt(ui::Layer& layer) {
    if (layer.m_Parts.empty()) {
        if (!layer.isLoaded()) {
            return false;
        }
        layer.build();
        layer.hide();
    }
    return layer.m_Model != nullptr;
}

bool Layouts::isBuilt() {
    bool areAll = !m_Layers.empty();
    for (ui::Layer* layer : m_Layers) {
        areAll = IsBuilt(*layer) && areAll;
    }
    return areAll;
}

void Layouts::release() {
    for (ui::Layer* layer : m_Layers) {
        layer->finalize();
    }
    m_Layers.clear();
    if (m_Node != nullptr && ui::g_SceneNodes != nullptr) {
        ui::g_SceneNodes->removeNode(m_Node);
    }
    m_Node = nullptr;
    Forget(this);
}

void SetPlace(ui::Layer& layer, f32 x, f32 y, f32 z, f32 scaleX, f32 scaleY) {
    if (layer.m_Model != nullptr) {
        layer.m_Model->m_Translate = math::Vec3(x, y, z)._v;
        layer.m_Model->m_Scale = math::Vec3(scaleX, scaleY, 1.0f)._v;
    }
}

int CountLetters(const std::u16string& text) {
    int count = 0;
    for (size_t i = 0; i < text.size(); i += GetStep(text, i)) {
        count++;
    }
    return count;
}

std::u16string Cut(const std::u16string& text, int most) {
    if (CountLetters(text) <= most) {
        return text;
    }
    size_t i = 0;
    for (int left = most - 3; left > 0; left--) {
        i += GetStep(text, i);
    }
    return text.substr(0, i) + u"...";
}

std::vector<std::u16string> BreakLines(ui::Layer& layer, const char* part, const char* node, const char* style, const std::u16string& text, f32 width) {
    msg::TextWriter* const writer = GetWriter(layer, part, node);
    if (writer != nullptr) {
        msg::SetTextStyle(writer, style);
    }
    std::vector<std::u16string> lines(1);
    size_t space = std::u16string::npos;  // of the line
    for (size_t i = 0; i < text.size();) {
        if (text[i] == u'\n' || text[i] == u'\f') {
            lines.emplace_back();
            space = std::u16string::npos;
            i++;
            continue;
        }
        std::u16string& line = lines.back();
        const size_t step = GetStep(text, i);
        if (text[i] == u' ') {
            space = line.size();
        }
        line.append(text, i, step);
        i += step;
        nn::font::Rectangle rect = {};
        if (writer == nullptr || (writer->CalcStringRect(&rect, msg::AsU16(line.c_str()), static_cast<s32>(line.size())), fabsf(rect.GetWidth()) <= width)) {
            continue;
        }
        // Between words; without any (Japanese, Chinese) before the last letter.
        const size_t end = space != std::u16string::npos ? space : line.size() > step ? line.size() - step : line.size();
        const std::u16string rest = line.substr(std::min(space != std::u16string::npos ? end + 1 : end, line.size()));
        line.resize(end);
        lines.push_back(rest);
        space = std::u16string::npos;
    }
    return lines;
}

bool Print(ui::Layer& layer, const char* part, const char* node, const char* style, const std::vector<Words>& words, f32 stretch, bool isDim) {
    msg::TextWriter* const writer = GetWriter(layer, part, node);
    if (writer == nullptr) {
        return false;
    }
    int left = writer->m_Pane != nullptr ? writer->m_Pane->m_CharMax : 0;
    const f32 oldScale = writer->m_BaseScaleX, oldHeight = writer->m_BaseScaleY, oldRatio = writer->m_WidthRatio;
    writer->StartPrint();
    for (const Words& w : words) {
        const std::u16string text = Cut(w.text, left);
        if (text.empty() || left < 4) {
            continue;
        }
        left -= CountLetters(text);
        const s32 length = static_cast<s32>(text.size());
        writer->m_WidthRatio = 1.0f;
        writer->m_BaseScaleX = oldScale / stretch * w.size;
        writer->m_BaseScaleY = oldHeight * w.size;
        const char* const look = w.style != nullptr ? w.style : style;
        msg::SetTextStyle(writer, look);
        nn::font::Rectangle rect = {};
        writer->CalcStringRect(&rect, msg::AsU16(text.c_str()), length);
        const f32 width = fabsf(rect.GetWidth());
        if (width > w.room && width > 0.0f) {
            writer->m_WidthRatio = w.room / width;
            msg::SetTextStyle(writer, look);
        }
        if (isDim) {
            writer->SetTextColor(nn::util::Color4u8::ConstantGray);
        }
        writer->SetDrawFlag(w.flags);
        writer->SetCursor(w.x, w.y);
        // (a copy prints, so that the writer keeps its own state: as the game's texts do)
        nn::font::TextWriterBase<u16> printer(*writer);
        printer.PrintImpl(msg::AsU16(text.c_str()), length, 0, nullptr, nullptr);
        testing::Say("hud", text);
    }
    writer->EndPrint();
    writer->m_BaseScaleX = oldScale;
    writer->m_BaseScaleY = oldHeight;
    writer->m_WidthRatio = oldRatio;
    return true;
}

}  // namespace game_ui
}  // namespace pce

/** The game is about to destroy its scenes: whatever is ours in them goes first, while its models and nodes are still there. */
void pce_OnScenesEnd() {
    using namespace pce::game_ui;
    for (void (*const function)() : GetSceneEnds()) {
        function();
    }
    const size_t count = GetLive().size();
    while (!GetLive().empty()) {
        GetLive().back()->release();
    }
    fprintf(stderr, "[game ui] the scenes go; %zu groups of layouts were still there\n", count);
}

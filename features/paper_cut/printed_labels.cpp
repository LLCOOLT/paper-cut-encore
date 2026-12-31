// The words that a page prints once, when it is made, stayed in the language before when another one was chosen in the middle of a
// game: "Items", "Sort", "Star Points". So each writer's last label is kept, with a sum over the letters that it made. When the
// language changes, those that still show the same letters are printed again. What has been printed since is somebody else's.
#include "encore/printed_labels.h"

#include <stdio.h>

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "framework/kit.h"
#include "gfx/shapes/text_pane.h"
#include "mods/mods.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "port/tr.h"
#include "script/game.h"

namespace {

const size_t LETTER_SIZE = 0x38;  // an entry of the pane's list (sdk/src/font/char_writer.cpp)

struct Printed {
    std::string label;
    f32 x, y;
    u64 sum;
};

struct Labels {
    std::mutex mutex;
    std::unordered_map<msg::TextWriter*, Printed> byWriter;
};
Labels& Get() {
    static Labels* const s_Labels = new Labels;  // (writers end after the destructors of this file)
    return *s_Labels;
}

/** Of the letters that the writer's pane shows. */
u64 GetSum(const msg::TextWriter& writer) {
    const gfx::shapes::TextPane& pane = *writer.m_Pane;
    const u8* const letters = reinterpret_cast<const u8*>(pane.m_DispStringWork);
    const size_t size = letters != nullptr && pane.m_DispCharCount > 0 ? static_cast<size_t>(pane.m_DispCharCount) * LETTER_SIZE : 0;
    u64 sum = 14695981039346656037u + size;
    for (size_t i = 0; i < size; i++) {
        sum = (sum ^ letters[i]) * 1099511628211u;
    }
    return sum;
}

void PrintAgain() {
    std::vector<std::pair<msg::TextWriter*, Printed>> all;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        all.assign(Get().byWriter.begin(), Get().byWriter.end());
    }
    int count = 0;
    for (const auto& [writer, printed] : all) {
        if (GetSum(*writer) != printed.sum) {
            continue;
        }
        writer->StartPrint();
        writer->SetCursor(printed.x, printed.y);
        msg::PrintLabel(writer, printed.label.c_str());
        writer->EndPrint();
        count++;
    }
    fprintf(stderr, "[language] %d texts printed again\n", count);
}

pce::features::EachFrame s_Frame([] {
    if (msg::g_Manager == nullptr) {
        return;
    }
    static int s_Language = -1, s_Menu = -1, s_Read = -1, s_Wait = 0;
    const int language = static_cast<int>(sys::g_Language), menu = portTrLanguage(), read = pce::mods::GetReadCount();
    if (language != s_Language || menu != s_Menu || read != s_Read) {
        s_Wait = s_Language < 0 ? 0 : 4;  // (the features' own texts follow a frame or two later)
        s_Language = language;
        s_Menu = menu;
        s_Read = read;
    } else if (s_Wait > 0 && --s_Wait == 0) {
        PrintAgain();
    }
});

}  // namespace

void pce_LabelPrinted(msg::TextWriter* writer, const char* label, f32 x, f32 y) {
    if (writer->m_Pane == nullptr || label == nullptr) {
        return;
    }
    const u64 sum = GetSum(*writer);
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().byWriter[writer] = {label, x, y, sum};
}

void pce_WriterEnds(msg::TextWriter* writer) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().byWriter.erase(writer);
}

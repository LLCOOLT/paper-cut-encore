#include "list.h"

#include "framework/package.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"

namespace pce {
namespace adventure {

void SetListText(const char* label, const std::u16string& text, const std::vector<std::u16string>& rows, s32 cursor) {
    const std::string rowsLabel = std::string(label) + "_ROWS";
    std::u16string lines;
    for (const std::u16string& row : rows) {
        lines += (lines.empty() ? u"" : u"\n") + row;
    }
    features::SetText(rowsLabel, lines);
    // The game's tag for a list: the label of the rows' text, the row that B takes and the row the cursor starts on.
    const std::u16string wide = features::ToWide(rowsLabel);
    const u16 labelSize = static_cast<u16>(wide.size() * sizeof(char16_t));
    const s32 numbers[] = {static_cast<s32>(rows.size()) - 1, cursor};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += wide;
    tag.append(reinterpret_cast<const char16_t*>(numbers), sizeof(numbers) / sizeof(char16_t));
    features::SetText(label, rows.size() < 2 ? text : text + tag);  // (a single row has no look in the game: the text alone, and A goes on)
}

std::u16string GetGameText(const char* label) {
    const u16* text = label != nullptr ? msg::g_Manager->getText(label) : nullptr;
    return text != nullptr ? std::u16string(msg::AsChar16(text)) : std::u16string();
}

}  // namespace adventure
}  // namespace pce

// The most useful options for a new player on one page.
#include <string>
#include <vector>

#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/shared.h"

namespace pce {
namespace first_setup {
namespace {

using shared::GetText;

std::vector<shared::Row> MakeRows() {
    std::vector<shared::Row> rows;
    for (const std::string& key : shared::ReadLines(shared::GetFeatureFile("first_setup/ask.txt"))) {
        const features::Option* option = key.empty() || key[0] == '#' ? nullptr : features::FindOption(key);
        if (option != nullptr) {
            const std::u16string value = shared::GetValueText(*option, features::GetSetting(key.c_str()));
            rows.push_back({GetText("FIRST_SETUP_ROW", {GetText(option->label), value}), [option] { shared::OpenOption(*option); }});
        }
    }
    return rows;
}

void Update() {
    if (shared::TakeAction("first_setup.again")) {
        shared::Page page;
        page.text = [] { return GetText("FIRST_SETUP_LIST"); };
        page.rows = MakeRows;
        shared::OpenPage(page);
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace first_setup
}  // namespace pce

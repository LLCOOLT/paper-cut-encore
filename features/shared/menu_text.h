#pragma once
// A page that only says something, for a button of the menu: it lies on top of the menu, and Back leads to it.

#include <string>

#include "framework/kit.h"

namespace pce {
namespace shared {

inline void OpenMenuText(const std::u16string& text) {
    features::Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}

}  // namespace shared
}  // namespace pce

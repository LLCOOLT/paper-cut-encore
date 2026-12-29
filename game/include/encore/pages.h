#pragma once
// What features show and do while the game runs (features/pages).

namespace wld {
namespace fld {
namespace data {
struct UIMailData;
}
}  // namespace fld
}  // namespace wld

/** Called by the main loop after each frame. */
void pce_PagesFrame();

/** What the "new mail" notice shows for the notice `id` of a feature; null for a letter of the game. */
const wld::fld::data::UIMailData* pce_FindNotice(const char* id);

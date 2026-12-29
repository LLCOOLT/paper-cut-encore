#pragma once
// The costume of who stands on the Start menu's first page (features/wardrobe_costumes).

namespace gfx {
class SceneObj;
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

/** The figure on that page while it shows, and the scene it is in; null: it doesn't. */
gfx::models::DefaultObj* pce_GetMenuHero(gfx::SceneObj** scene);
/** The page is about to be deleted. */
void pce_ForgetMenuHero();
/** Part of that: the figure of Super Paper Mario in his place goes (features/paper_cut/linked_playas.cpp). */
void pce_ForgetMenuPaper();

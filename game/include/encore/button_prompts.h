#pragma once
// Paper Cut's button pictures (features/button_prompts) in the words that stand in the game's layouts from the start, such as the
// keys at the edge of its menus: written again when player 1's buttons look different.

namespace ui {
class Layer;
struct UIModelData;
}  // namespace ui

/** Each frame in which the layout `layer` is shown. */
void pce_UpdateButtonTexts(ui::Layer& layer);
/** The game's record of the layout called `name`. */
const ui::UIModelData* pce_FindUIModelData(const char* name);

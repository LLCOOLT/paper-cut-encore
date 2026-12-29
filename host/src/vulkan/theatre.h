#pragma once
// The curtains around the picture where the window has another shape than it (pce/finish.h).

#include "commands.h"
#include "vk.h"

namespace pce {
namespace vk {

void SetTheatreFrame(bool isOn);
bool HasTheatreFrame();

/** Draws the frame over the whole window; `picture` is where the game's picture comes afterwards, from the top left. */
void DrawTheatreFrame(VkCommandBuffer commands, VkImage window, VkExtent2D size, const Region& picture);
/** The same as an image of its own, or null. */
Texture* GetTheatreFrame(VkExtent2D size, const Region& picture);
void DestroyTheatreFrame();

}  // namespace vk
}  // namespace pce

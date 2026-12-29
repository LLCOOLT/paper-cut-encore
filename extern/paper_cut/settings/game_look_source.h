// What the drawing in the game's look (features/game_look.cpp) takes from the game it runs in: its letters, its window
// frame and its icons as Dear ImGui textures. Each game answers these once, from the player's own copy.
#pragma once

#include <imgui.h>

#include <cstdint>

namespace gamelook {

// a letter in a line that is 24 units high at scale 1: its picture from (x0, y0) to (x1, y1), from the pen and the
// line's top, and how far the pen moves on. x1 <= x0: nothing to draw (a space)
struct Glyph {
  ImTextureID tex{};
  ImVec2 uv0, uv1;
  float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f, advance = 0.f;
};

// the letters can be drawn; false until the game's font is read
bool gameFont();
// the letter for a code point; false: the font hasn't one
bool gameGlyph(uint32_t cp, Glyph* out);
// the room between two letters, and the middle of the capitals from the line's top, in the same units
float letterSpace();
float letterMiddle();

// the game's window as a picture of nine parts of a third each way: corners, edges, middle; none until it is read
ImTextureID gameFrame();

// one of the game's icons by its id, and its size; none until it is read
ImTextureID gameIcon(int id, int* w, int* h);

} // namespace gamelook

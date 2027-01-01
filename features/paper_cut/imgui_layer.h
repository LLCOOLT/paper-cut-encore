#pragma once
// Paper Cut's own code (extern/paper_cut) draws over the game with Dear ImGui. Here is what it needs for that in this
// game: a context of its own, a frame of it for each of the game's, textures, and its shapes as pictures on the hud's
// layer. All of it is for the main thread.
#include <imgui.h>

#include <functional>
#include <vector>

#include "types.h"

namespace pce {
namespace paper_cut {

/** Has `draw` called in each frame, between Dear ImGui's NewFrame and Render. Before main too. */
void AddOverlay(void (*draw)(int pageOpen));

/** Has `draw` called after the overlays of each frame, with the list that lies under Dear ImGui's windows. */
void SetKit(void (*draw)(ImDrawList* list));

/** Has `draw` called at the end of each frame, before Render, for what isn't on the hud's layer but on the whole window. */
void SetWindowDraw(void (*draw)());

/**
 * Lays what `list` holds over the whole window, beside the picture too, until the next call: on a sheet of width by height
 * that is stretched to the window, each place of the list `scale` times as far on it. Null, or nothing in it: takes it away.
 * True: something is there.
 */
bool PaintOnWindow(ImDrawList* list, int width, int height, float scale);

/** Runs it with the context, outside of a frame too. */
void WithImGui(const std::function<void()>& run);

/** A picture of width * height * 4 bytes, its colours not multiplied by the alpha. It stays for as long as the program runs. */
ImTextureID AddTexture(int width, int height, const void* rgba);

/**
 * Puts a picture into a part of a texture that nothing has shown yet: what is on the screen isn't painted anew for it.
 * False: it doesn't fit there.
 */
bool FillTexture(ImTextureID texture, int x, int y, int width, int height, const void* rgba);

/** As it was given to AddTexture. False: there is no such one. */
bool ReadTexture(ImTextureID texture, int* width, int* height, std::vector<unsigned char>* rgba);

/**
 * The launcher comes over the game, or has gone: Paper Cut's code knows only one set of letters at a time (gLauncherFonts), so ours
 * go for as long, and are made again in the way that is chosen by then. Nothing may be drawn in between.
 */
void PutLettersAway();
void MakeLettersAgain();

/** The fonts were made again (portUiFontsFrame). */
void RemakeFontTexture();
/** Makes the sheet of the current fonts, without those that can't be read: one of them would leave the pages without any letters. */
void BuildLetters();

}  // namespace paper_cut
}  // namespace pce

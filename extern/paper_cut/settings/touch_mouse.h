#pragma once
// A finger as Dear ImGui's mouse (touch_mouse.cpp)

// every SDL_Event of the window, from the game's own event loop
void portTouchMouseEvent(const void* sdlEvent);
// the game's: window point (x, y) is on a page or a question of its own over the game, or a list open out of one
bool portTouchOnPage(float x, float y);

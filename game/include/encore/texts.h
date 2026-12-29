#pragma once
// The features' texts, for the message system. Apart from encore/features.h, since nearly every file includes this one.

#include <stddef.h>

#include "types.h"

/**
 * A text is looked up. The feature's text with this label, or null for the game's own; `*size` becomes its size in bytes,
 * with the 0 at its end.
 */
const u16* pce_GetFeatureText(const char* label, s32* size = nullptr);

/** `label`, or the label of the text to show in its place (features/luigis_partners/names.cpp). */
const char* pce_GetShownLabel(const char* label);

/** Whose window a feature's text has been in. */
enum pce_WindowKind {
    pce_WINDOW_NONE,     // none: it is a row of a list or the like, or a text of the game
    pce_WINDOW_SPOKEN,   // somebody says it
    pce_WINDOW_NOBODY,   // the game itself tells it
};
/** A message window opens with this text (features/framework/fit_text.cpp). */
void pce_OpensWindow(const char* label, bool isSpoken);
/** Somebody says the text, though the window learns who only after it was made. */
void pce_IsSpokenText(const char* label);
pce_WindowKind pce_GetWindowKind(const char* label);
/** Breaks a feature's text into lines and pages that fit the window; `size` units are its room. Its length afterwards. */
size_t pce_FitWindowText(const char* label, char16_t* text, size_t length, size_t size);

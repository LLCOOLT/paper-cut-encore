#pragma once
// Texts that the game prints once, when it makes a page, and never again (features/paper_cut/printed_labels.cpp): the words on the
// pause menu's buttons, say. They are printed anew when the language changes while the game runs.

#include "types.h"

namespace msg {
class TextWriter;
}  // namespace msg

/** `writer` has printed the text with this label, from (`x`, `y`) on. */
void pce_LabelPrinted(msg::TextWriter* writer, const char* label, f32 x, f32 y);
/** The writer is destroyed. */
void pce_WriterEnds(msg::TextWriter* writer);

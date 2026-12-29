#pragma once

namespace pce {
namespace paper_cut {

/**
 * A page with letters to choose, for somebody who plays with a controller and has no keyboard at hand: portPauseTextOpen's
 * parameters. False: the system's own way to type is the better one here, and nothing has been opened.
 */
bool OpenLetterPage(const char* title, const char* text, int most, const char* letters, void (*done)(const char* text));

}  // namespace paper_cut
}  // namespace pce

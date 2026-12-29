#pragma once
// The system's own voice reads texts aloud. Any thread may call these; none of them waits.

#include <string>

namespace pce {
namespace voice {

/**
 * Says `text`, and stops what is being said. `language` is the one it is in ("en", "ja"): a voice for it is taken when there
 * is one. `rate`: -10 (slow) to 10.
 */
void Say(const std::u16string& text, const std::string& language, int rate);
void Stop();

/** Something is being said, or about to be. */
bool IsSpeaking();

/** The system has no voice, which is known after the first Say. */
bool IsMissing();

}  // namespace voice
}  // namespace pce

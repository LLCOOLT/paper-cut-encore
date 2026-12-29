#pragma once
// Paper Cut's texts for this game's font. They are UTF-8 with the GameCube game's marks in them ("<p>", "<col c00000ff>")
// and its buttons as {A}, {STICK}, {START}; this game's are UTF-16 with tags of their own (msg/tag.h).

#include <string>

namespace pce {
namespace paper_cut {

/** For a message window or another text of the game's: the marks and buttons become the game's own tags. */
std::u16string ToGameText(const char* text);
/** The tags of the buttons' pictures as the letters they stand for, for a text that is printed as it is: only the game's messages change them. */
std::u16string ToLetters(const std::u16string& text);
/** For the port's own layer (hud/hud.h), which has letters only: the buttons become their names, the marks go. */
std::u16string ToPlainText(const char* text);
/**
 * What a button's picture is called, by the tag at `tag` (its first unit) in a text with `size` units from there on, or by the letter of
 * the font that the game puts in its place: "Plus", "Cross". Empty for anything else, and for a picture without a name.
 */
std::u16string GetButtonWords(const char16_t* tag, size_t size);
/** A text of the game's to be said: without its tags, the buttons by their names. At most `size` units are looked at. */
std::string ToSpoken(const char16_t* text, size_t size);
/** The other way: the letters of one of the game's texts, without its tags, as UTF-8. */
std::string FromGameText(const char16_t* text);

}  // namespace paper_cut
}  // namespace pce

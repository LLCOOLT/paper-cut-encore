# Fonts

`sdk/src/font` replaces `nn::font`. The game's own part of it (`game/src/nn/font`) breaks and places the lines.

- **Who draws.** The library only makes a list of characters: `CharWriter::PrintGlyph` adds an entry of 0x38 bytes (place, size, colours, u/v, layer, texture) to the `DispStringBuffer`. `gfx::shapes::TextPane::draw` turns the list into vertices and draw calls.
- **Texture.** An entry points to an object with the texture's descriptor slot at 0x20. Font textures are always 2D arrays. The shader (`font.bfsha`) uses rgb as a mix between the material's border colour and the text's, and alpha as coverage. The pictures are stored upside down and the shader does not turn them, so v is `1 - y / height`.
- **Bitmap fonts** (`.bffnt`, version 4.1). A BNTX file with BC4 (white, alpha) or BC5 (grey, alpha) layers is inside. All blocks are checked when the file is set up; a damaged file gives a font without characters.
- **Outline fonts** (`.bfotf`, `.bfttf`). 8 bytes, then a normal font. Every 32-bit word but the first is XORed with one value, which follows from the file itself: the font's first word is known, and the word before it is the font's size. `stb_truetype` (`extern/stb`, public domain or MIT, commit 9f755b6) draws them, CFF outlines included. It trusts its input, so fonts with wrong table checksums are refused.
- **Glyph cache.** 1024 x 1024 x 4 layers, R8. A character is drawn when it is first asked for, on that thread, and written with `nvnTextureWriteTexels` to a place not used before. Nothing is ever thrown out; when it is full (about 1900 characters), further ones are left out.
- **Sizes.** The size of an outline font is its em square. The game's bitmap fonts were made from the same outlines at 50, which is the size it asks for, and the widths agree. A pair of fonts takes the larger line feed and height of its two; the text styles (scale 0.84 with 15 extra, 0.8 with 18, 0.74 with 22) all give lines 70 apart with that.
- **Kinds of fonts.** The headers do not say what each class overrides, so the functions of `nn::font::Font` look at a mark at 0x0c of the object.

Test: `sh tests/font/build.sh` (your own copy's fonts in `FONTS`; pictures go to `local/font`).

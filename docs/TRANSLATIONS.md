# Languages and translations

## The game's own languages

Your copy of the game has its text in 13 languages: English (US and UK), German, French (France and Canada), Spanish (Spain and Latin America),
Italian, Dutch, Japanese, Korean and Chinese (Simplified and Traditional). **Text language**, in the launcher and in Settings > General >
Language, chooses one. **Auto** takes your computer's or phone's. You can change it while you play, also in the middle of a save.

**Menu language** is that of Paper Cut Encore's own menus: the same languages, and Brazilian Portuguese, Russian and Polish. **Auto**
follows the game's text. A [language pack](LANGUAGE_PACKS.md) adds another.

## Playing a translation made by fans

A translation is a mod. Add it like any other: Settings > Games and mods > Mods, or drop it on the window. Paper Cut Encore contains
and downloads none: you get it from its authors.

- **One made for Paper Cut Encore** then stands in the list "Text language" under its own name. It counts only while it is chosen. When the
  game doesn't have your computer's language and the translation does, Auto takes the translation.
- **One made for the console** (a `romfs` folder with message files) lies in the place of one of the game's languages. If that is
  American English, it works with English (US). If it is another, the list has an entry with the mod's name, which chooses the right one.

Saves are the same with every translation. When you change between a translation of files and the very language in whose place it is, the
new text comes with the next start.

## Making one

1. Settings > General > Language > **Write the game's messages as a text pack template** writes all of the game's texts, in the language that you play in, into
   `mods/game-text-pack/texts/`. They come from your own copy: share only what you wrote yourself.
2. Rename the folder, and fill in its `translation.txt`:

       name = Português (Brasil)
       code = pt-br
       over = es
       credits = who made it

   | Key | |
   |---|---|
   | `name` | the language in its own words, for the list |
   | `code` | its code. The menus are in this language when there are menus in it, from Paper Cut Encore or from a language pack |
   | `over` | the game's language that shows wherever you have no text yet: `en-US` (without this line), `en-GB`, `de`, `fr`, `fr-CA`, `es-ES`, `es` (Latin America), `it`, `nl`, `ja`, `ko`, `zh` or `zh-TW`. Take the one whose text you translated from |
   | `credits` | who made it |

3. Translate the texts: [MODDING.md](MODDING.md), `texts/`, explains the lines and the game's tags. Take out the lines that you haven't
   translated, or leave them.
4. Turn the mod on and choose it in "Text language".

Letters: the game's fonts have those of Western Europe and Cyrillic. Polish letters are lent by the menus' font while the menus are in Polish. For others put a
font into `fonts/` ([MODDING.md](MODDING.md)). Pictures with words in them can be changed in `textures/` or `romfs/`, like in any mod.

`examples/mods/hello-translation` is a small one to begin with. A mod can hold a `lang/` folder, too, and bring the menus along.

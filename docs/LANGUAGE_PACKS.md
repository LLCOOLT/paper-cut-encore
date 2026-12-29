# Language packs

A **language pack** translates Paper Cut Encore's own menus (the settings, the launcher) into a language of your own, or fixes the texts of a
language it already has. It is a folder of plain text files in the mods folder: no rebuild, no tools.

The game's own text (dialogue, items, the original menus) is not part of it: to change that, see [Mods](MODDING.md) (`texts/`).

## Where it goes

    mods/NAME/lang/pack.txt      name=Esperanto
                                 code=eo
                                 for=menus
    mods/NAME/lang/strings.txt   the texts; any number of .txt files

## The quickest start

General > Language > Language packs > **Make a language pack template** writes one with every English text and an empty
line under each. Pressed again after an update it adds the new ones at the end. "Reload language packs" shows changes at once.

## pack.txt

`name` is what the list of languages shows. A `code` that the program has already (`de`, `fr`, `es`, `it`, `ja`,
`ko`, `nl`, `pl`, `zh-hans` and so on) changes that language's texts. `fallback=es` takes what the pack lacks from another
language than English, and `font=myfont.ttf` brings letters that the menus' font hasn't got.

## The texts

The texts are in UTF-8, the English one as it is shown, the translation in the line under it, and an empty line between two:

    # a note
    Settings
    Agordoj

    Close
    Fermi

`\n` is a new line in a text. `%s`, `%d` and `%%`, and the buttons in braces such as `{A}`, stay as they are and in their order;
a translation in which they differ isn't used. `examples/mods/hello-language` is a small pack.

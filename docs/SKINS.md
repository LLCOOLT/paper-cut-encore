# Skins

A skin gives a character other clothes: other pictures for some of the pieces of paper that he is made of. The pieces move
as they always do. The Wardrobe's page "Skins" (pause menu, options, Extras) chooses one for Mario, each partner, and Luigi,
Peach and Bowser when you play as them.

    skins/NAME/character.txt        in the save folder
    skins/NAME/FILE/TEXTURE.png     one picture; FILE and TEXTURE are the game's names

`character.txt` has three lines. The base is one of mario, goombella, koops, flurrie, yoshi, vivian, bobbery, mowz, luigi,
peach and bowser:

    name = Vampire
    author = Somebody
    base = goombella

**Make one.** Stand where the character is and choose "Pictures to paint on". It writes the pictures into a new folder in
`skins`. Paint over them, delete those you don't change, choose the skin, and use "Read the folder again" after each change.
A picture can have any size but should keep its shape; it is scaled to the size the game has. The front and the back of a
partner are two files, such as `KURS` and `KURS_Back`.

**Share one** only with pictures you have painted yourself. Those the game wrote belong to the game.

A piece with a picture of the skin keeps that picture's colours; the Wardrobe's colours change the other pieces.

#ifndef PORT_LUIGI_JOIN_WORDS_H
#define PORT_LUIGI_JOIN_WORDS_H

/* What Luigi's partners say when they join (translated through portTrMessage, port/assets/lang/<code>/luigi-join-070.txt).
 * The scene around the words is each game's own. By the friend's number, port/superluigi.h's PORT_SL_FRIEND_*. */
#include "port/superluigi.h"

/* his offer: Luigi the one playing (a reunion; no name in it: msgSearch swaps Luigi's and Mario's names in a
   message then), anyone else ("Mario" there: the pick's name put in by msgSearch, Peach's or Bowser's) */
static const char* const kPortLuigiAskLuigi[PORT_SL_FRIENDS] = {
    "",
    "Hey, it's you! You came back for me! Our trip through the Waffle Kingdom was the best. Can I come along "
    "this time too?<o>",
    "Hey, it's you! You came back for me! My fuse has been sizzling ever since our last adventure. Ready for "
    "another one?<o>",
    "Hey, it's you! You came back for me! This old shell still has plenty of spin in it. Shall I come along?<o>",
    "Oh, it's you! You came back for me! I've been blooming for another adventure. Shall I come along?<o>",
    "Boo! Ha ha, it's you! You came back for me! Ready to give everyone a fright again? Take me along!<o>",
    "Hey, it's you! You came back for me! This time, put me in the story, OK? Let me come along!<o>",
};
static const char* const kPortLuigiAskOther[PORT_SL_FRIENDS] = {
    "",
    "You're Luigi's pal, right? Hi, Mario! Any friend of his is a friend of mine. Mind if I tag along?<o>",
    "Hey there, Mario! Luigi's buddy is my buddy. I'm itching to blow something up. Take me with you?<o>",
    "Luigi's friend, huh? Then you're all right by me, Mario. My shell's tough. Need a hand?<o>",
    "Oh my, Luigi's friend! Hello, Mario! I've been rooted here so long... Could I come along?<o>",
    "Boo! Ha ha, got you! You're Luigi's pal Mario, right? Let me tag along. I'll keep things spooky!<o>",
    "You're Luigi's pal, Mario? Then let me spin along with you. I'll make it into a story yet!<o>",
};
/* when he can't join though the setting is on (join regardless: never for his host; his kind locked on
   an Archipelago slot) */
static const char* const kPortLuigiNotYet[PORT_SL_FRIENDS] = {
    "",
    "My tentacles aren't ready for the road yet. Come find me later!<k>",
    "My fuse isn't ready for the road yet. Come find me later!<k>",
    "My shell needs a little more polish first. Come find me later!<k>",
    "My petals aren't ready for the road yet. Come find me later!<k>",
    "I'm not ready to haunt the road yet. Come find me later!<k>",
    "I'm still getting my spin up. Come find me later!<k>",
};
static const char* const kPortLuigiGo[PORT_SL_FRIENDS] = {
    "",
    "Yippee! Let's go!<k>",
    "Kaboom! Let's roll!<k>",
    "All right! Let's get rolling!<k>",
    "Lovely! Off we go!<k>",
    "Hee hee! Let's go scare someone!<k>",
    "Whee! Let's spin!<k>",
};
/* Patty's own line before his offer (he has no game line), and Goombella's Tattle of him */
#define PORT_LUIGI_PATTY_HELLO                                                                                                   \
    "Luigi told everyone about the others... I was there too, you know! Nobody ever put me in his book.<k>"
#define PORT_LUIGI_PATTY_TATTLE                                                                                                  \
    "That's Patty. He's a Spania...\nsort of. All those colorful rings,\nstacked up like a burger!\n<k>\n<p>\n"   \
    "He says he went on an adventure\nwith Luigi, but he's not in any\nof Luigi's stories. Poor guy.\n<k>"
#define PORT_LUIGI_POINT_LINE "Oh, and my pal %s is hanging around here. Go say hi!<k>"
#define PORT_LUIGI_JOINED_LINE "%s joined your party!<k>"

#endif

/* The reunions at the inns (core/include/port/inn_chat_list.h). Append only: a reunion's place in the list is what the
 * files keep of the heard ones. */
#include "port/inn_chat_list.h"

#include <stddef.h>

#include "port/pm64.h"

enum { GOOMBELLA = 1, KOOPS, BOBBERY, YOSHI, FLURRIE, VIVIAN, MOWZ };
#define PM64_WHO INN_CHAT_PM64

static const InnChat kReunions[] = {
    /* 0: Goombario and Goombella */
    {0, PM64_WHO + PM64_PARTNER_GOOMBARIO, GOOMBELLA,
     {{PM64_WHO + PM64_PARTNER_GOOMBARIO, "{1}! Mario says you know every enemy by heart. So do I!"},
      {GOOMBELLA, "So you're {A}, the Tattler before me. I've read all about you."},
      {PM64_WHO + PM64_PARTNER_GOOMBARIO, "Ha! Then let's settle it. Tomorrow, whoever Tattles more enemies wins."},
      {GOOMBELLA, "You're on. The loser carries the notebooks."},
      {PM64_WHO + PM64_PARTNER_GOOMBARIO, "Deal. ...Is Mario snoring?"}}},
    /* 1: Kooper and Koops */
    {0, PM64_WHO + PM64_PARTNER_KOOPER, KOOPS,
     {{PM64_WHO + PM64_PARTNER_KOOPER, "So you're {2}. Mario said there was another Koopa with a shell toss."},
      {KOOPS, "Th-that's me. And you're {B}, the one who went all the way to Bowser's castle?"},
      {PM64_WHO + PM64_PARTNER_KOOPER, "Sure was. My knees shook the whole way, if you want the truth."},
      {KOOPS, "Yours too? I thought I was the only one."},
      {PM64_WHO + PM64_PARTNER_KOOPER, "Every Koopa's knees shake. The brave ones keep walking. Sleep well, partner."}}},
    /* 2: Bombette and Bobbery */
    {0, PM64_WHO + PM64_PARTNER_BOMBETTE, BOBBERY,
     {{PM64_WHO + PM64_PARTNER_BOMBETTE, "Mr. {3}? Is it true you sailed across the whole sea?"},
      {BOBBERY, "Aye, lass, more than once. And who might you be?"},
      {PM64_WHO + PM64_PARTNER_BOMBETTE, "{C}! I once blew a hole in a fortress wall to help Mario."},
      {BOBBERY, "Bwahaha! A Bob-omb after my own fuse. You remind me of someone dear."},
      {PM64_WHO + PM64_PARTNER_BOMBETTE, "Then tell me about her tomorrow. I'll listen to every word."}}},
    /* 3: Bow and Vivian */
    {0, PM64_WHO + PM64_PARTNER_BOW, VIVIAN,
     {{PM64_WHO + PM64_PARTNER_BOW, "So. You're the shadow who follows Mario around now. {6}, is it?"},
      {VIVIAN, "Um, yes. And you're {H}, the Boo from the big mansion..."},
      {PM64_WHO + PM64_PARTNER_BOW, "Lady {H}, if you please. Still, ghosts and shadows should stick together."},
      {VIVIAN, "Hee hee. Do you hide Mario too, when things get scary?"},
      {PM64_WHO + PM64_PARTNER_BOW, "Constantly. Our hero would be lost without us. Good night, dear."}}},
};

const InnChat* portInnReunion(int i) {
    return i >= 0 && i < (int)(sizeof(kReunions) / sizeof(kReunions[0])) ? &kReunions[i] : NULL;
}

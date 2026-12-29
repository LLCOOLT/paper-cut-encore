#pragma once
// The friends from the linked games and from Luigi's story who walk and fight in the place of one of Mario's partners. A friend
// has the number that Paper Cut's own code has for him (port/members.h). Who stands in which place, who has joined and what else
// the linked games keep for a file is in the save itself.
#include <string>
#include <vector>

#include "types.h"

namespace linked {

/** The value of a setting of Paper Cut's. */
int GetSetting(const char* key, int standard, int low, int high);

/** What the linked games keep for the file being played. */
int GetKept(const std::string& key, int standard = 0);
void Keep(const std::string& key, int value);
/** A new game begins: whatever older versions noted beside the place it is saved in isn't its own. */
void BeginFile();
/** A file is copied that may still have its notes beside it, as older versions kept them. */
void CopyOldKept(int from, int to);

/** The partner (pouch::PARTY_*) in whose place the friend stands, 0: there is no such friend. */
int GetPlace(int member);
/** He has joined, his game is here and switched on, and the partner whose place he takes is with Mario. */
bool IsAvailable(int member);
/** Who may stand in that place now: the partner himself first. */
std::vector<int> GetChoices(int place);
/** Who stands there: a friend's number, or the partner's own. */
int GetWorn(int place);
void Wear(int place, int member);

/** A friend has the place although the partner himself hasn't joined yet. */
bool IsLent(int place);
/** The friends a mode can add to its party: those whose game is linked and whose place is free. */
std::vector<int> GetNewcomers();
/** In a mode's party: he has the place from now on, whether he has joined in the file or not (a partner's own number: nobody has). */
void PutInParty(int place, int member);

/** The number of Paper Mario 64's partner, the Pixl or Luigi's partner there, 0: none. */
int GetWornPm64(int place);
int GetWornPixl(int place);
int GetWornLuigi(int place);
/** The linked GameCube disc has Patty, the sixth of them (linked_paper_look.cpp). */
bool HasPatty();
/** Somebody on the field is told of: Tippi and Tiptron float over to him meanwhile (linked_partners.cpp). */
void ShowTattled(float x, float y, float z, float height);

/** As UTF-8. */
std::string GetName(int member);

/** Paper Mario 64's partners are switched on and its ROM is linked. */
bool HasPm64Partners();
bool HasPixls();
bool HasLuigisPartners();

/** Marks one as joined, whatever the settings say. */
void Join(int member);
bool HasJoined(int member);

/** A place in the battle or on the field that shows a friend: `count` in all since the start, to tell that something changed. */
unsigned GetChangeCount();

}  // namespace linked

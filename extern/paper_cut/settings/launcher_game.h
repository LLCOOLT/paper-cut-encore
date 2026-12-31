// What the launcher (launcher_ui.cpp) asks of the game it starts. The launcher itself is the same for every game: its
// stage, its pages, its lists and pop-ups. What a copy of the game is (a disc image, a folder), what is said of it, how
// it is started and what its saves are, each game answers in a file of its own (the GameCube game: launcher_disc.cpp).
#pragma once

#include "port/save_files.h" // PortSaveInfo
#include "port/versions.h"

#include <imgui.h>

#include <string>
#include <vector>

// One copy of the game in the list
struct LauncherCopy {
  std::string path;
  std::string name; // the file's name, as the list shows it
  const PortVersionInfo* version = nullptr; // nullptr: unreadable or not the game
  bool exists = true;
  // its banner (the picture a GameCube's menu shows for it), read from the disc when it's probed
  std::vector<unsigned char> bannerPixels; // 96x32 RGBA8, until its picture is made
  bool hasBanner = false;
  // its picture, 3:1 as the banner but large (pictureOf), made at its first draw; each texture half the size
  // of the one before, down to the banner's, so a small row draws one near its own size
  struct Level {
    ImTextureID tex{};
    int w = 0, h = 0;
  };
  std::vector<Level> picture;
  bool pictureTried = false;
  // its code files (main.dol, rel/*.rel) against its release's (launcherCopyCheck): -1 not checked yet, -2 can't tell,
  // else how many differ (a modded disc: its code changes don't all run in Paper Cut)
  int codeDiffer = -1;
  int codeFiles = 0;
  std::string fault; // why it can't be played, as the game's own check says it (translated; "": launcherCopyProblem's)
};

// The launcher's words for a copy of the game, in English (each for portTr), and what is different with it
struct LauncherGame {
  const char* copies;      // the left wing's heading: "Your discs"
  const char* noCopies;    // under it while there is none
  const char* addCopy;     // the welcome's line in the middle: what to add
  const char* unknownCopy; // a copy that isn't the game's (the plate; the list's label)
  const char* notTheGame;
  const char* missingCopy;
  const char* copyId;      // the plate's second line, a format of the version's id: "Disc ID %s"
  const char* dropHint;    // Add a game...'s tooltip
  const char* reading;     // under the spinner while a copy is read, at the start and when one was picked
  const char* readingPicked;
  const char* about;       // the About page's first paragraph
  const char* version;     // the program's version ("0.7.1")
  bool folders;            // a copy is a folder: Add a game... opens the folder picker, and the files are the second button's
  bool isRemake;           // the game is the remake itself: no card to link it in Your games
  bool ownTextOnly;        // it reads no other release's text: no Text language in the language row
  const char* noLinks;     // it can't use any other game yet: said under Your games in place of the lines (nullptr: it can)
  // the About page's button to the program for another version of the game: that one opened when it is on this device, else
  // the page to get it from
  const char* otherLink;      // the page (nullptr: no button)
  const char* otherGet;       // the button's label while it isn't here, and the line under it
  const char* otherGetNote;
  const char* otherOpen;      // the same once it is
  const char* otherOpenNote;
  const unsigned char* otherIcon; // its picture beside the button, a PNG of 512 x 512
  unsigned otherIconSize;
  bool (*otherIsHere)();      // asked for each frame
  bool (*otherStart)();       // false: it couldn't (the page is opened)
};
const LauncherGame& launcherGame();

// ---- a copy ----
// d.path looked at: its name, version, exists, banner. Any thread. userDir: the user folder
void launcherCopyProbe(const std::string& userDir, LauncherCopy& d);
// Its picture, RGBA8, 3:1, at least 96x32, into px; false: it has none (a blank card is drawn)
bool launcherCopyPicture(const std::string& userDir, LauncherCopy& d, std::vector<unsigned char>& px, int& w, int& h);
// The art made from it ahead (into the art cache), off the frame's thread
void launcherCopyArt(const std::string& userDir, const LauncherCopy& d);
// Its code against its release's, once: codeDiffer and codeFiles. Any thread
void launcherCopyCheck(const std::string& userDir, LauncherCopy& d);
// a modded copy's notice: answered before; answered now
bool launcherCopyAnswered(const std::string& userDir, const LauncherCopy& d);
void launcherCopyAnswer(const std::string& userDir, const LauncherCopy& d);
// its version's region for its tag: "JP", "US", "EU"...
const char* launcherCopyRegion(const PortVersionInfo* v);
// What Play does with it: "" it plays, else why not (translated)
std::string launcherCopyProblem(const LauncherCopy& d);
// Copies lying where the game looks by itself (the program's folder...), for a library that hasn't them yet
std::vector<std::string> launcherCopiesFound(const std::string& userDir);
// The game's own folder picker: true once it has answered (*path "" cancelled). False: it has none, and the system's
// folder dialog is opened
bool launcherPickFolder(std::string* path);
// It is played by another program of this one's kind (another release's build), which Play starts: the button says so
bool launcherCopyStartsOther(const LauncherCopy& d);
// ...started now; this program then ends and the call doesn't return. False: it couldn't, *status says why
bool launcherCopyStartOther(const LauncherCopy& d, std::string* status);

// ---- the saves of this program's release ----
struct LauncherSaves {
  PortSaveInfo info[4] = {};
  bool any = false;
  int firstFree = -1; // the first file without a save, for New adventure; -1 none (or the game can't be told to start one)
  bool there = false; // the saves could be read at all
};
LauncherSaves launcherSavesRead();

// ---- Your games: games to link that only this game can use ----
struct LauncherOtherGame {
  const char* id;      // for its items: letters and _
  const char* name;    // English
  std::string state;   // translated: "Linked (US)", "Not linked"
  bool linked, lost;   // lost: linked before, not found now
  bool file, folder;   // what it is picked as
  const char* fileKinds; // ".rvz, .wia"
  const char* folderLabel;
  const char* about;   // what it adds, and what to pick (English)
  std::string note;    // what went wrong with the last pick (translated; "" nothing)
};
std::vector<LauncherOtherGame> launcherOtherGames();
void launcherOtherGamePick(const char* id, bool folder);
void launcherOtherGameUnlink(const char* id);

// ---- the pages ----
// The setup page (base, rules, packs) isn't this game's: Change... in the language row opens this page of the Settings
// tab instead. nullptr: the setup page
const char* launcherSetupTab();
// The licences on the About page, under their heading
void launcherLicences();

// A file or folder dropped on the window (an SDL_Event): 1 when the launcher took it. It asks for the events itself
// (portSettingsAddEventFirst); a program that hands them on by itself calls this
int launcherDropEvent(const void* sdlEvent);
// The window was closed: the launcher ends without a game (portLauncherRun gives 0). Where the frame's start ends the
// program itself: always false
bool launcherClosed();

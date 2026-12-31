// The registry of the settings page's rows (settings_rows.cpp): what features add with portSettingsAdd* and its like
// (core/include/port/settings.h), each with its place, its panel, its search and its lists for the Start menu. Nothing
// here draws or knows a backend: the page over it (settings_ui.cpp, or another game's) gives its own rows by own().
#pragma once

#include "port/companion.h"
#include "port/settings.h"

#include <cstddef>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace portrows {

// --- The settings (v2): each one an item with its tab, label, explanation
// and markers, drawn by the page and found by its search. Sections with
// several controls (button remapping, mods, warps...) are items too.

enum ItemFlags : unsigned {
  kNextStart = 1u,    // takes effect the next time the game starts
  kChangesPlay = 2u,  // changes how the game plays
  kChangesSaves = 4u, // changes what goes in a save
  kInGame = 8u,       // only with a game running (save states, warps)
};

struct Item;
using DrawFn = void (*)(PortSettings* s, const Item& it);

struct Item {
  const char* tab;
  const char* label;    // the control's label, and what search matches first
  const char* note;     // the explanation under it, or nullptr
  unsigned flags;
  DrawFn draw;
  const char* keywords; // more words search finds it by, or nullptr
  bool (*shown)(const PortSettings* s); // nullptr: always
  const void* data = nullptr;           // a feature's control: its Extra (below)
  int PortSettings::*field = nullptr;   // a next-start setting's value (Restart now)
  int (*shownNow)(void) = nullptr;      // a feature's control: shown only while this says so (portSettingsSetShown)
  void (*below)(int inGame) = nullptr;  // a feature's control: what it draws under its row (portSettingsSetBelow)
  // where it is shown (portSettingsPlace, settings_layout.cpp): set by place()
  const char* declTab = nullptr; // the tab it was added to (tab: where it is shown)
  const char* group = nullptr;   // the heading it sits under, or nullptr
  int order = 0;                 // its place in the tab
  bool isNew = false;            // new in this version
  bool section = false;          // a section (portSettingsAddSection)
  const char* lab = nullptr;     // a listed feature's row: its id (core/include/port/labs.h), hidden while it is off
  const char* mode = nullptr;    // a mode's row (core/include/port/labs.h's PortModeInfo): hidden while it is off
  bool folded = false;           // folded into another row (settings_layout.cpp's fold()): never shown
  bool experimental = false;     // tagged "Experimental" beside its name
};

// --- Features' own controls (portSettingsAdd*), for settings they declared
// (portSettingsDeclare): kept here and drawn after the fixed ones of their tab.
struct Extra {
  const char* key;
  int kind; // 0 toggle, 1 choice, 2 slider (sections: portSettingsAddSection)
  const char* const* choices;
  int count, min, max;
  const char* format;
  // a choice made of other settings (portSettingsAddChoiceOf; key: its id, no setting of its own):
  // read from them and written into them, through value, the copy the controls point at, and
  // synced, the choice the keys held when value was last read or written
  int (*get)(void) = nullptr;
  void (*set)(int) = nullptr;
  mutable int value = 0, synced = 0;
};

// one of the page's own plain controls, for the Start menu and portSettingsControls
struct PageField {
  const char* tab;
  const char* label;
  const char* note;
  unsigned flags;
  int kind;
  int PortSettings::*field; // or key
  const char* key;
  const char* const* choices;
  int count, min, max, step;
  const char* format;
  bool (*shown)(const PortSettings*);
};

// a list of choices' names of the page's own (the list to translate: $TTYD_TR_DUMP)
struct Names {
  const char* const* names;
  int count;
};

// What the page itself brings: its rows that no feature added, the plain ones of them again for the Start menu, and
// how a feature's row and a section are drawn. Answered once per game (settings_ui.cpp), asked at any time from the
// first static initializer on. Every pointer may be null with a count of 0.
struct Own {
  Item* items;
  size_t itemCount;
  const PageField* fields;
  size_t fieldCount;
  const Names* names;
  size_t nameCount;
  DrawFn drawExtra;
  DrawFn drawSection;
};
const Own& own();

template <class T> struct Range {
  T* first;
  size_t count;
  T* begin() const { return first; }
  T* end() const { return first + count; }
};
inline Range<Item> ownItems() { return {own().items, own().itemCount}; }
inline Range<const PageField> ownFields() { return {own().fields, own().fieldCount}; }

// a feature's row (its data is its Extra), not a section (whose data is what it draws) nor one of the page's own
inline bool isExtra(const Item& it) { return !it.section && it.data != nullptr; }

struct Overlay {
  void (*draw)(int pageOpen);
  int (*event)(const void* sdlEvent);
};

std::deque<Extra>& extras();
int* extraValue(const Extra& e);
std::vector<Item>& extraItems();
void place();
std::vector<std::string> allTabs();
std::vector<const Item*> allItems();
const char* itemKey(const Item& it);
bool perFileValue(const int* v);
std::vector<std::pair<std::string, std::string>>& insideList();
bool sameTab(const Item& a, const Item& b);
const char* insideOf(const Item& it);
bool covered(const Item& it);
int* itemValue(PortSettings* s, const Item& it);
bool placeHidden(const Item& it);
bool visible(const PortSettings* s, const Item& it, bool inGame);
bool matches(const Item& it, const char* query);
const char* pageOf(const Item& it);
bool onPage(const PortSettings* s, const Item& it, bool inGame);
bool rowPage(const char* label, std::string* tab, std::string* page);
bool isPage(const char* tab, const std::string& page);
// a tab and its page by a name from outside: "Graphics", "Graphics/Quality", a name or path of before the regroup, a row
void namedPlace(const std::string& want, std::string* tab, std::string* page);
std::vector<PortSettingsPageRow> pageRows(const std::string& tab, bool sections);
std::vector<Overlay>& overlays();
std::vector<int (*)(const void*)>& firstEvents();

} // namespace portrows

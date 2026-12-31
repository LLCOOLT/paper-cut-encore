// The registry of the settings page's rows (settings_rows.h): portSettingsAdd*, where each row goes, which are inside,
// under or hidden by another, the search's words, the Start menu's lists and the overlays. No backend and no drawing.
#include "settings_rows.h"

#include "port/changed_settings.h"
#include "port/labs.h"
#include "port/save_files.h"
#include "port/soft_crash.h" // (portSettingsFieldValue)
#include "port/tr.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

const char* portSettingsLabelOf(const char* key); // (settings_ui.h)

namespace portrows {

constexpr const char* kOnOff[] = {"Off", "On"};

std::deque<Extra>& extras() {
  static std::deque<Extra> sExtras; // stable addresses: the items point at them
  return sExtras;
}

// a control's value: its declared setting's (nullptr: not declared yet), or a choice of other
// settings' copy, read from them again unless a page's change to it waits for portSettingsApply
int* extraValue(const Extra& e) {
  if (e.get == nullptr) {
    return portSettingsFind(e.key);
  }
  if (e.value == e.synced) {
    e.value = e.synced = e.get();
  }
  return &e.value;
}

std::vector<Item>& extraItems() {
  static std::vector<Item> sItems;
  return sItems;
}

void addExtra(const char* tab, const char* label, const char* note, unsigned flags, const char* keywords,
              const Extra& e) {
  extras().push_back(e);
  Item it{tab, label, note, flags, own().drawExtra, keywords, nullptr};
  it.data = &extras().back();
  extraItems().push_back(it);
}

// Each item's place (settings_layout.cpp): its tab, group and order there, for
// the tab it was added to and its label; again whenever items were added.
size_t sPlaced;
void place() {
  if (sPlaced == own().itemCount + extraItems().size()) {
    return;
  }
  const auto one = [](Item& it) {
    if (it.declTab == nullptr) {
      it.declTab = it.tab;
    }
    PortSettingsPlaceInfo p;
    if (!portSettingsPlace(it.declTab, it.label, &p) && it.order == 0) {
      // (a new feature's control: shown where its feature says, last; give it a place there)
      static bool sLogged = std::getenv("TTYD_SETTINGS_LAYOUT_LOG") != nullptr;
      if (sLogged) {
        std::fprintf(stderr, "settings: \"%s\" (%s) has no place in settings_layout.cpp\n", it.label, it.declTab);
      }
    }
    it.tab = p.tab;
    it.group = p.group;
    it.order = p.order;
    it.isNew = p.isNew != 0;
    it.lab = p.lab;
    it.mode = p.mode;
    it.folded = p.folded != 0;
    it.experimental = p.experimental != 0;
  };
  for (Item& it : ownItems()) {
    one(it);
  }
  for (Item& it : extraItems()) {
    one(it);
  }
  sPlaced = own().itemCount + extraItems().size();
}

// the tabs: the layout's, then any other a feature named
std::vector<std::string> allTabs();

// every item, in its tab's order: by tab, then its place there (the
// unplaced ones last, as they were added)
std::vector<const Item*> allItems() {
  place();
  // (kept until an item is added, as place() keeps their places: sorted again every frame the page was up)
  static std::vector<const Item*> sKept;
  static size_t sKeptN = 0;
  static const Item* sKeptAt = nullptr;
  if (sKeptN == extraItems().size() && sKeptAt == extraItems().data() && !sKept.empty()) {
    return sKept;
  }
  sKeptN = extraItems().size();
  sKeptAt = extraItems().data();
  std::vector<const Item*>& v = sKept;
  v.clear();
  for (const Item& it : ownItems()) {
    v.push_back(&it);
  }
  for (const Item& it : extraItems()) {
    v.push_back(&it);
  }
  const std::vector<std::string> tabs = allTabs();
  const auto tabAt = [&tabs](const char* tab) {
    return std::find(tabs.begin(), tabs.end(), tab) - tabs.begin();
  };
  std::stable_sort(v.begin(), v.end(), [&tabAt](const Item* a, const Item* b) {
    const auto ta = tabAt(a->tab), tb = tabAt(b->tab);
    return ta != tb ? ta < tb : a->order < b->order;
  });
  return v;
}

std::vector<std::string> allTabs() {
  place();
  const char* order[64];
  const int n = portSettingsTabOrder(order, 64);
  std::vector<std::string> v(order, order + n);
  for (const Item& it : extraItems()) {
    if (std::find(v.begin(), v.end(), it.tab) == v.end()) {
      v.push_back(it.tab);
    }
  }
  return v;
}

const char* itemKey(const Item& it) {
  if (isExtra(it)) {
    return static_cast<const Extra*>(it.data)->key;
  }
  return std::strcmp(it.label, "Text speed") == 0 ? "text_speed" : std::strcmp(it.label, "Run speed") == 0 ? "run_speed" : nullptr;
}

// a setting kept with each save file now (core/include/port/save_files.h): its note says so
// The per-file settings' values, looked up once and kept until a setting is declared or changes (each key's lookup
// is a walk of every declared setting: asked for every row of every tab, it was most of the settings page's frame,
// 80 ms on a PC, and of the Start menu's Settings rows)
bool perFileValue(const int* v) {
  static std::vector<const int*> sValues;
  static unsigned sSig = 0;
  static bool sMade = false;
  if (v == nullptr) {
    return false;
  }
  const unsigned sig = portSettingsValuesHash(2166136261u);
  if (!sMade || sig != sSig) {
    sMade = true;
    sSig = sig;
    sValues.clear();
    for (int i = 0;; i++) {
      const char* key = portSaveFilesPerFileKeyAt(i);
      if (key == nullptr) {
        break;
      }
      if (const int* at = portSettingsFind(key)) {
        sValues.push_back(at);
      }
      if (const int* at = portSettingsFieldValue(key)) {
        sValues.push_back(at);
      }
    }
    std::sort(sValues.begin(), sValues.end());
  }
  return std::binary_search(sValues.begin(), sValues.end(), v);
}

// A row drawn inside a section's panel, at its top, not as a row of its own (portSettingsSetInside: a mode's options
// in its panel, settings merge 2): its label -> the section's label
std::vector<std::pair<std::string, std::string>>& insideList() {
  static std::vector<std::pair<std::string, std::string>> list;
  return list;
}
// (the list is by label alone, and a holder is only ever on its row's own tab: a row of the same name on another tab
// is not its. Tools' Items went into Graphics' Remake characters panel, a remake piece's name, and so was on no
// page of its own, found only by search: Discord 11-26)
bool sameTab(const Item& a, const Item& b) {
  return a.tab == nullptr || b.tab == nullptr || std::strcmp(a.tab, b.tab) == 0;
}
// a row this game leaves out (gPortSettingNotHere, labs.h) holds nothing: what would be in its panel is a row itself
bool leftOut(const Item& it) {
  return gPortSettingNotHere != nullptr && gPortSettingNotHere(it.declTab != nullptr ? it.declTab : it.tab, it.label) != 0;
}
const char* insideOf(const Item& it) {
  place(); // (each item's tab the one it is shown on, which sameTab compares)
  for (const auto& p : insideList()) {
    if (it.label != nullptr && p.first == it.label) {
      for (const Item& sec : extraItems()) { // (only when that row is there to hold it: a section, or a control)
        if (&sec != &it && sec.label != nullptr && p.second == sec.label && sameTab(sec, it) && !leftOut(sec)) {
          return sec.label;
        }
      }
      for (const Item& sec : ownItems()) { // (or one of the page's own: Save states, settings merge 7)
        if (&sec != &it && sec.label != nullptr && p.second == sec.label && sameTab(sec, it) && !leftOut(sec)) {
          return sec.label;
        }
      }
    }
  }
  return nullptr;
}

// rows covered by another that shows them already (portSettingsSetCovered): label -> the holder's label
std::vector<std::pair<std::string, std::string>>& coveredList() {
  static std::vector<std::pair<std::string, std::string>> list;
  return list;
}
bool covered(const Item& it) {
  for (const auto& p : coveredList()) {
    if (it.label != nullptr && p.first == it.label) {
      for (const Item& h : extraItems()) {
        if (&h != &it && h.label != nullptr && p.second == h.label) {
          return true;
        }
      }
    }
  }
  return false;
}

// a plain row's setting's value (core/include/port/changed_settings.h: its "changed" marker and Reset), or nullptr: a
// section, a choice of other settings (no default of its own), a built-in row not known by its key
int* itemValue(PortSettings* s, const Item& it) {
  if (it.section) {
    return nullptr;
  }
  if (isExtra(it)) {
    const Extra& e = *static_cast<const Extra*>(it.data);
    return e.get == nullptr ? extraValue(e) : nullptr;
  }
  if (it.field != nullptr) {
    return &(s->*it.field);
  }
  const char* key = itemKey(it);
  return key != nullptr ? portSettingsFieldValue(key) : nullptr;
}

// The Multiplayer rows that need a game running are the game's alone: the launcher's Settings tab (inGame false)
// has none of them, not as rows and not in its search (the players' seats and controllers, the room, its
// diagnostics; Players before one crashed). Every other Multiplayer row, the privacy ones among them (Paper notes,
// Paper echoes, Direct connection, About online), is set from the launcher too, as on the full page. The
// title menu's Multiplayer, the Start menu's tab and this page in the game keep them all.
bool launcherHides(const Item& it, bool inGame) {
  if (inGame) {
    return false;
  }
  const auto multi = [](const char* tab) { return tab != nullptr && std::strcmp(tab, "Multiplayer") == 0; };
  if (!multi(it.tab) && !multi(it.declTab)) {
    return false;
  }
  static const char* const kNeedsGame[] = {"Players", "Online room", "Online diagnostics"};
  for (const char* label : kNeedsGame) {
    if (it.label != nullptr && std::strcmp(it.label, label) == 0) {
      return true;
    }
  }
  return (it.flags & kInGame) != 0;
}

// a row hidden now: its Lab is off, or its mode's own switch (portSettingsPlaceHidden: never while the mode runs)
bool placeHidden(const Item& it) {
  // (the remake's own rules, each a row there: labs.h)
  const bool folded = it.folded && (gPortRemakeRuleHere == nullptr || !isExtra(it) ||
                                    gPortRemakeRuleHere(static_cast<const Extra*>(it.data)->key) == 0);
  if (folded || leftOut(it)) {
    return true;
  }
  if (it.lab == nullptr && it.mode == nullptr) {
    return false;
  }
  PortSettingsPlaceInfo p{};
  p.lab = it.lab;
  p.mode = it.mode;
  return portSettingsPlaceHidden(&p) != 0;
}

// Experimental (core/include/port/labs.h): a feature's rows only while its switch, if it has one, is on.
bool visible(const PortSettings* s, const Item& it, bool inGame) {
  return !launcherHides(it, inGame) && (inGame || !(it.flags & kInGame)) && (it.shown == nullptr || it.shown(s)) &&
         (it.shownNow == nullptr || it.shownNow() != 0) && !placeHidden(it);
}

// UTF-8 put in one case for search: lower case, and Latin-1's accented letters
// as their plain ones ("Über", "uber" and "ÜBER" all find "über"); Latin
// Extended-A, Greek and Cyrillic lower-cased too
void appendUtf8(std::string& out, uint32_t c) {
  if (c < 0x80) {
    out += char(c);
  } else if (c < 0x800) {
    out += char(0xC0 | (c >> 6));
    out += char(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    out += char(0xE0 | (c >> 12));
    out += char(0x80 | ((c >> 6) & 0x3F));
    out += char(0x80 | (c & 0x3F));
  } else {
    out += char(0xF0 | (c >> 18));
    out += char(0x80 | ((c >> 12) & 0x3F));
    out += char(0x80 | ((c >> 6) & 0x3F));
    out += char(0x80 | (c & 0x3F));
  }
}

std::string searchFold(const std::string& s) {
  // U+00C0..U+00FF as plain lower-case letters (0: kept, lower-cased)
  static const char kLatin1[] = "aaaaaaaceeeeiiii" "dnooooo\0ouuuuyts" // C0..DF (D7 ×, DE þ, DF ß kept)
                                "aaaaaaaceeeeiiii" "dnooooo\0ouuuuyty"; // E0..FF (F7 ÷)
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    const unsigned char b = static_cast<unsigned char>(s[i]);
    uint32_t c = b;
    size_t len = 1;
    if (b >= 0xC0 && b < 0xE0 && i + 1 < s.size()) {
      c = (b & 0x1F) << 6 | (s[i + 1] & 0x3F);
      len = 2;
    } else if (b >= 0xE0 && b < 0xF0 && i + 2 < s.size()) {
      c = (b & 0x0F) << 12 | (s[i + 1] & 0x3F) << 6 | (s[i + 2] & 0x3F);
      len = 3;
    } else if (b >= 0xF0 && i + 3 < s.size()) {
      c = (b & 0x07) << 18 | (s[i + 1] & 0x3F) << 12 | (s[i + 2] & 0x3F) << 6 | (s[i + 3] & 0x3F);
      len = 4;
    }
    i += len;
    if (c < 0x80) {
      out += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
      continue;
    }
    if (c >= 0xC0 && c <= 0xFF && c != 0xDE && c != 0xDF && c != 0xFE && kLatin1[c - 0xC0] != '\0') {
      out += kLatin1[c - 0xC0];
      continue;
    }
    if (c == 0xDE) {
      c = 0xFE; // Þ þ
    } else if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
      c |= 1; // (Latin Extended-A: capital even, small odd)
    } else if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
      c += c & 1; // (capital odd, small even)
    } else if ((c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) {
      c += 0x20; // Greek, Cyrillic
    } else if (c >= 0x400 && c <= 0x40F) {
      c += 0x50; // Cyrillic Ѐ..Џ
    }
    appendUtf8(out, c);
  }
  return out;
}

// an item's words, folded: kept until the menu language, the pick's name or a
// pack's text changes (search runs every frame over hundreds of items)
unsigned sHayGen = 1; // (counts the words made again: matches' kept answers go with them)
const std::string& haystack(const Item& it) {
  struct Hay {
    const char* label;
    const char* shownLabel;
    int lang;
    std::string text;
  };
  static std::unordered_map<const Item*, Hay> sHay;
  const int lang = portTrLanguage();
  const char* shown = portTr(it.label); // (a pack reloaded or Play as changed: another text)
  Hay& h = sHay[&it];
  if (h.label == it.label && h.shownLabel == shown && h.lang == lang) {
    return h.text;
  }
  std::string hay = std::string(it.tab) + " " + it.label + " " + (it.note ? it.note : "") + " " +
                    (it.keywords ? it.keywords : "") + " " + portTr(it.tab) + " " + shown + " " +
                    (it.note ? portTr(it.note) : "");
  if (it.group != nullptr) { // (its page's name finds it too)
    hay += std::string(" ") + it.group + " " + portTr(it.group);
  }
  if (it.declTab != nullptr && std::strcmp(it.declTab, it.tab) != 0) {
    // (and the tab it was on before the regroup: "Enhancements", "Practice", "Gameplay" still find their rows)
    hay += std::string(" ") + it.declTab + " " + portTr(it.declTab);
  }
  h.label = it.label;
  h.shownLabel = shown;
  h.lang = lang;
  h.text = searchFold(hay);
  sHayGen++;
  return h.text;
}

// case-insensitive: every word of query is in the item's words
// (the query folded once per query, and each item's answer kept until the query or any item's words change: the
// results ask every item every frame)
bool matches(const Item& it, const char* query) {
  static std::string sRaw, sFolded;
  static unsigned sQueryGen = 1;
  {
    // "changed" (or the menu language's word): the settings off their defaults (core/include/port/changed_settings.h),
    // asked every time (a value, not the words, decides)
    static std::string sAsked;
    static bool sChanged;
    if (sAsked != query) {
      sAsked = query;
      sChanged = portSettingsChangedQuery(query) != 0;
    }
    if (sChanged) {
      const int* v = itemValue(portSettings(), it);
      return v != nullptr && portSettingChanged(v);
    }
  }
  if (sRaw != query) {
    sRaw = query;
    sFolded = searchFold(sRaw);
    sQueryGen++;
  }
  struct Answer {
    unsigned queryGen, hayGen;
    bool hit;
  };
  static std::unordered_map<const Item*, Answer> sAnswers;
  const std::string& hay = haystack(it);
  Answer& a = sAnswers[&it];
  if (a.queryGen == sQueryGen && a.hayGen == sHayGen) {
    return a.hit;
  }
  a.queryGen = sQueryGen;
  a.hayGen = sHayGen;
  a.hit = false;
  const std::string& q = sFolded;
  size_t at = 0;
  while (at < q.size()) {
    while (at < q.size() && q[at] == ' ') {
      at++;
    }
    const size_t end = std::min(q.find(' ', at), q.size());
    if (end > at && hay.find(q.substr(at, end - at)) == std::string::npos) {
      return false;
    }
    at = end;
  }
  a.hit = true;
  return true;
}

// a row's page of its tab: its group; General's More for one with none (not listed)
const char* pageOf(const Item& it) {
  return it.group != nullptr ? it.group : "More";
}

// drawn as a row of its page now (not hidden, not inside another row's panel, not covered by one)
bool onPage(const PortSettings* s, const Item& it, bool inGame) {
  return visible(s, it, inGame) && insideOf(it) == nullptr && !covered(it);
}

// Where the row labelled label (English) is drawn: its tab and page, or its holder's when it is inside a
// panel. False when no control has that label.
bool rowPage(const char* label, std::string* tab, std::string* page) {
  place();
  const auto look = [](const char* l) -> const Item* {
    for (const Item& it : ownItems()) {
      if (it.label != nullptr && std::strcmp(it.label, l) == 0) {
        return &it;
      }
    }
    for (const Item& it : extraItems()) {
      if (it.label != nullptr && std::strcmp(it.label, l) == 0) {
        return &it;
      }
    }
    return nullptr;
  };
  const Item* it = label != nullptr ? look(label) : nullptr;
  if (it == nullptr) {
    return false;
  }
  if (const char* holder = insideOf(*it)) {
    if (const Item* h = look(holder)) {
      it = h;
    }
  }
  *tab = it->tab;
  *page = pageOf(*it);
  return true;
}

// a page of a tab, by their English names (settings_layout.cpp)
bool isPage(const char* tab, const std::string& page) {
  const char* pages[16];
  const int n = portSettingsTabPages(tab, pages, 16);
  for (int i = 0; i < n; i++) {
    if (page == pages[i]) {
      return true;
    }
  }
  return false;
}

// The tab and page of a place named from outside ($TTYD_SETTINGS_TAB, portSettingsOpenAt, portSettingsShowTab):
// "Graphics", "Graphics/Quality", and every name of before the regroup: an old tab or Enhancements page
// ("Practice", "Paper Mario 64": the tab and page that took most of it, portSettingsTabAlias) or an old path
// ending in a row's label ("Enhancements/Field/Fast travel": the row's own page, found by its label alone).
void namedPlace(const std::string& want, std::string* tabOut, std::string* pageOut) {
  std::vector<std::string> parts;
  size_t from = 0;
  while (from <= want.size()) {
    size_t cut = want.find('/', from);
    if (cut == std::string::npos) {
      cut = want.size();
    }
    std::string part = want.substr(from, cut - from);
    while (!part.empty() && part.front() == ' ') {
      part.erase(part.begin());
    }
    while (!part.empty() && part.back() == ' ') {
      part.pop_back();
    }
    if (!part.empty()) {
      parts.push_back(part);
    }
    from = cut + 1;
  }
  std::string tab, page;
  const char* first = parts.empty() ? nullptr : portSettingsTabAlias(parts[0].c_str());
  // ("Enhancements/Field": the old page, not the Remake rules' row "Field")
  const bool oldPage = parts.size() >= 2 && parts[parts.size() - 2] == "Enhancements" &&
                       portSettingsTabAlias(parts.back().c_str()) != nullptr;
  bool found = false;
  if (parts.size() == 2 && first != nullptr && isPage(first, parts[1])) {
    tab = first; // ("Tab/Page")
    page = parts[1];
    found = true;
  } else if (parts.size() >= 2 && !oldPage) {
    found = rowPage(parts.back().c_str(), &tab, &page); // (a path to a row: where the row is now)
  }
  if (!found) {
    for (size_t i = parts.size(); i-- > 0;) { // (the last part that names a tab, old or new: "Enhancements/Field")
      if (const char* now = portSettingsTabAlias(parts[i].c_str())) {
        const char* to = portSettingsTabAliasPage(parts[i].c_str());
        tab = now;
        page = to != nullptr ? to : "";
        if (i + 1 < parts.size() && isPage(now, parts[i + 1])) {
          page = parts[i + 1];
        }
        break;
      }
    }
    if (tab.empty() && (parts.size() != 1 || !rowPage(parts[0].c_str(), &tab, &page))) {
      tab = want; // (no such tab: the page shows its first, and a test's log says "not there")
      page.clear();
    }
  }
  *tabOut = tab;
  *pageOut = page;
}

// A tab's Start menu rows in the page's order (settings_layout.cpp): the plain
// controls, the built-in ones' from kPageFields and the features' from their
// portSettingsAdd*, and with sections the features' sections (kind 3)
std::vector<PortSettingsPageRow> pageRows(const std::string& tab, bool sections) {
  PortSettings* s = portSettings();
  place();
  struct Sorted {
    PortSettingsPageRow r;
    int order;
  };
  std::vector<Sorted> rows;
  for (const PageField& f : ownFields()) {
    PortSettingsPlaceInfo p;
    portSettingsPlace(f.tab, f.label, &p);
    if (tab != p.tab || (f.shown != nullptr && !f.shown(s)) || portSettingsPlaceHidden(&p) ||
        (gPortSettingNotHere != nullptr && gPortSettingNotHere(f.tab, f.label) != 0)) {
      continue;
    }
    int* v = f.field != nullptr ? &(s->*f.field) : portSettingsFind(f.key);
    if (v == nullptr) {
      continue;
    }
    rows.push_back({{{p.tab, f.label, f.note, f.flags | (perFileValue(v) ? PORT_SETTING_PER_FILE : 0u), f.kind, v,
                      f.kind == 0 ? kOnOff : f.choices,
                      f.kind == 0 ? 2 : f.count, f.min, f.max, f.step > 0 ? f.step : 1, f.format, p.experimental},
                     p.group},
                    p.order});
  }
  for (const Item& it : extraItems()) {
    if (tab != it.tab || (it.shownNow != nullptr && it.shownNow() == 0) || placeHidden(it)) {
      continue;
    }
    if (it.section) {
      if (sections) {
        rows.push_back({{{it.tab, it.label, it.note, it.flags, 3, nullptr, nullptr, 0, 0, 0, 1, nullptr, it.experimental},
                         it.group},
                        it.order});
      }
      continue;
    }
    // (a section's data is its draw function: only drawExtra's items hold an Extra)
    if (!isExtra(it)) {
      continue;
    }
    const Extra& e = *static_cast<const Extra*>(it.data);
    int* v = extraValue(e);
    if (v == nullptr || e.kind < 0 || e.kind > 2) {
      continue;
    }
    // a slider's step: a twentieth of its range (5 for a percentage), at least 1
    const int step = e.kind == 2 ? std::max(1, (e.max - e.min) / 20) : 1;
    rows.push_back({{{it.tab, it.label, it.note, it.flags | (perFileValue(v) ? PORT_SETTING_PER_FILE : 0u), e.kind, v,
                      e.kind == 0 ? kOnOff : e.choices,
                      e.kind == 0 ? 2 : e.count, e.min, e.max, step, e.format, it.experimental},
                     it.group},
                    it.order});
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Sorted& a, const Sorted& b) { return a.order < b.order; });
  std::vector<PortSettingsPageRow> out;
  for (const Sorted& r : rows) {
    out.push_back(r.r);
  }
  return out;
}

} // namespace portrows

using namespace portrows;

// --settings-layout-check (the build runs it after linking, CMakeLists.txt): every control, the page's own and
// the features', has its place in settings_layout.cpp; no Settings tab has more than 6 pages (Games and mods 7: a page a game); no page of a
// Settings tab or of the Modes tab has more than 8 rows that are not inside another row's panel (counted as
// declared: every row at once, whatever is hidden now; the two rows the Start menu's Settings home shows itself
// are not counted). Each offender is named on stderr. Returns how many. (tools/port/gen_settings_layout3.py
// does the same sums from the sources, without a build.)
extern "C" int portSettingsLayoutCheck(void) {
  constexpr int kMaxPages = 6, kMaxPagesGames = 7, kMaxRows = 8;
  int bad = 0;
  struct Page {
    std::string tab, page;
    std::vector<std::string> rows;
  };
  std::vector<Page> pages;
  const auto one = [&bad, &pages](const Item& it) {
    const char* tab = it.declTab != nullptr ? it.declTab : it.tab;
    PortSettingsPlaceInfo p;
    if (!portSettingsPlace(tab, it.label, &p)) {
      if (it.order == 0) {
        std::fprintf(stderr, "settings: \"%s\" (%s) has no place in settings_layout.cpp\n", it.label, tab);
        bad++;
      }
      return;
    }
    if (p.folded || p.home != 0 || p.group == nullptr || insideOf(it) != nullptr || covered(it)) {
      return; // (never a row of the page: folded away, the home's own, or drawn in another row's panel)
    }
    for (Page& pg : pages) {
      if (pg.tab == p.tab && pg.page == p.group) {
        if (std::find(pg.rows.begin(), pg.rows.end(), std::string(it.label)) == pg.rows.end()) {
          pg.rows.push_back(it.label); // (a label listed once, however many controls draw it by platform)
        }
        return;
      }
    }
    pages.push_back(Page{p.tab, p.group, {it.label}});
  };
  for (const Item& it : ownItems()) {
    one(it);
  }
  for (const Item& it : extraItems()) {
    one(it);
  }
  const char* tabs[64];
  const int n = portSettingsTabOrder(tabs, 64);
  for (int i = 0; i < n; i++) {
    const char* names[32];
    const int count = portSettingsTabPages(tabs[i], names, 32);
    // (Games and mods: a page per game, Paper Mario 64's two, so 7; its names short enough for one strip)
    const int most = std::strcmp(tabs[i], "Games and mods") == 0 ? kMaxPagesGames : kMaxPages;
    if (portSettingsTabKind(tabs[i]) != 0 && count > most) {
      std::fprintf(stderr, "settings: the %s tab has %d pages (at most %d)\n", tabs[i], count, most);
      bad++;
    }
  }
  for (const Page& pg : pages) {
    const bool budget = portSettingsTabKind(pg.tab.c_str()) != 0 || pg.tab == "Modes";
    if (budget && static_cast<int>(pg.rows.size()) > kMaxRows) {
      std::string list;
      for (const std::string& r : pg.rows) {
        list += (list.empty() ? "" : "; ") + r;
      }
      std::fprintf(stderr, "settings: %s > %s has %d rows (at most %d): %s\n", pg.tab.c_str(), pg.page.c_str(),
                   static_cast<int>(pg.rows.size()), kMaxRows, list.c_str());
      bad++;
    }
  }
  return bad;
}

extern "C" void portSettingsAddToggle(const char* tab, const char* label, const char* note, unsigned flags,
                                      const char* key, const char* keywords) {
  addExtra(tab, label, note, flags, keywords, Extra{key, 0, nullptr, 0, 0, 0, nullptr});
}

extern "C" void portSettingsAddChoice(const char* tab, const char* label, const char* note, unsigned flags,
                                      const char* key, const char* const* choices, int count, const char* keywords) {
  addExtra(tab, label, note, flags, keywords, Extra{key, 1, choices, count, 0, 0, nullptr});
}

extern "C" void portSettingsAddSlider(const char* tab, const char* label, const char* note, unsigned flags,
                                      const char* key, int min, int max, const char* format, const char* keywords) {
  addExtra(tab, label, note, flags, keywords, Extra{key, 2, nullptr, 0, min, max, format});
}

extern "C" void portSettingsAddChoiceOf(const char* tab, const char* label, const char* note, unsigned flags,
                                        const char* id, int (*get)(void), void (*set)(int),
                                        const char* const* choices, int count, const char* keywords) {
  Extra e{id, 1, choices, count, 0, 0, nullptr};
  e.get = get;
  e.set = set;
  addExtra(tab, label, note, flags, keywords, e);
}

extern "C" int* portSettingsChoiceOfValue(const char* id) {
  for (Extra& e : extras()) {
    if (e.get != nullptr && std::strcmp(e.key, id) == 0) {
      return extraValue(e);
    }
  }
  return nullptr;
}

extern "C" void portSettingsSyncChoicesOf(void) {
  for (Extra& e : extras()) {
    if (e.get != nullptr && e.value != e.synced) {
      e.set(e.value);
      e.synced = e.value;
    }
  }
}

extern "C" unsigned portSettingsShownHash(unsigned h) {
  for (const Item& it : extraItems()) {
    if (it.shownNow != nullptr) {
      h = (h ^ (it.shownNow() != 0 ? 1u : 2u)) * 16777619u;
    }
  }
  return h;
}

extern "C" void portSettingsSetShown(const char* key, int (*shown)(void)) {
  for (Item& it : extraItems()) {
    if (isExtra(it) && std::strcmp(static_cast<const Extra*>(it.data)->key, key) == 0) {
      it.shownNow = shown;
    }
  }
}

extern "C" void portSettingsSetCovered(const char* label, const char* holder) {
  coveredList().push_back({label, holder});
}

// rows shown under another place's row's name (portSettingsSetShownAs): label -> that name
std::vector<std::pair<const char*, const char*>>& shownAsList() {
  static std::vector<std::pair<const char*, const char*>> list;
  return list;
}

extern "C" void portSettingsSetShownAs(const char* label, const char* shown) {
  shownAsList().push_back({label, shown});
}

extern "C" const char* portSettingsShownAs(const char* label) {
  for (const auto& p : shownAsList()) {
    if (label != nullptr && std::strcmp(p.first, label) == 0) {
      return p.second;
    }
  }
  return nullptr;
}

extern "C" void portSettingsSetInside(const char* label, const char* section) {
  insideList().push_back({label, section});
}

// rows inside a section that are never shown without it (portSettingsSetInsideOnly)
std::vector<std::string>& insideOnlyList() {
  static std::vector<std::string> list;
  return list;
}

extern "C" void portSettingsSetInsideOnly(const char* label, const char* section) {
  insideList().push_back({label, section});
  insideOnlyList().push_back(label);
}

// a holder named section is there, and none of them on tab (tab nullptr: any): the entry is another tab's row's of
// the same name (insideOf's sameTab); or this game leaves the holder out
static bool holderElsewhere(const char* tab, const std::string& section) {
  place();
  bool any = false;
  const auto on = [&](const Item& sec) {
    if (sec.label != nullptr && section == sec.label) {
      any = true;
      return !leftOut(sec) && (tab == nullptr || sec.tab == nullptr || std::strcmp(sec.tab, tab) == 0);
    }
    return false;
  };
  for (const Item& sec : extraItems()) {
    if (on(sec)) {
      return false;
    }
  }
  for (const Item& sec : ownItems()) {
    if (on(sec)) {
      return false;
    }
  }
  return any;
}

extern "C" int portSettingsInsideOnly(const char* tab, const char* label) {
  for (const std::string& l : insideOnlyList()) {
    if (label != nullptr && l == label && portSettingsInsideOf(tab, label) != nullptr) {
      return 1;
    }
  }
  return 0;
}

// the section a row is drawn inside (portSettingsSetInside), or nullptr: the Start menu's layout B puts it in that
// section's panel too
extern "C" const char* portSettingsInsideOf(const char* tab, const char* label) {
  for (const auto& in : insideList()) {
    if (label != nullptr && in.first == label && !holderElsewhere(tab, in.second)) {
      return in.second.c_str();
    }
  }
  return nullptr;
}

extern "C" void portSettingsSetBelow(const char* key, void (*draw)(int inGame)) {
  for (Item& it : extraItems()) {
    if (isExtra(it) && std::strcmp(static_cast<const Extra*>(it.data)->key, key) == 0) {
      it.below = draw;
    }
  }
}

extern "C" void portSettingsSetChoices(const char* key, const char* const* names, int count) {
  for (Extra& e : extras()) {
    if (e.kind == 1 && std::strcmp(e.key, key) == 0) {
      e.choices = names;
      e.count = count;
    }
  }
}

// the sections' tabs and names, for the Start menu (portSettingsSections)
static std::vector<std::pair<const char*, const char*>>& sectionNames() {
  static std::vector<std::pair<const char*, const char*>> list;
  return list;
}

extern "C" void portSettingsAddSection(const char* tab, const char* label, const char* note, unsigned flags,
                                       void (*draw)(int inGame), const char* keywords) {
  Item it{tab, label, note, flags, own().drawSection, keywords, nullptr};
  it.data = reinterpret_cast<const void*>(draw);
  it.section = true;
  extraItems().push_back(it);
  sectionNames().push_back({tab, label});
}

extern "C" void portSettingsSetSection(const char* label, void (*draw)(int inGame), const char* note) {
  for (Item& it : extraItems()) {
    if (it.section && std::strcmp(it.label, label) == 0) {
      if (draw != nullptr) {
        it.data = reinterpret_cast<const void*>(draw);
      } else {
        it.shownNow = [] { return 0; };
      }
      it.note = note != nullptr ? note : it.note;
    }
  }
  if (draw == nullptr) {
    auto& names = sectionNames();
    names.erase(std::remove_if(names.begin(), names.end(), [&](const auto& s) { return std::strcmp(s.second, label) == 0; }),
                names.end());
  }
}

extern "C" int portSettingsSections(const char** tabs, const char** labels, int max) {
  int n = 0;
  for (const auto& s : sectionNames()) {
    if (n >= max) {
      static bool sTold;
      if (!sTold) { // (the caller's array is too small: the rest lose their Start menu rows)
        sTold = true;
        std::fprintf(stderr, "settings: %d sections, only %d listed\n", int(sectionNames().size()), max);
      }
      break;
    }
    PortSettingsPlaceInfo p; // (where it is shown)
    portSettingsPlace(s.first, s.second, &p);
    tabs[n] = p.tab;
    labels[n++] = s.second;
  }
  return n;
}

namespace portrows {
std::vector<Overlay>& overlays() {
  static std::vector<Overlay> list;
  return list;
}
std::vector<int (*)(const void*)>& firstEvents() {
  static std::vector<int (*)(const void*)> list;
  return list;
}
} // namespace portrows

extern "C" void portSettingsAddOverlay(void (*draw)(int pageOpen), int (*event)(const void* sdlEvent)) {
  overlays().push_back(Overlay{draw, event});
}

extern "C" void portSettingsAddEventFirst(int (*event)(const void* sdlEvent)) { firstEvents().push_back(event); }

// Console-accurate mode (features/console_accurate.cpp): the keys of the
// settings marked "changes play", the features' and Run speed
extern "C" int portSettingsPlayKeys(const char** keys, int max) {
  int n = 0;
  for (const Item& it : extraItems()) {
    // (a choice of other settings has no key of its own: those settings are listed by theirs)
    if (n < max && isExtra(it) && (it.flags & kChangesPlay) &&
        static_cast<const Extra*>(it.data)->get == nullptr) {
      keys[n++] = static_cast<const Extra*>(it.data)->key;
    }
  }
  if (n < max) {
    keys[n++] = "run_speed";
  }
  return n;
}

extern "C" int portSettingsControls(PortSettingsControl* out, int max) {
  int n = 0;
  // $TTYD_TR_DUMP (the list to translate, core/include/port/tr.h): every
  // choice's name once, the ones not on screen too
  static bool sDumped;
  if (!sDumped && std::getenv("TTYD_TR_DUMP") != nullptr) {
    sDumped = true;
    const auto names = [](const char* const* list, int count) {
      for (int i = 0; list != nullptr && i < count; i++) {
        portTr(list[i]);
      }
    };
    for (size_t i = 0; i < own().nameCount; i++) {
      names(own().names[i].names, own().names[i].count);
    }
    names(kOnOff, 2);
    for (const Extra& e : extras()) {
      names(e.choices, e.kind == 1 ? e.count : 0);
    }
  }
  for (const std::string& tab : allTabs()) {
    for (const PortSettingsPageRow& r : pageRows(tab, false)) {
      if (n < max) {
        out[n++] = r.c;
      }
    }
  }
  return n;
}

extern "C" int portSettingsPageRows(const char* tab, PortSettingsPageRow* out, int max) {
  int n = 0;
  for (const PortSettingsPageRow& r : pageRows(tab, true)) {
    if (n < max) {
      out[n++] = r;
    }
  }
  return n;
}

// A setting's name on the page by its key (English, for portTr), or nullptr when the page has no control of
// its own for it (an internal mark, a choice made of other settings): the undo offer after a crash names the
// setting changed by it (core/settings/features/soft_crash.cpp)
const char* portSettingsLabelOf(const char* key) {
  if (key == nullptr || key[0] == '\0') {
    return nullptr;
  }
  if (std::strcmp(key, "framerate") == 0) {
    return "Frame rate";
  }
  PortSettings* s = portSettings();
  const int* field = portSettingsFieldValue(key);
  for (const PageField& f : ownFields()) {
    if ((f.field != nullptr && field != nullptr && &(s->*f.field) == field) ||
        (f.field == nullptr && f.key != nullptr && std::strcmp(f.key, key) == 0)) {
      return f.label;
    }
  }
  for (const Item& it : extraItems()) {
    if (isExtra(it)) {
      const Extra& e = *static_cast<const Extra*>(it.data);
      if (e.get == nullptr && std::strcmp(e.key, key) == 0) {
        return it.label;
      }
    }
  }
  return nullptr;
}

// Experimental (core/include/port/labs.h): each feature's own switch, for one that changes play (its place:
// with its rows, settings_layout.cpp), found by its own words and its settings' labels
namespace {
const bool sLabsAdded = [] {
  for (int i = 0; i < portLabCount(); i++) {
    const PortLabInfo* l = portLabAt(i);
    bool modeSwitch = false; // (Remix's, Curtain call's: the mode's "Show" row, mode_switches.cpp)
    for (int m = 0; m < portModeCount(); m++) {
      modeSwitch |= std::strcmp(portModeAt(m)->key, l->key) == 0;
    }
    if (l->optIn && !modeSwitch && !portLabStashed(l->id)) { // (a stashed one has no switch: labs.h)
      portSettingsDeclare(l->key, l->on, 0, 1);
      portSettingsAddToggle(PORT_EXPERIMENTAL_TAB, l->name, l->note, l->flags, l->key, l->keywords);
      if (std::strcmp(l->id, "second_screen_controls") == 0) {
        portSettingsSetShown(l->key, portCompanionDualScreen); // (as Second screen, the row it serves: companion.cpp)
      }
    }
  }
  return true;
}();
} // namespace

// The Start menu's search (Settings Plan 2, G1): its own file, with this file's matching
#include "port/settings_search.h"
#include "settings_search.inc"

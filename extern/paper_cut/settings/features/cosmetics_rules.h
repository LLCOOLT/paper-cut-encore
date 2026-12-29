// The Wardrobe's colours, what they are (core/include/port/cosmetics.h): the palette, the slots, the themes, how a colour
// moves to another, and each character's parts by the colour and the place they have on the GameCube game's textures.
// cosmetics_slots.cpp keeps them; port/settings/features/cosmetics.cpp paints the GameCube game's textures with them, and
// settings/hd/remake_tint.cpp the remake's.
#pragma once

#include "port/cosmetics.h"
#include "port/gold_look.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace cosmetics {

// ------------------------------------------------------------- the palette

struct Named {
  const char* name;
  uint32_t rgb;
};
// 0 the game's own colour; the last, the slot's own colour from the picker
constexpr Named kPalette[] = {
    {"Original", 0},
    {"Red", 0xE62814},
    {"Luigi green", 0x28AA32},
    {"Wario yellow", 0xFAD21E},
    {"Waluigi purple", 0x6E2896},
    {"White", 0xEBEBEB},
    {"Blue", 0x2846E6},
    {"Navy", 0x1E2878},
    {"Sky blue", 0x5AAAF0},
    {"Pink", 0xF56EB4},
    {"Orange", 0xF58214},
    {"Black", 0x282830},
    {"Gold", 0xD7A528},
    {"Brown", 0x824B23},
    {"Custom (the colour picker)", 0},
};
constexpr int kColours = int(sizeof(kPalette) / sizeof(kPalette[0]));
constexpr int kCustom = kColours - 1;

// ------------------------------------------------------------------ slots

// (the order is the settings' and the Wardrobe's, PORT_COSMETIC_*: new ones at the end)
enum SlotId {
  kCap,
  kOveralls,
  kPartner,
  kHudHp,
  kHudFp,
  kHudSp,
  kKoopsShell,
  kKoopsHoodie,
  kFlurrieHair,
  kBobberyBody,
  kMowzMask,
  kVivian, // (Goombella's and hers were one slot, kPartner: hers starts as it was)
  kGoombellaHelmet,
  kFlurrieDress,
  kBobberyFuse,
  kVivianHat,
  kVivianHair,
  kMowzCape, // (the mask's colour while it is the game's: they were one slot)
  kHudMenu,  // the Start menu's pages (not a texture: their colours, src/window/win_root.c's winBgGX)
  // the Play as picks' own (docs/PLAY_AS.md): Luigi's, Peach's, Bowser's
  kLuigiCap,
  kLuigiOveralls,
  kPeachDress,
  kPeachCrown,
  kPeachHair,
  kPeachGloves,
  kPeachEarrings,
  kPeachShoes,
  kBowserShell,
  kBowserHair,
  kBowserSkin,
  kBowserSpikes,
  kBowserBracelets,
  // the outline: the ink line round every part of one character, one colour each (the outline pass below)
  kMarioOutline,
  kLuigiOutline,
  kPeachOutline,
  kBowserOutline,
  kGoombellaOutline,
  kKoopsOutline,
  kFlurrieOutline,
  kVivianOutline,
  kBobberyOutline,
  kMowzOutline,
  kYoshiOutline,
  kFlurrieJewelry, // her necklace, earrings and bracelets
  kSlots
};
// an outline's Auto (outlineSlot's only, its default): past the palette, so every other choice keeps its number
constexpr int kAuto = kColours;
static_assert(kAuto == PORT_COSMETIC_AUTO, "cosmetics.h's PORT_COSMETIC_AUTO");
static_assert(int(kFlurrieJewelry) == int(PORT_COSMETIC_FLURRIE_JEWELRY), "cosmetics.h's slot order");

inline bool outlineSlot(int s) { return s >= kMarioOutline && s <= kYoshiOutline; }
// Gold (port/include/port/gold_look.h): the colours of a frame carry one more entry past the slots, the Play as pick
// who wears gold (-1 none), so it is keyed, worn by the remake's models and heard from other players as a colour is
constexpr int kGold = PORT_GOLD_SLOT;
constexpr int kColourSlots = PORT_GOLD_SLOT + 1;
static_assert(int(kSlots) < kGold, "gold's entry past every slot");
// an outline's colour on Auto (slotColour, a look heard): this bit over the one colour of its main part's (autoOutline),
// so the ink pass gives each stretch of the line the shade of the part it borders (autoInk); whatever shows one
// colour for it (the Wardrobe's swatch, another player's older game) takes the low 24 bits
constexpr int64_t kInkAuto = int64_t(1) << 24;
static_assert(kInkAuto == PORT_COSMETIC_INK_AUTO, "cosmetics.h's PORT_COSMETIC_INK_AUTO");

struct Slot {
  const char* key;
  const char* rgbKey;
  const char* label;
  const char* note;
  const char* keywords;
  uint32_t defaultCustom;
  int* choice;
  int* rgb;
};
extern Slot sSlots[kSlots];

// whose each slot is: the Play as pick it dresses (0 Mario .. 3 Bowser), or -1
int slotPick(int s);

// The status bar's and the menus' themes: the banners' and the Start menu
// pages' colours together (0 the game's own). A part set in its own row
// keeps its own colour; the rest take the theme's. Each is readable on its
// own (light pages for the black text, banners deep enough for the white
// numbers), and all go through the colour-blind filter as any colour does
// (it is the whole picture's, display_aurora.c); High contrast's banners
// differ in lightness as well as hue, for every kind of colour blindness.
struct Theme {
  const char* name;
  uint32_t hp, fp, sp, menu;
};
constexpr Theme kThemes[] = {
    {"Original", 0, 0, 0, 0},
    {"Night", 0xB04A6E, 0xC07A2E, 0x4A6AB0, 0x3C4A82},
    {"Forest", 0xD0584E, 0xD4A23C, 0x4AA070, 0x3E8A4E},
    {"Ocean", 0xE87896, 0xEAA24E, 0x40A8DC, 0x2A7EB8},
    {"Candy", 0xF070B0, 0xF5B041, 0xA27AE6, 0xD866A8},
    {"High contrast", 0xE01828, 0xF0A800, 0x1C64E0, 0x484848},
    // the Glitz Pit's crimson, gold and purple: the Glitz Pit career's prize (the belt won once on this device,
    // port/include/port/glitz_career.h); locked, it is skipped by the Wardrobe and draws as the game's own
    {"Glitz Pit", 0xC8283C, 0xD8A020, 0x8A4AC8, 0xA02838},
    // a sunset's coral, amber, sky and plum: the weekend goal's reward (port/include/port/community_goal.h, the
    // Playbill's look.community); locked, as the Glitz Pit's
    {"Weekend", 0xE2574C, 0xF2B035, 0x4F8FE8, 0x6A3FA8},
};
constexpr int kThemeCount = int(sizeof(kThemes) / sizeof(kThemes[0]));
extern int* sTheme; // the setting "hud_theme"

constexpr int kThemeGlitz = 6;   // (kThemes' order is settings.txt's: new ones only ever go at the end)
constexpr int kThemeWeekend = 7;

// a theme can be worn (its prize is won); its colour for a slot, or -1 (none, or not one of the theme's)
bool themeOpen(int t);
int64_t themeColour(int s);
// Vivian's slot settled (cosmetics_slots.cpp); a slot's choice, inside the list; how many a slot steps through
void settle();
int choiceOf(int s);
int choicesOf(int s);
// the colour a slot asks for now, or -1: the game's own (an outline on Auto: with kInkAuto)
int64_t slotColour(int s);
// a part's line in one colour (from the game's own colours of the two slots), -1 for a slot that isn't one
int64_t autoInk(int outline, int part, int64_t now);
int64_t autoOutline(int s);

struct Hsl {
  float h, s, l; // h in degrees
};

inline Hsl toHsl(float r, float g, float b) {
  const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
  Hsl o{0.f, 0.f, (mx + mn) * 0.5f};
  const float d = mx - mn;
  if (d > 1e-5f) {
    o.s = o.l > 0.5f ? d / (2.f - mx - mn) : d / (mx + mn);
    if (mx == r) {
      o.h = (g - b) / d + (g < b ? 6.f : 0.f);
    } else if (mx == g) {
      o.h = (b - r) / d + 2.f;
    } else {
      o.h = (r - g) / d + 4.f;
    }
    o.h *= 60.f;
  }
  return o;
}

inline float hueToRgb(float p, float q, float t) {
  t -= std::floor(t);
  if (t < 1.f / 6.f) {
    return p + (q - p) * 6.f * t;
  }
  if (t < 0.5f) {
    return q;
  }
  if (t < 2.f / 3.f) {
    return p + (q - p) * (2.f / 3.f - t) * 6.f;
  }
  return p;
}

inline void toRgb(const Hsl& c, float* rgb) {
  if (c.s <= 1e-5f) {
    rgb[0] = rgb[1] = rgb[2] = c.l;
    return;
  }
  const float q = c.l < 0.5f ? c.l * (1.f + c.s) : c.l + c.s - c.l * c.s;
  const float p = 2.f * c.l - q;
  const float h = c.h / 360.f;
  rgb[0] = hueToRgb(p, q, h + 1.f / 3.f);
  rgb[1] = hueToRgb(p, q, h);
  rgb[2] = hueToRgb(p, q, h - 1.f / 3.f);
}

inline Hsl hslOf(uint32_t rgb) {
  return toHsl(float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f, float(rgb & 255) / 255.f);
}

// An outline's Auto: each stretch of the line takes the shade of the part it borders (relInk; the ink pass, kInkAuto),
// the cap's line from the cap's colour, the overalls' from the overalls' (the tester's ask, 11-25; per region, 0.7.1);
// a line beside a part in the game's own colour (or one with no Wardrobe colour: skin, shoes) keeps the game's ink.
// Its one colour (autoOutline, what the Wardrobe's swatch shows): the shade of the character's main part, the first
// of its parts recoloured in this order. While none of the parts is recoloured, the game's own line (-1). Yoshi has
// no part of the Wardrobe's (his colour is the game's own, each with its own line already): his Auto is the game's
// line.
//
// The shade (relInk): the game's own ink where the line is drawn, moved as the part beside it moved from the game's
// colour (ref) to the new one (to): its hue turned as far as the part's, its saturation and lightness scaled as the
// part's were. So the line keeps the darkness the game gives it against that very part, measured where it is drawn
// (the game's lines are 0.25 to 0.45 of their part's lightness, each its own), and a part worn in (or near) the
// game's own colour keeps (near) the game's own line. The game's small lean of hue (Mario's cap's line a little
// browner than the cap) is kept near the game's own hue and fades out as the new colour turns away from it (gone by
// 90 degrees), so a blue cap's line is navy, never violet or brown. Never lighter than 0.32 (Flurrie's, the palest
// line of the game's) nor than 0.75 of the part, unless the game's own ink there is: a white part still has a dark
// line.
//
// A part made darker than the game's (navy, brown, black): the line scaled as far would go near-black and hide the
// colour (the 0.6.0 Auto's floor, 11-23, was for this: a line the deeper shade of the part, never a near-black). So
// as the part goes darker, up to half the game's lightness, the line eases toward 0.55 of the part's lightness and
// 0.7 of its saturation (the 0.6.0 floor); a part as light as the game's or lighter keeps the game's own relation,
// whole.
constexpr float kInkLMax = 0.32f;
float hueDelta(float a, float b);
float ramp(float x, float from, float to);
inline Hsl relInk(const Hsl& ink, const Hsl& ref, const Hsl& to) {
  constexpr float kGrey = 0.12f; // (a part this unsaturated has no hue of its own to measure the turn from)
  Hsl o = ink;
  if (ref.s < kGrey) {
    if (to.s >= kGrey) { // (white gloves made red: the line the new colour's hue, about as saturated)
      o.h = to.h;
      o.s = std::clamp(to.s * 0.85f, 0.f, 1.f);
    }
  } else {
    const float lean = ink.s < 0.08f ? 0.f : std::clamp(hueDelta(ink.h, ref.h), -30.f, 30.f);
    o.h = to.h + lean * (1.f - ramp(std::fabs(hueDelta(to.h, ref.h)), 0.f, 90.f));
    o.s = std::clamp(ink.s * to.s / ref.s, 0.f, 1.f);
  }
  if (o.h < 0.f) {
    o.h += 360.f;
  } else if (o.h >= 360.f) {
    o.h -= 360.f;
  }
  const float lMax = std::max(ink.l, std::min(kInkLMax, to.l * 0.75f));
  o.l = std::clamp(ink.l * to.l / std::max(ref.l, 0.05f), 0.f, lMax);
  // (0 as light as the game's part or lighter, 1 half as light)
  const float dark = ramp(ref.l - to.l, 0.f, std::max(ref.l * 0.5f, 0.01f));
  if (dark > 0.f) {
    o.l += dark * std::max(0.f, std::min(to.l * 0.55f, kInkLMax) - o.l);
    if (to.s >= kGrey) {
      o.s += dark * std::max(0.f, to.s * 0.7f - o.s);
    }
  }
  return o;
}

inline uint32_t rgbOf(const Hsl& c) {
  float rgb[3];
  toRgb(c, rgb);
  return uint32_t(std::lround(std::clamp(rgb[0], 0.f, 1.f) * 255.f)) << 16 |
         uint32_t(std::lround(std::clamp(rgb[1], 0.f, 1.f) * 255.f)) << 8 |
         uint32_t(std::lround(std::clamp(rgb[2], 0.f, 1.f) * 255.f));
}

// a: the signed distance between two hues, -180..180
inline float hueDelta(float a, float b) {
  float d = std::fmod(a - b, 360.f);
  if (d > 180.f) {
    d -= 360.f;
  } else if (d < -180.f) {
    d += 360.f;
  }
  return d;
}

inline float ramp(float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.f, 1.f); }

// A part of a texture by its colour: the hues within half (fading out over
// soft more), saturated and light enough, and no lighter than lMax (fading
// out over 0.04: a lighter part of the same hue left alone); ref is its usual
// colour, the one a new colour stands in for (the shading around it moves
// with it). areas: where it is, where another part elsewhere has its colour:
// textures by their place in the file (a partner's: in their own file,
// wherever the texture is loaded from) and the part of each (0..1 across and
// down); none, everywhere. fallback: a slot whose colour it takes while its
// own is the game's (a part that had none of its own before).
struct Area {
  int tex;
  float x0 = 0.f, y0 = 0.f, x1 = 1.f, y1 = 1.f;
};

struct Region {
  int slot;
  float hue, half, soft;
  float satMin, lMin;
  Hsl ref;
  float lMax = 1.f;
  std::vector<Area> areas = {};
  int fallback = -1;
  // a part of no colour of its own (white gloves, grey bracelets): no more
  // saturated than satMax, and grey: the new colour's hue and saturation
  // taken whole (a grey's hue is noise), only its shading kept
  float satMax = 1.f;
  bool grey = false;
  // textures of the file it never touches, though they have its colour (Mario's tongue and sweat drops)
  std::vector<int> notTex = {};
  // and boxes of textures it never touches (Goombella's lamp's glass, as gold as her hair)
  std::vector<Area> notAreas = {};
  // no blends taken at its edges (Bowser's skin: the dark lines round it and on his belly are his outline's
  // red-brown, near the orange)
  bool noBlend = false;
};

inline bool excluded(const Region& r, int index) {
  return std::find(r.notTex.begin(), r.notTex.end(), index) != r.notTex.end();
}

inline Region without(Region r, std::vector<int> tex, std::vector<Area> boxes = {}) {
  r.notTex = std::move(tex);
  r.notAreas = std::move(boxes);
  return r;
}

inline Region blendless(Region r) {
  r.noBlend = true;
  return r;
}

// the textures of a list, whole
inline std::vector<Area> whole(std::initializer_list<int> tex) {
  std::vector<Area> a;
  for (int t : tex) {
    a.push_back(Area{t});
  }
  return a;
}

inline bool inTexture(const Region& r, int index) {
  if (excluded(r, index)) {
    return false;
  }
  if (r.areas.empty()) {
    return true;
  }
  for (const Area& a : r.areas) {
    if (a.tex == index) {
      return true;
    }
  }
  return false;
}

inline bool inArea(const Region& r, int index, float u, float v) {
  for (const Area& a : r.notAreas) {
    if (a.tex == index && u >= a.x0 && u < a.x1 && v >= a.y0 && v < a.y1) {
      return false;
    }
  }
  if (r.areas.empty()) {
    return r.notTex.empty() || !excluded(r, index);
  }
  for (const Area& a : r.areas) {
    if (a.tex == index && u >= a.x0 && u < a.x1 && v >= a.y0 && v < a.y1) {
      return true;
    }
  }
  return false;
}

// the colour a region takes now, or -1
inline int64_t regionColour(const Region& r, const int64_t* colours) {
  return colours[r.slot] >= 0 ? colours[r.slot] : r.fallback >= 0 ? colours[r.fallback] : -1;
}

inline float regionWeight(const Region& r, const Hsl& p) {
  const float dh = std::fabs(hueDelta(p.h, r.hue));
  const float wh = 1.f - ramp(dh, r.half, r.half + r.soft);
  if (wh <= 0.f) {
    return 0.f;
  }
  const float wl = r.lMax < 1.f ? 1.f - ramp(p.l, r.lMax, r.lMax + 0.04f) : 1.f;
  const float ws = r.satMax < 1.f ? 1.f - ramp(p.s, r.satMax, r.satMax + 0.08f) : 1.f;
  return wh * wl * ws * ramp(p.s, r.satMin - 0.1f, r.satMin) * ramp(p.l, r.lMin - 0.06f, r.lMin);
}

// p moved from r.ref to the colour to: the hue turned by the same amount,
// saturation scaled, lightness offset (its shading's steps kept, a little
// flatter)
// (a dark edge's darkness kept whatever the new colour: a texel as dark as the outline stays as dark,
// shading between that and the part's own lightness eases into the new colour's, so a white or yellow
// part keeps its dark rim against the outline instead of a pale notch in it)
inline float shiftLightness(const Region& r, const Hsl& p, const Hsl& to) {
  const float moved = std::clamp(to.l + (p.l - r.ref.l) * 0.8f, 0.f, 1.f);
  const float keep = 1.f - ramp(p.l, 0.2f, 0.45f);
  return std::min(moved, moved + (p.l - moved) * keep);
}

inline Hsl shift(const Region& r, const Hsl& p, const Hsl& to) {
  Hsl o;
  if (r.grey) {
    return Hsl{to.h, to.s, shiftLightness(r, p, to)};
  }
  // (the hue mostly the new colour's, so a shade's or a highlight's hue drift doesn't show the old colour
  // through; the saturation mostly kept, so a shade is the new colour darker, not a muddy grey of it)
  o.h = to.h + hueDelta(p.h, r.ref.h) * 0.25f;
  o.s = std::clamp(to.s * (0.7f + 0.3f * std::min(p.s / r.ref.s, 1.5f)), 0.f, 1.f);
  o.l = shiftLightness(r, p, to);
  return o;
}

// The partners, whose textures are known by their content wherever they're
// loaded from (cosmetic_textures.inc, tools/port/gen_cosmetic_textures.py):
// their own file, the Party page's, the menus' and the scenes'
enum Owner { kGoombella, kKoops, kBobbery, kFlurrie, kVivianOwner, kMowz, kYoshi, kOwners };

// Where a set's textures come from: an animation texture file, a status bar
// or menu icon (portHudIconTextures's part), or a partner's textures
// wherever they are (owner)
struct SetRule {
  const char* file; // nullptr: an icon's or a partner's
  int hudPart;
  std::vector<Region> regions;
  int owner = -1;
  int pick = -1; // the disc's own model of a Play as pick: recoloured only while it's the pick (else it's an NPC's)
  int face = -1; // a Play as pick's faces (portPlayAsFaceTextures)
  // Gold: the pick whose paper it is (-1 none: a partner's, the banners'), and its textures gold never touches (dust,
  // sweat, the hammers he holds: not his paper)
  int goldPick = -1;
  std::vector<int> noGold = {};
  int goldLast = -1; // (the last of his own textures: after the disc's come the hammers ours add)

  // the outline (the outline pass): the slot whose colour its ink takes (-1: none), how bright the ink
  // is at most (its brightest channel: Mario's dark brown is under 92, Peach's and Flurrie's paler), and
  // the textures and boxes with no outline to colour (eyes, which are ink-dark drawings of their own;
  // dust, sweat, hammers)
  int ink = -1;
  int inkMax = 80;
  int inkStep = 36; // (how far in colour the ink runs from where it started: Peach's dress has two inks)
  int inkLast = -1; // (the last texture with any: after the disc's own come the hammers ours add)
  std::vector<int> inkAll = {}; // (textures that are a line and nothing else: Ms. Mowz's tail)
  std::vector<int> noInk = {};
  std::vector<Area> noInkAreas = {};
  // (boxes whose every opaque texel is the line: a dark piece drawn behind a part, a little larger, so its rim
  // shows as the part's line: the dark copy of Bowser's cheek)
  std::vector<Area> inkAreas = {};
};

// every set there is, the same each time
std::vector<SetRule> makeSets();

// The settings of the slots and the theme declared (once, before settings.txt is read), and the rows of the Cosmetics
// page added (cosmetics_page.cpp)
void declare();
void addPage();

} // namespace cosmetics

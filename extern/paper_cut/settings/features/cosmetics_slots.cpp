// The Wardrobe's slots and themes (cosmetics_rules.h, core/include/port/cosmetics.h): the choices and colours, kept as
// settings, what the Wardrobe and its saved looks ask of them, and the parts of each character. Nothing is painted here.
#include "cosmetics_rules.h"

#include "port/glitz_career.h"
#include "port/labs.h"
#include "port/luigi.h"
#include "port/playbill.h"
#include "port/settings.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace cosmetics {

Slot sSlots[kSlots] = {
    {"cosmetic_cap", "cosmetic_cap_rgb", "Mario's cap and shirt", nullptr, "mario hat cap shirt colour color red",
     0xE62814},
    {"cosmetic_overalls", "cosmetic_overalls_rgb", "Mario's overalls", nullptr, "mario overalls colour color blue",
     0x2846E6},
    {"cosmetic_partner", "cosmetic_partner_rgb", "Goombella's hair", nullptr, "partner goombella hair colour color",
     0xFAD21E},
    {"cosmetic_hud_hp", "cosmetic_hud_hp_rgb", "HP banner", "Mario's and the partner's.",
     "hud status bar hp heart banner colour color", 0xFF8C96},
    {"cosmetic_hud_fp", "cosmetic_hud_fp_rgb", "FP banner", nullptr, "hud status bar fp flower banner colour color",
     0xE18C1E},
    {"cosmetic_hud_sp", "cosmetic_hud_sp_rgb", "Star Power banner", nullptr,
     "hud status bar star power sp banner colour color", 0x6EA5D2},
    {"cosmetic_koops_shell", "cosmetic_koops_shell_rgb", "Koops's shell", nullptr,
     "partner koops shell colour color green", 0x14A01E},
    {"cosmetic_koops_hoodie", "cosmetic_koops_hoodie_rgb", "Koops's hoodie", nullptr,
     "partner koops hoodie colour color blue", 0x94B2D1},
    {"cosmetic_flurrie_hair", "cosmetic_flurrie_hair_rgb", "Flurrie's hair", nullptr,
     "partner flurrie hair colour color purple", 0x8B76DA},
    {"cosmetic_bobbery_body", "cosmetic_bobbery_body_rgb", "Bobbery's body", nullptr,
     "partner bobbery body bomb colour color brown", 0x593F22},
    {"cosmetic_mowz_mask", "cosmetic_mowz_mask_rgb", "Ms. Mowz's mask", nullptr,
     "partner ms mowz mask colour color red", 0xCC2200},
    {"cosmetic_vivian", "cosmetic_vivian_rgb", "Vivian's body", nullptr, "partner vivian body colour color purple",
     0x8C2D8C},
    {"cosmetic_goombella_helmet", "cosmetic_goombella_helmet_rgb", "Goombella's helmet", nullptr,
     "partner goombella helmet hat colour color khaki", 0xBCC29A},
    {"cosmetic_flurrie_dress", "cosmetic_flurrie_dress_rgb", "Flurrie's dress", nullptr,
     "partner flurrie dress body cloud colour color lavender", 0xC4C0EC},
    {"cosmetic_bobbery_fuse", "cosmetic_bobbery_fuse_rgb", "Bobbery's fuse", nullptr,
     "partner bobbery fuse rope colour color gold", 0xD2A532},
    {"cosmetic_vivian_hat", "cosmetic_vivian_hat_rgb", "Vivian's hat", nullptr,
     "partner vivian hat colour color red pink", 0xE0245A},
    {"cosmetic_vivian_hair", "cosmetic_vivian_hair_rgb", "Vivian's hair", nullptr,
     "partner vivian hair colour color pink", 0xF8A8A0},
    {"cosmetic_mowz_cape", "cosmetic_mowz_cape_rgb", "Ms. Mowz's cape", "Its own colour, or the mask's.",
     "partner ms mowz cape colour color red", 0xCC2200},
    {"cosmetic_hud_menu", "cosmetic_hud_menu_rgb", "Menus", "The Start menu's pages, all in one colour.",
     "hud theme menu start pause page window colour color", 0x6E5AB4},
    {"cosmetic_luigi_cap", "cosmetic_luigi_cap_rgb", "Luigi's cap and shirt", nullptr,
     "play as luigi hat cap shirt colour color green", 0x3A9A35},
    {"cosmetic_luigi_overalls", "cosmetic_luigi_overalls_rgb", "Luigi's overalls", nullptr,
     "play as luigi overalls colour color blue", 0x1A50F4},
    {"cosmetic_peach_dress", "cosmetic_peach_dress_rgb", "Peach's dress", nullptr,
     "play as peach dress gown colour color pink", 0xF77CC8},
    {"cosmetic_peach_crown", "cosmetic_peach_crown_rgb", "Peach's crown", nullptr,
     "play as peach crown colour color gold", 0xF0C21A},
    {"cosmetic_peach_hair", "cosmetic_peach_hair_rgb", "Peach's hair", nullptr,
     "play as peach hair colour color blonde yellow", 0xFAD228},
    {"cosmetic_peach_gloves", "cosmetic_peach_gloves_rgb", "Peach's gloves", nullptr,
     "play as peach gloves colour color white", 0xDFE3E8},
    {"cosmetic_peach_earrings", "cosmetic_peach_earrings_rgb", "Peach's earrings", nullptr,
     "play as peach earrings jewels colour color blue", 0x1E7EB8},
    {"cosmetic_peach_shoes", "cosmetic_peach_shoes_rgb", "Peach's shoes", nullptr,
     "play as peach shoes heels colour color pink", 0xE6519B},
    {"cosmetic_bowser_shell", "cosmetic_bowser_shell_rgb", "Bowser's shell", nullptr,
     "play as bowser shell colour color green", 0x158C2E},
    {"cosmetic_bowser_hair", "cosmetic_bowser_hair_rgb", "Bowser's hair", nullptr,
     "play as bowser hair mane colour color red", 0xF2603A},
    {"cosmetic_bowser_skin", "cosmetic_bowser_skin_rgb", "Bowser's skin", nullptr,
     "play as bowser skin scales colour color orange", 0xF08A00},
    {"cosmetic_bowser_spikes", "cosmetic_bowser_spikes_rgb", "Bowser's horns and spikes", nullptr,
     "play as bowser horns spikes colour color yellow", 0xFFD633},
    {"cosmetic_bowser_bracelets", "cosmetic_bowser_bracelets_rgb", "Bowser's bracelets", nullptr,
     "play as bowser bracelets cuffs collar colour color grey gray", 0x808080},
    {"cosmetic_mario_outline", "cosmetic_mario_outline_rgb", "Mario's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "mario outline ink line edge border colour color brown", 0x31240F},
    {"cosmetic_luigi_outline", "cosmetic_luigi_outline_rgb", "Luigi's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "play as luigi outline ink line edge border colour color", 0x30300F},
    {"cosmetic_peach_outline", "cosmetic_peach_outline_rgb", "Peach's outline",
     "The ink line round every part of her. Auto: a darker shade of each part's colour.",
     "play as peach outline ink line edge border colour color", 0x582838},
    {"cosmetic_bowser_outline", "cosmetic_bowser_outline_rgb", "Bowser's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "play as bowser outline ink line edge border colour color", 0x501810},
    {"cosmetic_goombella_outline", "cosmetic_goombella_outline_rgb", "Goombella's outline",
     "The ink line round every part of her. Auto: a darker shade of each part's colour.",
     "partner goombella outline ink line edge border colour color", 0x402810},
    {"cosmetic_koops_outline", "cosmetic_koops_outline_rgb", "Koops's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "partner koops outline ink line edge border colour color", 0x383818},
    {"cosmetic_flurrie_outline", "cosmetic_flurrie_outline_rgb", "Flurrie's outline",
     "The ink line round every part of her. Auto: a darker shade of each part's colour.",
     "partner flurrie outline ink line edge border colour color", 0x483868},
    {"cosmetic_vivian_outline", "cosmetic_vivian_outline_rgb", "Vivian's outline",
     "The ink line round every part of her. Auto: a darker shade of each part's colour.",
     "partner vivian outline ink line edge border colour color", 0x401840},
    {"cosmetic_bobbery_outline", "cosmetic_bobbery_outline_rgb", "Bobbery's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "partner bobbery outline ink line edge border colour color", 0x281808},
    {"cosmetic_mowz_outline", "cosmetic_mowz_outline_rgb", "Ms. Mowz's outline",
     "The ink line round every part of her. Auto: a darker shade of each part's colour.",
     "partner ms mowz outline ink line edge border colour color", 0x482020},
    {"cosmetic_yoshi_outline", "cosmetic_yoshi_outline_rgb", "Yoshi's outline",
     "The ink line round every part of him. Auto: a darker shade of each part's colour.",
     "partner yoshi outline ink line edge border colour color", 0x203010},
    {"cosmetic_flurrie_jewelry", "cosmetic_flurrie_jewelry_rgb", "Flurrie's jewelry", nullptr,
     "partner flurrie jewelry jewellery necklace beads earrings bracelets colour color gold green", 0xF0D21E},
};

// whose each slot is: the Play as pick it dresses (0 Mario .. 3 Bowser), or -1
int slotPick(int s) {
  switch (s) {
  case kCap: case kOveralls: case kMarioOutline: return PORT_PLAY_AS_MARIO;
  case kLuigiCap: case kLuigiOveralls: case kLuigiOutline: return PORT_PLAY_AS_LUIGI;
  case kPeachDress: case kPeachCrown: case kPeachHair: case kPeachGloves: case kPeachEarrings: case kPeachShoes:
  case kPeachOutline:
    return PORT_PLAY_AS_PEACH;
  case kBowserShell: case kBowserHair: case kBowserSkin: case kBowserSpikes: case kBowserBracelets:
  case kBowserOutline:
    return PORT_PLAY_AS_BOWSER;
  default: return -1;
  }
}

int* sTheme;

// a theme can be worn (the Glitz Pit's once the belt is won: the career's record, or the Playbill's
// look.glitz_theme, which the belt grants)
bool themeOpen(int t) {
  if (t == kThemeWeekend) {
    return portUnlockOwned("look.community") != 0;
  }
  return t != kThemeGlitz || portGlitzCareerBeltEver() != 0 || portUnlockOwned("look.glitz_theme") != 0;
}

// the theme's colour for a slot, or -1 (none, or not one of the theme's)
int64_t themeColour(int s) {
  const int t = sTheme != nullptr ? *sTheme : 0;
  if (t <= 0 || t >= kThemeCount || !themeOpen(t)) {
    return -1;
  }
  switch (s) {
  case kHudHp: return kThemes[t].hp;
  case kHudFp: return kThemes[t].fp;
  case kHudSp: return kThemes[t].sp;
  case kHudMenu: return kThemes[t].menu;
  default: return -1;
  }
}

// Vivian's slot, until it has a value of its own (-1): the one she shared
// with Goombella, so a colour picked before keeps showing
void settle() {
  Slot& v = sSlots[kVivian];
  const Slot& p = sSlots[kPartner];
  if (v.choice != nullptr && *v.choice < 0) {
    const int c = p.choice != nullptr ? *p.choice : 0;
    *v.choice = c >= 0 && c < kColours ? c : 0; // (never a -1 or a value past the list, whatever wrote it)
  }
  if (v.rgb != nullptr && *v.rgb < 0) {
    *v.rgb = p.rgb != nullptr && *p.rgb >= 0 ? *p.rgb & 0xFFFFFF : int(v.defaultCustom);
  }
}

// a slot's choice, settled and inside the list (0, the game's own, for
// anything else: an unknown slot, a -1, a value written past the list)
int choiceOf(int s) {
  if (s < 0 || s >= kSlots || sSlots[s].choice == nullptr) {
    return 0;
  }
  settle();
  const int c = *sSlots[s].choice;
  return c >= 0 && c < kColours ? c : outlineSlot(s) && c == kAuto ? kAuto : 0;
}

// the choices a slot steps through: the palette, and an outline's Auto
int choicesOf(int s) { return outlineSlot(s) ? kColours + 1 : kColours; }

// the colour a slot asks for now, or -1: the game's own
int64_t slotColour(int s) {
  const int c = choiceOf(s);
  if (c == kAuto) {
    const int64_t a = autoOutline(s);
    return a >= 0 ? a | kInkAuto : -1;
  }
  if (c <= 0 || c >= kColours) {
    return themeColour(s);
  }
  return c == kCustom ? int64_t(*sSlots[s].rgb & 0xFFFFFF) : int64_t(kPalette[c].rgb);
}

// a part's line in one colour (the swatch, the dump's stats, the remake's fallback): relInk from the game's own
// colours of the two slots (each slot's defaultCustom is the game's colour, the outline's its ink)
int64_t autoInk(int outline, int part, int64_t now) {
  if (outline < 0 || outline >= kSlots || part < 0 || part >= kSlots || now < 0) {
    return -1;
  }
  return int64_t(rgbOf(relInk(hslOf(sSlots[outline].defaultCustom), hslOf(sSlots[part].defaultCustom),
                              hslOf(uint32_t(now & 0xFFFFFF)))));
}

int64_t autoOutline(int s) {
  // (the main parts first, as before: the one colour stays what it was; then the rest of the character's parts, so a
  // line round only Peach's shoes, recoloured alone, still follows them)
  static const struct {
    int outline;
    int parts[6];
  } kMain[] = {
      {kMarioOutline, {kCap, kOveralls, -1}},
      {kLuigiOutline, {kLuigiCap, kLuigiOveralls, -1}},
      {kPeachOutline, {kPeachDress, kPeachHair, kPeachCrown, kPeachGloves, kPeachEarrings, kPeachShoes}},
      {kBowserOutline, {kBowserSkin, kBowserShell, kBowserHair, kBowserSpikes, kBowserBracelets, -1}},
      {kGoombellaOutline, {kPartner, kGoombellaHelmet, -1}},
      {kKoopsOutline, {kKoopsShell, kKoopsHoodie, -1}},
      {kFlurrieOutline, {kFlurrieDress, kFlurrieHair, kFlurrieJewelry, -1}},
      {kVivianOutline, {kVivian, kVivianHat, kVivianHair, -1}},
      {kBobberyOutline, {kBobberyBody, kBobberyFuse, -1}},
      {kMowzOutline, {kMowzMask, kMowzCape, -1}},
  };
  for (const auto& m : kMain) {
    if (m.outline != s) {
      continue;
    }
    for (int part : m.parts) {
      if (part < 0) {
        break;
      }
      const int c = choiceOf(part);
      if (c <= 0 || c >= kColours) {
        continue; // (the game's own: the next part)
      }
      const int64_t now = slotColour(part);
      if (now >= 0) {
        return autoInk(s, part, now);
      }
    }
    return -1;
  }
  return -1;
}

// ------------------------------------------------------------------- the parts of each character

namespace {

using Set = SetRule;

constexpr Hsl kMarioRed{10.f, 0.87f, 0.50f};
constexpr Hsl kMarioBlue{233.f, 1.0f, 0.56f};
constexpr Hsl kGoombellaHair{40.f, 0.85f, 0.50f};
constexpr Hsl kVivianPurple{290.f, 0.60f, 0.35f};
constexpr Hsl kKoopsGreen{125.f, 1.0f, 0.30f};
constexpr Hsl kKoopsBlue{212.f, 0.40f, 0.70f};
constexpr Hsl kFlurriePurple{250.f, 0.58f, 0.66f};
constexpr Hsl kBobberyBrown{33.f, 0.45f, 0.24f};
constexpr Hsl kMowzRed{10.f, 1.0f, 0.40f};

// textures first..last of a file, whole
std::vector<Area> span(std::vector<Area> a, int first, int last) {
  for (int t = first; t <= last; t++) {
    a.push_back(Area{t});
  }
  return a;
}

// a part of no colour of its own: any hue, no more saturated than satMax, as
// light as lMin to lMax (its outline and highlights left)
Region greyPart(int slot, float lMin, float lMax, float satMax, Hsl ref, std::vector<Area> areas) {
  Region r{slot, 0.f, 180.f, 1.f, 0.f, lMin, ref, lMax, std::move(areas)};
  r.satMax = satMax;
  r.grey = true;
  return r;
}

// The Play as picks (docs/PLAY_AS.md), measured over the disc's textures of
// each model by their place in it (ours, c_luigi_pc and the others, keep the
// disc's textures first and add the hammer's after): Luigi's cap and shirt
// (the green of his cap, shirt and sleeves) and overalls (their blue); Peach's
// dress (its pinks, front and back, not her lips' or cheeks'), shoes (the pink
// in her leg's texture), gloves (their white, not the blue-grey outline), hair
// and crown (one gold, told apart by their textures) and earrings (the blue
// of the earring's own texture, not the brooch's gem); Bowser's shell (all of
// his green), hair (the mane's textures), skin (his orange, not his snout's
// or belly's lighter peach), horns and spikes (yellow, not the belly or the
// Star Rod he holds in one scene) and bracelets (their grey: the wrists' and
// collar's, not the claws' or the shell's rim, lighter). The disc's own model
// of each is recoloured only while that one is picked: otherwise it's an NPC.
void playAsSets(std::vector<Set>& sets) {
  const Region luigiCap{kLuigiCap, 117.f, 22.f, 8.f, 0.3f, 0.2f, Hsl{117.f, 0.49f, 0.41f}};
  const Region luigiOveralls{kLuigiOveralls, 232.f, 18.f, 8.f, 0.4f, 0.15f, Hsl{232.f, 0.89f, 0.53f}};
  for (int disc = 0; disc < 2; disc++) {
    sets.push_back(Set{disc ? "a/c_luigi-" : "a/c_luigi_pc-", -1, {luigiCap, luigiOveralls}, -1,
                       disc ? PORT_PLAY_AS_LUIGI : -1});
  }
  // (his plane's and boat's pictures, and the other picks', are taken of them as they are dressed: port/paper_sheets.h)

  const Region dress{kPeachDress, 326.f, 26.f, 8.f, 0.3f, 0.1f, Hsl{326.f, 0.9f, 0.75f}};
  const Region shoes{kPeachShoes, 330.f, 22.f, 8.f, 0.4f, 0.1f, Hsl{330.f, 0.8f, 0.7f}};
  const Region hair{kPeachHair, 47.f, 14.f, 6.f, 0.5f, 0.25f, Hsl{47.f, 0.95f, 0.58f}};
  const Region crown{kPeachCrown, 46.f, 14.f, 6.f, 0.5f, 0.3f, Hsl{48.f, 0.9f, 0.55f}};
  const Region earrings{kPeachEarrings, 205.f, 25.f, 8.f, 0.4f, 0.2f, Hsl{205.f, 0.8f, 0.4f}};
  const Region gloves = greyPart(kPeachGloves, 0.45f, 1.f, 0.3f, Hsl{210.f, 0.08f, 0.88f}, {});
  auto in = [](Region r, std::vector<Area> a) {
    r.areas = std::move(a);
    return r;
  };
  // c_peach (front)
  const std::vector<Region> front{
      in(dress, span(span(span({{0}, {32}, {33}}, 4, 14), 50, 55), 90, 101)),
      in(shoes, {{2}}),
      in(gloves, span(span({}, 15, 28), 34, 46)),
      in(hair, span(span({{61}, {62}}, 56, 59), 84, 86)),
      in(crown, {{87}}),
      in(earrings, {{60}}),
  };
  // c_peach_r (back)
  const std::vector<Region> back{
      in(dress, span({{10}, {17}, {18}, {19}}, 0, 3)),
      in(gloves, span(span({}, 4, 7), 11, 14)),
      in(hair, span({}, 20, 26)),
      in(crown, {{30}}),
      in(earrings, {{29}}),
  };
  for (int disc = 0; disc < 2; disc++) {
    const int pick = disc ? PORT_PLAY_AS_PEACH : -1;
    sets.push_back(Set{disc ? "a/c_peach-" : "a/c_peach_pc-", -1, front, -1, pick});
    sets.push_back(Set{disc ? "a/c_peach_r-" : "a/c_peach_r_pc-", -1, back, -1, pick});
  }

  // c_koopa's 41 textures (30: the Star Rod; ours adds his hammers after them, 41 on, never his)
  const std::vector<Area> notRod = span(span({}, 0, 29), 31, 40);
  // (the horns and spikes: not his belly, whose tan lines are near their yellow: texture 40's left half,
  // and the belly in his whole picture, 0)
  const std::vector<Area> horns = span(span({{40, 0.5f, 0.f, 1.f, 1.f},
                                             {0, 0.f, 0.f, 1.f, 0.7f},
                                             {0, 0.f, 0.7f, 0.37f, 1.f},
                                             {0, 0.6f, 0.7f, 1.f, 1.f}},
                                            1, 29),
                                       31, 39);
  const std::vector<Region> bowser{
      Region{kBowserShell, 135.f, 22.f, 8.f, 0.4f, 0.12f, Hsl{135.f, 0.8f, 0.3f}, 1.f, notRod},
      // (his hair's highlights are as orange as his skin: told apart by where they are, the hair's own
      // textures and the top of his whole picture, 0, not its mouth's red; the skin the rest of it)
      Region{kBowserHair, 12.f, 17.f, 5.f, 0.6f, 0.35f, Hsl{12.f, 0.9f, 0.58f}, 0.66f, // (not his paler snout and cheeks)
             span({{0, 0.f, 0.f, 1.f, 0.36f}}, 16, 24)},
      blendless(Region{kBowserSkin, 32.f, 7.f, 4.f, 0.75f, 0.28f, Hsl{32.f, 1.f, 0.48f}, 0.64f,
                       span(span({{15}, {0, 0.f, 0.36f, 1.f, 1.f}}, 1, 9), 31, 40)}),
      Region{kBowserSpikes, 50.f, 9.f, 5.f, 0.6f, 0.3f, Hsl{50.f, 1.f, 0.6f}, 0.74f, horns},
      // (by place in each texture that has them, his wrists' cuffs and his collar: not his claws and
      // spikes beside them, as grey)
      greyPart(kBowserBracelets, 0.3f, 0.64f, 0.15f, Hsl{0.f, 0.f, 0.48f},
               {{0, 0.34f, 0.4f, 0.64f, 0.78f},
                {15, 0.69f, 0.82f, 0.9f, 1.f},
                {15, 0.37f, 0.55f, 0.53f, 0.72f},
                {31, 0.48f, 0.15f, 0.91f, 0.73f},
                {32, 0.48f, 0.15f, 0.91f, 0.73f},
                {33, 0.48f, 0.15f, 0.91f, 0.73f},
                {34, 0.48f, 0.15f, 0.91f, 0.73f},
                {37, 0.42f, 0.15f, 0.86f, 0.72f},
                {38, 0.42f, 0.15f, 0.86f, 0.72f},
                {39, 0.5f, 0.03f, 0.93f, 0.66f},
                {39, 0.1f, 0.36f, 0.33f, 0.9f},
                {40, 0.f, 0.04f, 0.24f, 0.43f}}),
  };
  for (int disc = 0; disc < 2; disc++) {
    sets.push_back(Set{disc ? "a/c_koopa-" : "a/c_koopa_pc-", -1, bowser, -1, disc ? PORT_PLAY_AS_BOWSER : -1});
  }

  // their faces on the status bar and in the menus, cut from those textures
  // (port/assets/luigi/art/recipes): by colour alone
  auto all = [](std::vector<Region> rs) {
    for (Region& r : rs) {
      r.areas.clear();
    }
    return rs;
  };
  Set luigiFaces{nullptr, -1, {luigiCap, luigiOveralls}};
  luigiFaces.face = PORT_PLAY_AS_LUIGI;
  sets.push_back(luigiFaces);
  // (hers: the status bar's head, 0, a tilted one beside a heart, and the menus', 1. The crown by its place on each, as
  // it is the hair's gold there too, and the blue gems at its sides are no earrings. Her dress is on neither: its pink
  // took the heart's and the crown's ruby. The menus' medal, 2, is all one gold: the hair's)
  const std::vector<Area> crownOn{{0, 0.28f, 0.19f, 0.54f, 0.289f}, {0, 0.38f, 0.28f, 0.54f, 0.308f},
                                  {0, 0.43f, 0.3f, 0.54f, 0.328f}, {1, 0.3f, 0.f, 0.76f, 0.276f}};
  Set peachFaces{nullptr, -1, {without(hair, {}, crownOn), in(crown, crownOn),
                               without(earrings, {}, {{0, 0.f, 0.f, 1.f, 0.39f}, {1, 0.f, 0.f, 1.f, 0.3f}})}};
  peachFaces.face = PORT_PLAY_AS_PEACH;
  sets.push_back(peachFaces);
  // (his: the same three. His hair by its place, not the heart's or his tongue's red; none of the skin's orange is
  // on them, only the medal's shading, which speckled)
  std::vector<Region> his = all({bowser[0], bowser[1], bowser[3]});
  his[1] = in(bowser[1], {{0, 0.f, 0.f, 0.45f, 0.265f}, {0, 0.f, 0.265f, 0.55f, 0.47f}, {1, 0.f, 0.f, 1.f, 0.55f}});
  Set bowserFaces{nullptr, -1, his};
  bowserFaces.face = PORT_PLAY_AS_BOWSER;
  sets.push_back(bowserFaces);
}

} // namespace

std::vector<Set> makeSets() {
  // Mario: the red of his cap and shirt (not the orange of his skin, the
  // browns of his hair and shoes) and the blue of his overalls (not his
  // gloves' grey shading); field, back views, battle and scenes (b_mario and
  // e_mario use a_mario's textures)
  const Region cap{kCap, 4.f, 12.f, 5.f, 0.62f, 0.28f, kMarioRed}; // (as saturated as no shoe is)
  // (and the cap's highlights, more orange: as light as no shoe is)
  const Region capLight{kCap, 19.5f, 5.5f, 3.f, 0.6f, 0.47f, kMarioRed};
  const Region overalls{kOveralls, 228.f, 22.f, 8.f, 0.35f, 0.12f, kMarioBlue};
  const Region hair{kPartner, 40.f, 9.f, 5.f, 0.55f, 0.25f, kGoombellaHair};
  const Region vivian{kVivian, 290.f, 22.f, 8.f, 0.30f, 0.10f, kVivianPurple};
  // The partners (each measured over all of its file's textures, the parts
  // around it left as they are): Koops's green shell, and his hoodie's pale
  // blue (not his shorts' deep blue or the sweat drop's cyan)
  const Region koopsShell{kKoopsShell, 125.f, 20.f, 8.f, 0.4f, 0.08f, kKoopsGreen};
  const Region koopsHoodie{kKoopsHoodie, 212.f, 7.f, 5.f, 0.2f, 0.5f, kKoopsBlue};
  // Flurrie's hair: her lavender's hue, but deeper than her body (her face,
  // arms and cloud are lighter and greyer); its highlights more violet
  const Region flurrieHair{kFlurrieHair, 252.f, 6.f, 2.f, 0.42f, 0.45f, kFlurriePurple, 0.70f};
  const Region flurrieShine{kFlurrieHair, 255.f, 6.f, 2.f, 0.58f, 0.66f, kFlurriePurple, 0.76f};
  // Flurrie's jewelry: the gold of her necklace's beads (the parts sheet, 8) and her bracelets (her hands, 36 to
  // 43), with its dark brown rim, and her earring's green (8, its pale highlight too); no other part of her is of
  // either hue. One colour for all of it, each moved from its own (the earring keeps its darker shade).
  const Region flurrieGold{kFlurrieJewelry, 48.f, 10.f, 5.f, 0.35f, 0.12f, Hsl{50.f, 0.95f, 0.6f}, 1.f,
                           span({{8}}, 36, 43)};
  const Region flurrieGreen{kFlurrieJewelry, 148.f, 30.f, 8.f, 0.25f, 0.12f, Hsl{155.f, 0.6f, 0.42f}, 1.f, {{8}}};
  // Bobbery's body: the bomb's brown, in his face's texture and his body's
  // (4 and 32; the others' wheel and shoe soles are browns of its hue)
  const Region bobberyBody{kBobberyBody, 31.f, 7.f, 2.f, 0.3f, 0.06f, kBobberyBrown, 0.5f, whole({4, 32})};
  // Goombella's helmet: its khaki, in her face pictures (0 and 1) and the
  // head's texture (10) but not her lamp's ring (its grey is of the same hue)
  // or the Tattle book's green
  const Region goombellaHelmet{kGoombellaHelmet, 82.f, 24.f, 8.f, 0.08f, 0.3f, Hsl{70.f, 0.22f, 0.62f}, 1.f,
                               {{0}, {1}, {10, 0.f, 0.f, 1.f, 0.6f}, {10, 0.f, 0.6f, 0.55f, 1.f},
                                {10, 0.72f, 0.75f, 1.f, 1.f}}};
  // Flurrie's dress: her body's lavender, in the textures of her body (44), her whole picture (0) and her bust,
  // the two balls at the bottom left of her parts sheet (8) under the necklace (her chest is her
  // dress's colour), and her shoulders, the upper arm at her side and raised (31 and 32): cut flat where they
  // meet her body, with no line there, they showed as a lavender patch between the necklace and the arm; as
  // sleeves they end at the elbow's line. Not her face's, forearms' (33 to 35) and hands', the same lavender
  const Region flurrieDress{kFlurrieDress, 243.f, 14.f, 6.f, 0.1f, 0.45f, Hsl{243.f, 0.45f, 0.8f}, 1.f,
                            {{0}, {44}, {8, 0.f, 0.68f, 0.42f, 1.f}, {31}, {32}}};
  // Bobbery's fuse: the rope's gold, its own texture (16) and where it is
  // in his whole picture (0), not the wheel's knob under it
  const Region bobberyFuse{kBobberyFuse, 45.f, 12.f, 5.f, 0.3f, 0.2f, Hsl{44.f, 0.7f, 0.5f}, 1.f,
                           {{16}, {0, 0.6f, 0.f, 0.72f, 0.24f}, {0, 0.72f, 0.f, 0.85f, 0.14f}}};
  // Vivian's hat: its deep pink (not her cheeks', greyer) and her hair's
  // curls, lighter, in the head's textures (not her lips')
  const Region vivianHat{kVivianHat, 338.f, 14.f, 5.f, 0.72f, 0.22f, Hsl{340.f, 0.85f, 0.47f}, 0.62f};
  const Region vivianHair{kVivianHair, 5.f, 13.f, 6.f, 0.35f, 0.56f, Hsl{3.f, 0.8f, 0.78f}, 1.f,
                          whole({0, 1, 2, 8})};
  // Ms. Mowz's mask and its eye holes, and her cape: one red (not her ears'
  // pink), told apart by where they are: the mask on her face pictures' left
  // (0, 1) and at the atlas's bottom left (2), the cape's ends beside it
  const Region mowzMask{kMowzMask, 10.f, 6.f, 3.f, 0.8f, 0.24f, kMowzRed, 0.52f, [] {
                          std::vector<Area> a{{0, 0.f, 0.f, 0.6f, 1.f}, {1, 0.f, 0.f, 0.6f, 1.f},
                                              {2, 0.f, 0.5f, 0.42f, 1.f}};
                          for (int t = 21; t <= 42; t++) {
                            a.push_back(Area{t});
                          }
                          return a;
                        }()};
  const Region mowzCape{kMowzCape, 10.f, 6.f, 3.f, 0.8f, 0.24f, kMowzRed, 0.52f,
                        {{0, 0.6f, 0.f, 1.f, 1.f}, {1, 0.6f, 0.f, 1.f, 1.f}, {2, 0.42f, 0.3f, 0.7f, 1.f}}, kMowzMask};
  std::vector<Set> sets;
  // (not his mouths' and tongues' red, his shoes' red-brown shading, his sweat drops' blue or the pale
  // lavender of 53 and 90: their colours are near the cap's and the overalls', and were tinted with them)
  std::vector<int> notMario{53, 90, 111, 112}, notMarioBack{14, 51};
  for (int t = 129; t <= 150; t++) {
    notMario.push_back(t);
  }
  for (int t = 116; t <= 140; t++) {
    notMarioBack.push_back(t);
  }
  sets.push_back(Set{"a/a_mario-", -1, {without(cap, notMario), without(capLight, notMario), without(overalls, notMario)}});
  sets.push_back(Set{"a/a_mario_r-", -1,
                     {without(cap, notMarioBack), without(capLight, notMarioBack), without(overalls, notMarioBack)}});
  // His paper forms drawn from pictures of their own, not from a capture of his model: the plane's fold and flight
  // (p_hikohki, 0 to 5, each a picture of him on the sheet) and the boat's (p_hune: not its plain sheet, 0, or the
  // star paper inside, 2, whose sky blue is the overalls' hue). The other forms (tube, side, spring, spin, pipe)
  // draw a capture of his model, recoloured already. The emblems' copies (_g, _y, _v) stay, as a_mario_l's do.
  sets.push_back(Set{"a/p_hikohki-", -1, {cap, capLight, overalls}});
  sets.push_back(Set{"a/p_hune-", -1, {without(cap, {0, 2}), without(capLight, {0, 2}), without(overalls, {0, 2})}});
  // Gold's alone (no colours of the Wardrobe's on them): his emblem outfits (mario.c's L, W and both: files of their
  // own, his own atlas in the emblem's colours) and their plane's and boat's pictures, gold as his own are, as the
  // remake's gold emblem gilds him whatever else he wears
  for (const char* f : {"a/a_mario_l-", "a/a_mario_w-", "a/a_mario_wl-", "a/a_mario_lr-", "a/a_mario_wr-",
                        "a/a_mario_wlr-", "a/p_hikohki_g-", "a/p_hikohki_y-", "a/p_hikohki_v-", "a/p_hune_g-", "a/p_hune_y-",
                        "a/p_hune_v-"}) {
    sets.push_back(Set{f, -1, {}});
  }
  // (her hair, not her Tattle book's label, 2 to 7 and 9, nor her lamp's glass in her face pictures, 0 and 1,
  // and her head's atlas, 10: their gold and peach are her hair's)
  sets.push_back(Set{nullptr, -1,
                     {without(hair, {2, 3, 4, 5, 6, 7, 9},
                              {{0, 0.24f, 0.16f, 0.45f, 0.38f}, {1, 0.24f, 0.16f, 0.45f, 0.38f},
                               {10, 0.6f, 0.6f, 0.74f, 0.74f}}),
                      goombellaHelmet},
                     kGoombella});
  sets.push_back(Set{nullptr, -1, {vivian, vivianHat, vivianHair}, kVivianOwner});
  sets.push_back(Set{nullptr, -1, {koopsShell, koopsHoodie}, kKoops});
  sets.push_back(Set{nullptr, -1, {flurrieHair, flurrieShine, flurrieDress, flurrieGold, flurrieGreen}, kFlurrie});
  sets.push_back(Set{nullptr, -1, {bobberyBody, bobberyFuse}, kBobbery});
  sets.push_back(Set{nullptr, -1, {mowzMask, mowzCape}, kMowz});
  // the banners: all of their colour (the outline is grey)
  sets.push_back(Set{nullptr, 0, {{kHudHp, 355.f, 40.f, 15.f, 0.2f, 0.f, Hsl{355.f, 1.0f, 0.78f}}}});
  sets.push_back(Set{nullptr, 1, {{kHudFp, 30.f, 40.f, 15.f, 0.2f, 0.f, Hsl{32.f, 0.9f, 0.50f}}}});
  sets.push_back(Set{nullptr, 2, {{kHudSp, 205.f, 40.f, 15.f, 0.2f, 0.f, Hsl{205.f, 0.5f, 0.63f}}}});
  // the status bar's faces (their heart, at the top right, left out) and the
  // menus' pictures, as their models where the picture's colours allow
  const std::vector<Area> face{{0, 0.f, 0.42f, 1.f, 1.f}, {0, 0.f, 0.f, 0.52f, 0.42f}};
  // (a picture's parts by their texels, first and last of the rows and columns: at this size one colour runs into the
  // next part's, and hue alone took cheeks, glasses, the lamp and the hat's white stripes with them)
  struct Texels {
    int y0, y1, x0, x1;
  };
  auto at = [](int size, std::initializer_list<Texels> rows) {
    std::vector<Area> a;
    for (const Texels& t : rows) {
      a.push_back(Area{0, float(t.x0) / float(size), float(t.y0) / float(size), float(t.x1 + 1) / float(size),
                       float(t.y1 + 1) / float(size)});
    }
    return a;
  };
  auto in = [](Region r, std::vector<Area> a) {
    r.areas = std::move(a);
    return r;
  };
  // (Mario's cap, whose brim runs on under the heart)
  const std::vector<Area> capOn{{0, 0.f, 0.f, 0.47f, 0.25f}, {0, 0.f, 0.25f, 0.56f, 0.346f},
                                {0, 0.f, 0.346f, 0.58f, 0.384f}, {0, 0.f, 0.384f, 0.68f, 0.404f},
                                {0, 0.f, 0.404f, 0.72f, 1.f}};
  sets.push_back(Set{nullptr, 3, {in(cap, capOn), in(capLight, capOn)}});
  // Goombella: her hair, and the helmet's khaki, yellower here than her model's
  const Region helmetIcon{kGoombellaHelmet, 60.f, 18.f, 6.f, 0.08f, 0.15f, Hsl{62.f, 0.22f, 0.6f}};
  sets.push_back(Set{nullptr, 4,
                     {in(hair, at(48, {{10, 16, 9, 20}, {17, 17, 7, 18}, {18, 20, 6, 15}, {21, 23, 6, 13},
                                       {24, 25, 6, 12}, {26, 26, 6, 11}, {27, 29, 4, 10}, {30, 32, 4, 11},
                                       {33, 35, 2, 11}, {36, 37, 2, 10}})),
                      in(helmetIcon, at(48, {{17, 17, 19, 21}, {18, 19, 15, 20}, {23, 25, 13, 20}, {26, 26, 12, 16},
                                             {27, 29, 12, 14}, {23, 24, 30, 35}, {25, 25, 31, 35},
                                             {26, 29, 33, 36}}))}});
  // Flurrie: her hair round her glasses
  const std::vector<Area> flurrieIcon =
      at(48, {{13, 19, 3, 40}, {20, 21, 3, 21}, {20, 21, 29, 40}, {22, 26, 3, 19}, {22, 27, 34, 40}, {27, 30, 3, 9}});
  sets.push_back(Set{nullptr, 7, {in(flurrieHair, flurrieIcon), in(flurrieShine, flurrieIcon)}});
  // Vivian: the hat up to the heart's rim, the two curls, the face (her blush is her own, as on her model)
  const Region vivianHatIcon{kVivianHat, 340.f, 14.f, 6.f, 0.55f, 0.36f, Hsl{340.f, 0.85f, 0.47f}, 0.66f};
  sets.push_back(Set{nullptr, 8,
                     {in(vivian, at(52, {{27, 40, 14, 35}})),
                      blendless(in(vivianHatIcon, at(52, {{11, 13, 8, 23}, {14, 14, 7, 25}, {15, 15, 6, 26},
                                                          {16, 16, 6, 28}, {17, 17, 4, 29}, {18, 18, 4, 30},
                                                          {19, 20, 4, 33}, {21, 22, 4, 35}, {23, 34, 8, 44}}))),
                      in(vivianHair, at(52, {{22, 33, 22, 35}, {24, 30, 36, 37}, {34, 43, 4, 21}}))}});
  sets.push_back(Set{nullptr, 9, {in(mowzMask, face)}});
  // (Goombella's hair here has one khaki stretch in it, the helmet's colour)
  const Region spriteHair{kPartner, 40.f, 12.f, 4.f, 0.8f, 0.3f, Hsl{42.f, 0.9f, 0.5f}, 1.f,
                          at(40, {{1, 4, 18, 33}, {5, 7, 21, 34}, {8, 10, 23, 34}, {11, 12, 26, 34}, {13, 25, 28, 35}})};
  const Region spriteHairPale{kPartner, 60.f, 18.f, 6.f, 0.08f, 0.5f, Hsl{60.f, 0.35f, 0.6f}, 1.f,
                              at(40, {{11, 11, 27, 30}, {12, 14, 27, 30}})};
  sets.push_back(Set{nullptr, 10,
                     {spriteHair, spriteHairPale,
                      in(helmetIcon, at(40, {{7, 9, 20, 24}, {10, 10, 21, 25}, {11, 12, 21, 26}, {13, 14, 21, 26},
                                             {15, 20, 21, 29}, {12, 19, 3, 8}}))}});
  sets.push_back(Set{nullptr, 11, {in(koopsShell, {})}});
  sets.push_back(Set{nullptr, 13, {flurrieHair, flurrieShine}});
  // (the hat's pink is paler here)
  const Region vivianHatSprite{kVivianHat, 338.f, 16.f, 6.f, 0.22f, 0.3f, Hsl{338.f, 0.6f, 0.58f}, 0.76f,
                               at(40, {{1, 8, 9, 34}, {9, 12, 20, 30}, {8, 17, 2, 10}, {13, 20, 22, 33}})};
  sets.push_back(Set{nullptr, 14,
                     {vivian, blendless(vivianHatSprite),
                      in(vivianHair, at(40, {{9, 20, 8, 20}, {20, 24, 27, 34}}))}});
  // Ms. Mowz: her shoes are her cape's colour, as on her model
  sets.push_back(Set{nullptr, 15, {in(mowzMask, at(40, {{9, 20, 2, 30}})), in(mowzCape, at(40, {{27, 38, 4, 38}}))}});
  playAsSets(sets);
  // The outlines (the outline pass): whose ink each model's textures take, how bright that ink is at most
  // (measured at the silhouette of each file's textures: the ink's brightest channel, and room over it for
  // its blends), and the textures and boxes with no outline to colour: eyes and mouths, which are drawings
  // of their own on the face, and the things held or kicked up (hammers, the Tattle book, dust, sweat).
  // Each list was read off a sheet of the file's textures with the outline in blue.
  auto range = [](std::vector<int> v, int first, int last) {
    for (int t = first; t <= last; t++) {
      v.push_back(t);
    }
    return v;
  };
  // The status bar's faces, the menus' small pictures and the Play as faces keep the game's own line, every
  // one of them: they are stickers a few texels across, with a white rim and a grey shadow of their own, and
  // a line recoloured at that size read as a scribble on some (Bobbery's) and not at all on others.
  sets.push_back(Set{nullptr, -1, {}, kYoshi}); // (no colours of the Wardrobe's: his outline only)
  for (Set& s : sets) {
    const std::string file = s.file != nullptr ? s.file : "";
    const bool ours = file.find("_pc-") != std::string::npos;
    // Gold's: each pick's paper, front and back, and the plane's and boat's pictures (the remake gilds those too); not
    // the status bar's and menus' faces, small stickers with a heart and a rim of their own
    if (file == "a/a_mario-" || file == "a/a_mario_l-" || file == "a/a_mario_w-" || file == "a/a_mario_wl-") {
      s.goldPick = PORT_PLAY_AS_MARIO;
      s.noGold = range({53, 90, 111, 112}, 15, 30); // (dust, the hammers, the moon and puff, sweat)
    } else if (file == "a/a_mario_r-" || file == "a/a_mario_lr-" || file == "a/a_mario_wr-" ||
               file == "a/a_mario_wlr-") {
      s.goldPick = PORT_PLAY_AS_MARIO;
      s.noGold = range({51}, 84, 95); // (the puff, the hammers)
    } else if (file == "a/c_luigi-" || file == "a/c_luigi_pc-") {
      s.goldPick = PORT_PLAY_AS_LUIGI;
      s.goldLast = file == "a/c_luigi_pc-" ? 26 : -1;
    } else if (file.rfind("a/p_hikohki", 0) == 0 || file.rfind("a/p_hune", 0) == 0) {
      // (Mario's, and the emblems' green, yellow and violet copies; a pick's own is gold by port/paper_sheets.h)
      s.goldPick = PORT_PLAY_AS_MARIO;
    } else if (file.rfind("a/c_peach", 0) == 0) {
      s.goldPick = PORT_PLAY_AS_PEACH;
      s.goldLast = ours ? (file.rfind("a/c_peach_r", 0) == 0 ? 30 : 101) : -1;
    } else if (file.rfind("a/c_koopa", 0) == 0) {
      s.goldPick = PORT_PLAY_AS_BOWSER;
      s.noGold = {30}; // (the Star Rod)
      s.goldLast = ours ? 40 : -1;
    }
    if (file == "a/a_mario-") {
      // (not the dust he kicks up, 15 to 18, the hammers alone, 19 to 30, the moon and the puff, 53 and
      // 90, his sweat drops, 111 and 112, his eyes, 113 to 129, or his open mouths, 130 and 131; and in
      // his whole picture, 0, the eyes, which touch the cap's brim's line)
      s.ink = kMarioOutline;
      s.inkMax = 92;
      s.noInk = range(range({53, 90}, 15, 30), 111, 131);
      s.noInkAreas = {{0, 0.35f, 0.38f, 0.51f, 0.50f}};
    } else if (file == "a/a_mario_r-") {
      // (his back: the puff, 51, the eyes, 54 to 62, the hammers, 84 to 95)
      s.ink = kMarioOutline;
      s.inkMax = 92;
      s.noInk = range(range({51}, 54, 62), 84, 95);
    } else if (file == "a/c_luigi-" || file == "a/c_luigi_pc-") {
      // (not his mouth, 8, or his eyes, 9 and 10)
      s.ink = kLuigiOutline;
      s.inkMax = 80;
      s.noInk = {8, 9, 10};
      s.inkLast = ours ? 26 : -1;
    } else if (file.rfind("a/c_peach_r", 0) == 0) {
      s.ink = kPeachOutline;
      s.inkMax = 176;
      s.inkStep = 70;
      s.noInk = {18};
      s.inkLast = ours ? 30 : -1;
    } else if (file.rfind("a/c_peach", 0) == 0) {
      // (her dress's line is dark maroon at the silhouette and a lighter maroon along its folds and some
      // of its edges: both, by the wider step; not her mouths, 52 and 64 to 69, or her eyes, 70 to 83)
      s.ink = kPeachOutline;
      s.inkMax = 176;
      s.inkStep = 70;
      s.noInk = range({52}, 64, 83);
      s.inkLast = ours ? 101 : -1;
    } else if (file.rfind("a/c_koopa", 0) == 0) {
      // (not his eyes, 12 and 25 to 29, the Star Rod, 30, the inside of his mouth and his tongue in the
      // sheet of his parts, 15, or the eye in his whole picture, 0)
      s.ink = kBowserOutline;
      s.inkMax = 96;
      s.noInk = range({12}, 25, 30);
      s.noInkAreas = {{15, 0.64f, 0.f, 1.f, 0.28f}, {0, 0.19f, 0.2f, 0.27f, 0.33f}};
      // (the dark copy of his cheek in 15, drawn behind the cheek: its rim is the line round his cheek and jaw)
      s.inkAreas = {{15, 0.38f, 0.f, 0.64f, 0.19f}};
      s.inkLast = ours ? 40 : -1;
    } else if (s.owner >= 0) {
      static const struct {
        int slot, inkMax;
      } kOwnerInk[kOwners] = {{kGoombellaOutline, 120}, {kKoopsOutline, 88}, {kBobberyOutline, 72},
                              {kFlurrieOutline, 128}, {kVivianOutline, 80}, {kMowzOutline, 84},
                              {kYoshiOutline, 72}};
      s.ink = kOwnerInk[s.owner].slot;
      s.inkMax = kOwnerInk[s.owner].inkMax;
      switch (s.owner) {
      case kGoombella:
        // (not her Tattle book, 2 to 9, her brows, eyes and mouths, 11 to 41, or the faces of her two whole
        // pictures, 0 and 1)
        s.noInk = range(range({}, 2, 9), 11, 41);
        s.noInkAreas = {{0, 0.09f, 0.36f, 0.66f, 0.88f}, {1, 0.09f, 0.36f, 0.66f, 0.88f}};
        break;
      case kKoops: // (his blush, 3, mouth, 9, eyes, 10 to 17, and eyelids, 18 to 21: their line lies on his eyes)
        s.noInk = range({3}, 9, 21);
        break;
      case kBobbery:
        // (his body is nearly as dark as his line: the body keeps its colour, by its width, and only the
        // line round it changes. Not the blasts, 1 to 3 and 10 to 15, his eyes, 23 to 31, or the eyes in
        // his two whole pictures, 0 and 4, whose dark rims are slivers of his body, and the anchor badge on his
        // cap, in 0 and in his caps, 17 to 19: his emblem)
        s.noInk = range(range(range({}, 1, 3), 10, 15), 23, 31);
        s.noInkAreas = {{0, 0.24f, 0.36f, 0.36f, 0.56f}, {4, 0.3f, 0.4f, 0.72f, 0.68f}, {0, 0.33f, 0.14f, 0.45f, 0.35f},
                        {17, 0.19f, 0.21f, 0.35f, 0.54f}, {18, 0.2f, 0.19f, 0.37f, 0.52f}, {19, 0.19f, 0.29f, 0.35f, 0.55f}};
        break;
      case kFlurrie:
        // (her navy line's blue runs to 127: at 112 the lines round her eyes' openings and one of her body's
        // balls stayed navy. Not her lips, 1 to 7, eyes and eyelids, 9 to 16 and 19 to 24, or lashes, 25 to 30)
        s.noInk = range(range(range({}, 1, 7), 9, 16), 19, 30);
        // (and the rims of the two openings in her face piece, 8, that her eyes show through: they are her
        // eyes' line, not her outline)
        s.noInkAreas = {{8, 0.515f, 0.605f, 0.715f, 0.765f}};
        break;
      case kVivianOwner: // (her mouths, 34 to 45)
        s.noInk = range({}, 34, 45);
        break;
      case kMowz: // (her eyes and mouths, 21 to 42, and her sparkles, 43 to 45; her tail, 3 to 5, is a line alone)
        s.noInk = range({}, 21, 45);
        s.inkAll = {3, 4, 5};
        // (her nose is a dark dot at the tip of her snout, on the silhouette: not the line's)
        s.noInkAreas = {{0, 0.f, 0.55f, 0.12f, 0.73f}, {1, 0.f, 0.55f, 0.12f, 0.73f}, {2, 0.655f, 0.43f, 0.76f, 0.6f}};
        break;
      case kYoshi: // (his mouth, 22, and eyes, 28 to 36)
        s.noInk = range({22}, 28, 36);
        break;
      default:
        break;
      }
    }
  }
  return sets;
}

void declare() {
  static bool sDone;
  if (sDone) {
    return;
  }
  sDone = true;
  for (Slot& s : sSlots) {
    const bool unset = &s == &sSlots[kVivian]; // (settle)
    const int i = int(&s - sSlots);
    // (an outline starts on Auto: the game's own line until its character's main part is recoloured)
    s.choice = portSettingsDeclare(s.key, unset ? -1 : outlineSlot(i) ? kAuto : 0, unset ? -1 : 0, choicesOf(i) - 1);
    s.rgb = portSettingsDeclare(s.rgbKey, unset ? -1 : int(s.defaultCustom), unset ? -1 : 0, 0xFFFFFF);
  }
  sTheme = portSettingsDeclare("hud_theme", 0, 0, kThemeCount - 1);
}

// (also where no page asks for them: the choices are kept, and the Wardrobe can change them)
static const bool sDeclared = (declare(), true);

} // namespace cosmetics

using namespace cosmetics;

namespace {

int paletteIndex(const char* name) {
  for (int i = 0; i < kColours; i++) {
    if (std::strcmp(kPalette[i].name, name) == 0) {
      return i;
    }
  }
  return 0;
}

// the looks of the brothers and the others, in one press (the partner and the
// banners as they are); the first, the game's own (the Start menu's Wardrobe)
struct Preset {
  const char* label;
  const char* cap;
  const char* overalls;
  // a colour of its own for the overalls, none of the palette's (0: none): worn as the slot's Custom one
  // (a new palette colour would move Custom's saved number)
  uint32_t overallsRgb = 0;
};
constexpr Preset kPresets[] = {{"Original", "Original", "Original"},
                               {"Luigi", "Luigi green", "Navy"},
                               {"Wario", "Wario yellow", "Waluigi purple"},
                               {"Waluigi", "Waluigi purple", "Black"},
                               {"Fire Mario", "White", "Red"},
                               {"Ice Mario", "Sky blue", "Red"}};
// (Gold, the Gold Medal's, is a look of its own over these: the Wardrobe's Gold row, port/include/port/gold_look.h)
constexpr int kPresetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));

} // namespace

// the GameCube part a slot recolours, as its region (the remake's generic tint, remake_tint.cpp): the first region
// of the slot in a model's set (not the status bar's or the menus' pictures)
extern "C" int portCosmeticsSlotPart(int slot, float* v) {
  static const std::vector<SetRule> sets = makeSets();
  if (v == nullptr) {
    return 0;
  }
  for (int pass = 0; pass < 2; pass++) {
    for (const SetRule& set : sets) {
      if (pass == 0 && (set.hudPart >= 0 || set.face >= 0)) {
        continue;
      }
      for (const Region& r : set.regions) {
        if (r.slot != slot) {
          continue;
        }
        const float out[PORT_COSMETIC_PART_N] = {r.hue,    r.half,   r.soft,    r.satMin, r.lMin,           r.lMax,
                                                 r.ref.h,  r.ref.s,  r.ref.l,   r.satMax, r.grey ? 1.f : 0.f};
        std::memcpy(v, out, sizeof(out));
        return 1;
      }
    }
  }
  return 0;
}

// --- The Start menu's Wardrobe (port/include/port/cosmetics.h)

extern "C" int portCosmeticsSlotCount(void) { return kSlots; }
extern "C" int portCosmeticsSlotPick(int s) { return slotPick(s); }
extern "C" const char* portCosmeticsSlotLabel(int s) { return s >= 0 && s < kSlots ? sSlots[s].label : ""; }
extern "C" const char* portCosmeticsSlotNote(int s) { return s >= 0 && s < kSlots ? sSlots[s].note : nullptr; }
extern "C" int portCosmeticsChoice(int s) { return choiceOf(s); }

extern "C" void portCosmeticsStep(int s, int dir) {
  if (s < 0 || s >= kSlots || sSlots[s].choice == nullptr) {
    return;
  }
  // (an outline's Auto comes first: Auto, Original, the named ones, Custom, round again)
  const int n = choicesOf(s), c = choiceOf(s);
  const int at = outlineSlot(s) ? (c == kAuto ? 0 : c + 1) : c;
  const int next = ((at + dir) % n + n) % n;
  *sSlots[s].choice = outlineSlot(s) ? (next == 0 ? kAuto : next - 1) : next;
  portSettingsSave();
}

extern "C" const char* portCosmeticsColourName(int c) {
  return c == kAuto ? "Auto" : c == kCustom ? "Custom" : c >= 0 && c < kColours ? kPalette[c].name : "?";
}

extern "C" unsigned portCosmeticsSlotRgb(int s) {
  if (s < 0 || s >= kSlots) {
    return 0;
  }
  const int64_t c = slotColour(s);
  // (an outline on Auto: its one colour, the main part's shade)
  return c >= 0 ? unsigned(c & 0xFFFFFF) : sSlots[s].defaultCustom; // (the custom colour starts as the game's own)
}

extern "C" int portCosmeticsAutoInk(int outline, int part, int rgb) {
  return outline >= kMarioOutline && outline <= kYoshiOutline && rgb >= 0
             ? int(autoInk(outline, part, int64_t(rgb & 0xFFFFFF)))
             : -1;
}

extern "C" int portCosmeticsAutoInkAt(int ink, int ref, int rgb) {
  if (ink < 0 || ref < 0 || rgb < 0) {
    return -1;
  }
  return int(rgbOf(relInk(hslOf(uint32_t(ink & 0xFFFFFF)), hslOf(uint32_t(ref & 0xFFFFFF)),
                          hslOf(uint32_t(rgb & 0xFFFFFF)))));
}

extern "C" void portCosmeticsSetRgb(int s, unsigned rgb) {
  if (s < 0 || s >= kSlots || sSlots[s].choice == nullptr || sSlots[s].rgb == nullptr) {
    return;
  }
  *sSlots[s].rgb = int(rgb & 0xFFFFFF);
  *sSlots[s].choice = kCustom;
  portSettingsSave();
}

// The Wardrobe's looks are the Play as pick's: Mario's above, or Luigi's (his
// own, then as his brother, the rivals, Fire Luigi and Mr. L); Peach and
// Bowser have none (their parts are their own rows). Mr. L (Super Paper
// Mario's) is a colour scheme on Luigi's own model, as the others are: the
// black of his cap and shirt (the cap's L, its own texture of the cap's green,
// goes dark with it, on the white of the cap's circle) and dark teal overalls,
// a colour of its own (worn as the overalls' Custom one). His mask and
// neckerchief are left out: Luigi's eyes are cards of their own with nothing
// round them to colour, and no part of him is a neckerchief.
constexpr uint32_t kMrLTeal = 0x1C5A50;
constexpr Preset kLuigiPresets[] = {{"Original", "Original", "Original"},
                                    {"Mario", "Red", "Blue"},
                                    {"Wario", "Wario yellow", "Waluigi purple"},
                                    {"Waluigi", "Waluigi purple", "Black"},
                                    {"Fire Luigi", "White", "Luigi green"},
                                    {"Ice Luigi", "Sky blue", "Luigi green"},
                                    {"Mr. L", "Black", "Custom (the colour picker)", kMrLTeal}};
// the same without Mr. L, while his Lab is off (port/include/port/labs.h)
constexpr Preset kLuigiPresetsNoMrL[] = {{"Original", "Original", "Original"},
                                         {"Mario", "Red", "Blue"},
                                         {"Wario", "Wario yellow", "Waluigi purple"},
                                         {"Waluigi", "Waluigi purple", "Black"},
                                         {"Fire Luigi", "White", "Luigi green"},
                                         {"Ice Luigi", "Sky blue", "Luigi green"}};
struct Looks {
  const Preset* presets;
  int count;
  int cap, overalls;
};

static Looks looksOf(int who) {
  switch (who) {
  case PORT_PLAY_AS_MARIO: return Looks{kPresets, kPresetCount, kCap, kOveralls};
  case PORT_PLAY_AS_LUIGI:
    if (!portLabOn("mr_l")) {
      return Looks{kLuigiPresetsNoMrL, int(sizeof(kLuigiPresetsNoMrL) / sizeof(kLuigiPresetsNoMrL[0])), kLuigiCap,
                   kLuigiOveralls};
    }
    return Looks{kLuigiPresets, int(sizeof(kLuigiPresets) / sizeof(kLuigiPresets[0])), kLuigiCap, kLuigiOveralls};
  default: return Looks{nullptr, 0, kCap, kOveralls};
  }
}

// whether the overalls wear the preset's colour (a palette one, or its own as the slot's Custom)
static bool overallsWorn(const Looks& l, const Preset& p) {
  if (p.overallsRgb != 0) {
    return portCosmeticsChoice(l.overalls) == kCustom && sSlots[l.overalls].rgb != nullptr &&
           uint32_t(*sSlots[l.overalls].rgb & 0xFFFFFF) == p.overallsRgb;
  }
  return portCosmeticsChoice(l.overalls) == paletteIndex(p.overalls);
}

extern "C" int portCosmeticsLookCountOf(int who) { return looksOf(who).count; }
extern "C" const char* portCosmeticsLookNameOf(int who, int i) {
  const Looks l = looksOf(who);
  return i >= 0 && i < l.count ? l.presets[i].label : "?";
}

extern "C" int portCosmeticsLookOf(int who) {
  const Looks l = looksOf(who);
  for (int i = 0; i < l.count; i++) {
    if (portCosmeticsChoice(l.cap) == paletteIndex(l.presets[i].cap) && overallsWorn(l, l.presets[i])) {
      return i;
    }
  }
  return -1;
}

extern "C" void portCosmeticsSetLookOf(int who, int i) {
  const Looks l = looksOf(who);
  if (i < 0 || i >= l.count || sSlots[l.cap].choice == nullptr || sSlots[l.overalls].choice == nullptr) {
    return;
  }
  *sSlots[l.cap].choice = paletteIndex(l.presets[i].cap);
  if (l.presets[i].overallsRgb != 0 && sSlots[l.overalls].rgb != nullptr) {
    *sSlots[l.overalls].rgb = int(l.presets[i].overallsRgb);
    *sSlots[l.overalls].choice = kCustom;
  } else {
    *sSlots[l.overalls].choice = paletteIndex(l.presets[i].overalls);
  }
  // (the tests' record: whose slots the look wrote)
  std::printf("[cosmetics] look %s: %s %s, %s %s\n", l.presets[i].label, sSlots[l.cap].label,
              kPalette[choiceOf(l.cap)].name, sSlots[l.overalls].label, kPalette[choiceOf(l.overalls)].name);
  std::fflush(stdout);
  portSettingsSave();
}

extern "C" int portCosmeticsLookCount(void) { return portCosmeticsLookCountOf(portPlayAs()); }
extern "C" const char* portCosmeticsLookName(int i) { return portCosmeticsLookNameOf(portPlayAs(), i); }
extern "C" int portCosmeticsLook(void) { return portCosmeticsLookOf(portPlayAs()); }
extern "C" void portCosmeticsSetLook(int i) { portCosmeticsSetLookOf(portPlayAs(), i); }

// The Wardrobe's saved looks (port/include/port/wardrobe_looks.h): a slot's choice and its own colour
// as kept, and both put back at once (saved once, by the caller)
extern "C" int portCosmeticsSlotOwnRgb(int s) {
  settle();
  return s >= 0 && s < kSlots && sSlots[s].rgb != nullptr ? *sSlots[s].rgb : -1;
}

extern "C" void portCosmeticsSetSlot(int s, int choice, int rgb) {
  if (s < 0 || s >= kSlots || sSlots[s].choice == nullptr || choice < 0 || choice >= choicesOf(s)) {
    return;
  }
  settle();
  *sSlots[s].choice = choice;
  if (rgb >= 0 && sSlots[s].rgb != nullptr) {
    *sSlots[s].rgb = rgb & 0xFFFFFF;
  }
}

extern "C" void portCosmeticsSetTheme(int t) {
  if (sTheme != nullptr && t >= 0 && t < kThemeCount) {
    *sTheme = t;
  }
}

extern "C" int portCosmeticsThemeCount(void) { return kThemeCount; }
extern "C" const char* portCosmeticsThemeName(int t) { return t >= 0 && t < kThemeCount ? kThemes[t].name : "?"; }
extern "C" int portCosmeticsTheme(void) {
  return sTheme != nullptr && *sTheme >= 0 && *sTheme < kThemeCount ? *sTheme : 0;
}

extern "C" void portCosmeticsStepTheme(int dir) {
  if (sTheme == nullptr) {
    return;
  }
  int t = portCosmeticsTheme();
  do {
    t = ((t + dir) % kThemeCount + kThemeCount) % kThemeCount;
  } while (!themeOpen(t) && t != 0);
  *sTheme = t;
  portSettingsSave();
}

extern "C" int portCosmeticsSlotThemed(int s) {
  return s >= 0 && s < kSlots && sSlots[s].choice != nullptr && choiceOf(s) == 0 && themeColour(s) >= 0;
}

// The Start menu's page colours (win_root.c's winBgGX): the menus' colour as
// the game's three shades of a page, deep, middle and light; the light ones
// light whatever the colour, for the black text on them
extern "C" int portCosmeticsMenuShades(unsigned* rgb) {
  const int64_t c = slotColour(kHudMenu);
  if (c < 0) {
    return 0;
  }
  const Hsl base = toHsl(float((c >> 16) & 255) / 255.f, float((c >> 8) & 255) / 255.f, float(c & 255) / 255.f);
  const Hsl shades[3] = {
      {base.h, std::min(base.s, 0.7f), std::clamp(base.l, 0.3f, 0.55f)},
      {base.h, std::min(base.s, 0.7f) * 0.8f, 0.73f},
      {base.h, std::min(base.s, 0.7f) * 0.6f, 0.87f},
  };
  for (int i = 0; i < 3; i++) {
    float o[3];
    toRgb(shades[i], o);
    rgb[i] = unsigned(std::lround(o[0] * 255.f)) << 16 | unsigned(std::lround(o[1] * 255.f)) << 8 |
             unsigned(std::lround(o[2] * 255.f));
  }
  return 1;
}

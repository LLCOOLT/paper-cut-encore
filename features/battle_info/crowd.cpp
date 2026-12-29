// What each kind in the audience does, to read during a battle.
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "hud/hud.h"
#include "names.h"
#include "page_keys.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/kit_window.h"
#include "paper_cut/pointer_place.h"
#include "port/discover.h"
#include "port/replay.h"
#include "port/speech.h"
#include "port/statesync.h"
#include "port/ui_kit.h"
#include "port/versus.h"
#include "reader.h"
#include "shared/shared.h"
#include "wld/btl/command.h"
#include "wld/btl/audience.h"
#include "wld/btl/audience/constants.h"
#include "wld/btl/battle.h"

using namespace wld::btl;

namespace battle_info {
namespace {

// What each does here: its acts are asked for by AudienceWork (perAct, requestTurnEvents), and what it throws and how much
// Star Power it brings stands in the battle's audience table (a Toad 7, a Koopa, Boo or Puni 5, a Dull Bones or X-Naut 2).
const struct {
    s32 kind;
    const char* label;
} s_Kinds[] = {
    {audience::AUDIENCE_KIND_KINOPIO, "BATTLE_INFO_CROWD_TOAD"},
    {audience::AUDIENCE_KIND_KINOPIO_M, "BATTLE_INFO_CROWD_TOAD"},
    {audience::AUDIENCE_KIND_KINOPIO_L, "BATTLE_INFO_CROWD_TOAD"},
    {audience::AUDIENCE_KIND_DAISAN, "BATTLE_INFO_CROWD_X_NAUT"},
    {audience::AUDIENCE_KIND_TERESA, "BATTLE_INFO_CROWD_BOO"},
    {audience::AUDIENCE_KIND_HAMMER_BROS, "BATTLE_INFO_CROWD_HAMMER_BRO"},
    {audience::AUDIENCE_KIND_HONENOKO, "BATTLE_INFO_CROWD_DULL_BONES"},
    {audience::AUDIENCE_KIND_HEIHO, "BATTLE_INFO_CROWD_SHY_GUY"},
    {audience::AUDIENCE_KIND_PANSY, "BATTLE_INFO_CROWD_DAYZEE"},
    {audience::AUDIENCE_KIND_PUNI, "BATTLE_INFO_CROWD_PUNI"},
    {audience::AUDIENCE_KIND_NOKONOKO, "BATTLE_INFO_CROWD_KOOPA"},
    {audience::AUDIENCE_KIND_HEAVY_BOMB, "BATTLE_INFO_CROWD_BULKY_BOB_OMB"},
    {audience::AUDIENCE_KIND_KURIBOO, "BATTLE_INFO_CROWD_GOOMBA"},
    {audience::AUDIENCE_KIND_PAKKUN, "BATTLE_INFO_CROWD_PIRANHA"},
    {audience::AUDIENCE_KIND_LUIGI, "BATTLE_INFO_CROWD_LUIGI"},
};

struct Entry {
    std::string head, text;
};

/** Each kind that sits there now. */
std::vector<Entry> GetEntries() {
    std::vector<Entry> entries;
    std::map<std::string, s32> counts;
    std::vector<std::string> order;
    for (s32 i = 0; i < AUDIENCE_MAX && g_BattleWork->m_Audience != nullptr; i++) {
        const AudienceMember& member = g_BattleWork->m_Audience->m_Members[i];
        if ((member.m_Flags & AUDIENCE_FLAG_SEATED_MASK) != audience::BATTLE_AUDIENCE_FLAG_ENABLE) {
            continue;
        }
        for (const auto& entry : s_Kinds) {
            if (entry.kind == member.m_Kind && counts[entry.label]++ == 0) {
                order.push_back(entry.label);
            }
        }
    }
    for (const std::string& label : order) {
        const std::u16string head = pce::hud::GetText("BATTLE_INFO_CROWD_COUNT", {pce::hud::GetText(label.c_str()), pce::hud::ToText(counts[label])});
        entries.push_back({pce::shared::ToUtf8(head), pce::shared::ToUtf8(pce::hud::GetText((label + "_DOES").c_str()))});
    }
    return entries;
}

// The window, in the kit's units (y up from the middle of the picture), of the size of the battle log's.
const float WIDTH = 556.0f, HEIGHT = 380.0f, TOP = 194.0f, LEFT = -WIDTH * 0.5f;
const float FIRST = TOP - 22.0f, FOOT = TOP - HEIGHT + 50.0f;  // where the entries begin, and where they have to end
const float HEAD_SCALE = 0.7f, TEXT_SCALE = 0.6f, LINE = 24.0f, GAP = 10.0f, KEY_WIDTH = 120.0f, KEY_HEIGHT = 26.0f;
const float TEXT_WIDTH = WIDTH - 60.0f;

struct {
    bool isUp = false;
    size_t first = 0;  // the entry at the top
    std::vector<Entry> entries;
    PortUiOpen ui;
} s_Page;

float GetHeight(const Entry& entry) {
    return LINE * HEAD_SCALE + LINE * TEXT_SCALE * static_cast<float>(portUiTextLines(TEXT_SCALE, TEXT_WIDTH, entry.text.c_str())) + GAP;
}

/** The first entry of the last page. */
size_t GetLast() {
    float room = FIRST - FOOT;
    size_t first = s_Page.entries.size();
    while (first > 0 && (room -= GetHeight(s_Page.entries[first - 1])) >= -GAP) {
        first--;
    }
    return std::min(first, s_Page.entries.empty() ? 0 : s_Page.entries.size() - 1);
}

void Play();
PageKeys s_Keys([] { return s_Page.isUp; }, Play);

void Play() {
    if (s_Keys.isPressed(pce::input::Button_B) || s_Keys.isPressed(pce::input::Button_A) || !IsChoosing()) {
        s_Page.isUp = false;
        portUiSfx(PORT_UI_SFX_CLOSE);
    } else if (s_Keys.isPressed(DIRECTION_DOWN, true) && s_Page.first < GetLast()) {
        s_Page.first++;
        portUiSfx(PORT_UI_SFX_MOVE);
    } else if (s_Keys.isPressed(DIRECTION_UP, true) && s_Page.first > 0) {
        s_Page.first--;
        portUiSfx(PORT_UI_SFX_MOVE);
    }
}

/** For "Read text aloud": the kinds that show as the page opens, then the one that comes to the top. */
void Read(size_t end) {
    static size_t s_First = 0;
    static bool s_IsRead = false;
    if (!s_Page.isUp || s_Page.entries.empty() || (s_IsRead && s_First == s_Page.first)) {
        s_IsRead = s_IsRead && s_Page.isUp;
        return;
    }
    std::string text;
    for (size_t i = s_Page.first; i < (s_IsRead ? s_Page.first + 1 : end); i++) {
        text += s_Page.entries[i].head + ". " + s_Page.entries[i].text + " ";
    }
    s_IsRead = true;
    s_First = s_Page.first;
    portSpeechMenuAgain();
    portSpeechMenu(text.c_str());
}

void Open() {
    portDiscoverUsed("audience_notes");
    s_Page.isUp = true;
    s_Page.first = 0;
    s_Page.entries = GetEntries();
    s_Keys.open();
    portUiOpenStart(&s_Page.ui, 1);
}

void Draw() {
    const float alpha = portUiDialogFade(&s_Page.ui, s_Page.isUp, LEFT, TOP, WIDTH, HEIGHT, 0x60);
    if (alpha <= 0.0f) {
        return;
    }
    const auto fade = [alpha](unsigned rgba) { return portUiFade(rgba, alpha); };
    portUiTitleTab(0.0f, TOP + 14.0f, 240.0f, pce::shared::ToUtf8(pce::hud::GetText("BATTLE_INFO_CROWD_HEAD")).c_str(),
                   static_cast<unsigned char>(255.0f * alpha));
    float y = FIRST;
    if (s_Page.entries.empty()) {
        portUiText(0.0f, 20.0f, 0.75f, fade(PORT_UI_DIM), PORT_UI_CENTRE, WIDTH - 40.0f, pce::shared::ToUtf8(pce::hud::GetText("BATTLE_INFO_CROWD_EMPTY")).c_str());
    }
    size_t at = s_Page.first;
    for (; at < s_Page.entries.size() && y - GetHeight(s_Page.entries[at]) + GAP >= FOOT; at++) {
        const Entry& entry = s_Page.entries[at];
        portUiText(LEFT + 24.0f, y, HEAD_SCALE, fade(PORT_UI_BLUE), PORT_UI_LEFT, TEXT_WIDTH, entry.head.c_str());
        portUiText(LEFT + 36.0f, y - LINE * HEAD_SCALE, TEXT_SCALE, fade(PORT_UI_INK), PORT_UI_LEFT, TEXT_WIDTH, entry.text.c_str());
        y -= GetHeight(entry);
    }
    Read(at);
    const size_t count = s_Page.entries.size();
    if (s_Page.first > 0 || at < count) {  // (a bar at the side: how much there is, and where this is)
        const float track = FIRST - FOOT, size = track * static_cast<float>(at - s_Page.first) / static_cast<float>(count);
        portUiFlat(LEFT + WIDTH - 18.0f, FIRST - track * static_cast<float>(s_Page.first) / static_cast<float>(count), 6.0f, size, fade(PORT_UI_DIM), 3.0f);
    }
    portUiKey(-KEY_WIDTH * 0.5f, FOOT - 12.0f, KEY_WIDTH, KEY_HEIGHT, 0, static_cast<unsigned char>(255.0f * alpha));
    portUiText(0.0f, FOOT - 16.0f, 0.65f, fade(PORT_UI_INK), PORT_UI_CENTRE, KEY_WIDTH - 12.0f, portUiGameText("{B} Back"));
}

pce::paper_cut::KitWindow s_Window([] { return s_Page.isUp || s_Page.ui.live || s_Page.ui.closing; }, Draw);

const pce::paper_cut::Setting s_IsOn("audience_notes");
// (not where the crowd isn't this player's alone)
bool IsOffered() { return s_IsOn.IsOn() && portVersusOn() == 0 && portStateSyncOn() == 0 && portReplayActive() == 0; }

// The card of the one who is pointed at, while the player chooses (Paper Cut's crowd_notes_pc.c).
const int TAPPED_FRAMES = 90;  // so long a card stays that a click or a tap has opened

struct {
    int member = -1;
    int moves = 0, clicks = 0;  // of the pointer, as last seen
    bool isPointing = false;    // since the battle began
    int left = 0;               // frames of a tapped one
    std::string said;
    float x = 0.0f, y = 0.0f;   // over the member's head
    Entry entry;
} s_Card;

/** Whether the point of the hud's layer is on the seat's picture, which is 40 wide and high at its normal size. */
bool IsAt(const AudienceMember& member, float x, float y, pce::hud::Point* top) {
    const math::Vec3 foot = member.m_DispPosition;
    pce::hud::Point low, high, side;
    if (!pce::hud::ProjectBattle(foot, &low) || !pce::hud::ProjectBattle(foot + math::Vec3(0.0f, 40.0f * std::max(member.m_Scale.get_y(), 0.1f), 0.0f), &high) ||
        !pce::hud::ProjectBattle(foot + math::Vec3(20.0f * std::max(member.m_Scale.get_x(), 0.1f), 0.0f, 0.0f), &side)) {
        return false;
    }
    const float half = std::max(fabsf(side.x - low.x), 22.0f);
    *top = high;
    return fabsf(x - low.x) <= half && y <= std::max(low.y, high.y) && y >= std::min(low.y, high.y);
}

int FindAt(float x, float y) {
    int found = -1;
    float nearest = 0.0f;
    for (int i = 0; i < AUDIENCE_MAX && g_BattleWork->m_Audience != nullptr; i++) {
        const AudienceMember& member = g_BattleWork->m_Audience->m_Members[i];
        pce::hud::Point top;
        if ((member.m_Flags & AUDIENCE_FLAG_SEATED_MASK) == audience::BATTLE_AUDIENCE_FLAG_ENABLE && IsAt(member, x, y, &top) &&
            (found < 0 || member.m_Position.get_z() > nearest)) {  // (the one in front)
            nearest = member.m_Position.get_z();
            found = i;
        }
    }
    return found;
}

bool StepCard() {
    const pce::paper_cut::PointerPlace place = pce::paper_cut::GetPointerPlace();
    const bool isNew = place.moves != s_Card.moves, isClick = place.clicks != s_Card.clicks;
    s_Card.moves = place.moves;
    s_Card.clicks = place.clicks;
    if (!IsOffered() || s_Page.isUp || g_BattleWork == nullptr || !pce::hud::IsInBattle() || !IsChoosing()) {
        s_Card.member = -1;
        s_Card.left = 0;
        s_Card.isPointing = false;
        return false;
    }
    s_Card.isPointing = s_Card.isPointing || isNew;
    if (!s_Card.isPointing) {
        return false;
    }
    int member = FindAt(place.x * pce::hud::WIDTH, place.y * pce::hud::HEIGHT);
    if (isClick) {
        s_Card.left = member >= 0 ? TAPPED_FRAMES : 0;
    } else if (s_Card.left > 0) {
        s_Card.left--;
        member = member < 0 ? s_Card.member : member;
    }
    s_Card.member = member;
    if (member < 0) {
        s_Card.said.clear();
        return false;
    }
    const AudienceMember& seat = g_BattleWork->m_Audience->m_Members[member];
    const char* label = nullptr;
    for (const auto& kind : s_Kinds) {
        label = kind.kind == seat.m_Kind ? kind.label : label;
    }
    pce::hud::Point top;
    if (label == nullptr || !pce::hud::ProjectBattle(seat.m_DispPosition + math::Vec3(0.0f, 40.0f * std::max(seat.m_Scale.get_y(), 0.1f), 0.0f), &top)) {
        return false;
    }
    s_Card.x = (top.x - pce::hud::WIDTH * 0.5f) * 480.0f / pce::hud::HEIGHT;
    s_Card.y = 240.0f - top.y * 480.0f / pce::hud::HEIGHT;
    if (s_Card.said != label) {
        s_Card.said = label;
        const std::string name = pce::shared::ToUtf8(pce::hud::GetText(label));
        for (const Entry& entry : GetEntries()) {
            if (entry.head.find(name) != std::string::npos) {
                s_Card.entry = entry;
            }
        }
        fprintf(stderr, "[crowd notes] card: %s\n", s_Card.entry.head.c_str());
        portDiscoverUsed("audience_notes");
        portSpeechMenu((s_Card.entry.head + ". " + s_Card.entry.text).c_str());
    }
    return true;
}

void DrawCard() {
    const float scale = 0.62f * portUiReadScale(), width = 300.0f, edge = portUiSafeHalfWidth() - 8.0f;
    const float height = LINE * scale * static_cast<float>(portUiTextLines(scale, width - 24.0f, s_Card.entry.text.c_str()) + 1) + 22.0f;
    const float x = std::clamp(s_Card.x - width * 0.5f, -edge, edge - width), y = std::min(s_Card.y + height + 12.0f, portUiSafeTop() - 8.0f);
    portUiWindowKind(PORT_UI_WIN_BATTLE, x, y, width, height, PORT_UI_WHITE, 1.0f);
    portUiText(x + 12.0f, y - 10.0f, scale, PORT_UI_BLUE, PORT_UI_LEFT | PORT_UI_SQUEEZE, width - 24.0f, s_Card.entry.head.c_str());
    portUiText(x + 12.0f, y - 10.0f - LINE * scale, scale, PORT_UI_INK, PORT_UI_LEFT, width - 24.0f, s_Card.entry.text.c_str());
}

pce::paper_cut::KitWindow s_CardWindow(StepCard, DrawCard);
PageEntry s_Entry({IsOffered, 2, "BATTLE_INFO_CROWD_HEAD", [] { return "BATTLE_INFO_CROWD_HELP"; },
                   [] { return "ICON_ID_C_KURI_H"; }, Open});

}  // namespace
}  // namespace battle_info

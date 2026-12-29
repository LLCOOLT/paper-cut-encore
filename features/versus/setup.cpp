// The page on which both sides of a versus fight are set up, and the rules that both play by (after Paper Cut's page,
// port/src/aurora/versus_setup_aurora.c, with its rows and words), in the game's own list. Each row has Mario's value first and
// Luigi's second. The first controller changes one of the sides, which the first row says; a second controller has a cursor of its
// own on Luigi's side, the game's tick, so that both players can set up at once.

#include "setup.h"

#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop/coop.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/item_icon.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/text_tags.h"
#include "port/pause_forms.h"
#include "port/tr.h"
#include "port/versus.h"
#include "port/versus_rules.h"
#include "randomizer/places.h"
#include "shared/shared.h"
#include "sides.h"
#include "ui/hud/monosiri.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace {

using pce::game_ui::ListPage;
using pce::game_ui::ListRow;
using pce::versus::SIDE_LUIGI;
using pce::versus::SIDE_MARIO;

const int SECOND_PLAYER = 1;
const int LEVEL_MOST = 30, GEARS = 3, RANKS = 3, PARTNER_COUNT = 8;  // (with "none")
const int ITEM_NUMBERS = 512;                                       // more than Paper Cut has
const int TIMERS[] = {0, 15, 30, 60};
const char* const GEAR_NAMES[GEARS] = {"Normal", "Super", "Ultra"};
const char* const PLAYERS[] = {"A player", "CPU: easy", "CPU: normal", "CPU: hard"};
const int PLAYER_KINDS = 4;

// What the last row starts: one fight, the ladder, or Paper Cut's formats by their numbers.
const int PICK_LADDER = 1, PICK_COUNT = 6;

enum SideRow {
    ROW_LEVEL,
    ROW_HP,
    ROW_FP,
    ROW_BP,
    ROW_GEAR,
    ROW_PARTNER1,
    ROW_PARTNER2,
    ROW_PARTNER3,
    ROW_RANK,
    ROW_BADGES,
    ROW_ITEMS,
    SIDE_ROW_COUNT
};
const int FIRST_SIDE_ROW = 1;  // on the page: the first row says whose values the first controller changes

const char* const ROW_NAMES[SIDE_ROW_COUNT] = {"Level",   "HP",      "FP",           "BP",     "Boots, hammer", "Partner",
                                              "Partner", "Partner", "Partner rank", "Badges", "Items"};
const char* const ROW_NOTES[SIDE_ROW_COUNT] = {
    "The side's level: each level-up above 1 goes to HP, FP or BP.",
    "Left and right put a level-up into HP (5 each) or take one back.",
    "Left and right put a level-up into FP (5 each) or take one back.",
    "Left and right put a level-up into BP (3 each) or take one back.",
    "The boots and hammer: the jump and hammer moves they give.",
    "The partner who comes out first; the others swap in from the Tactics menu.",
    "A partner to swap to. Each partner fights on one side only.",
    "A partner to swap to. Each partner fights on one side only.",
    "The partners' rank: their HP and their moves.",
    "{A} opens the badges: as many as the BP allow.",
    "{A} opens the items: up to six. None at all is fine.",
};

int s_Side = SIDE_MARIO;      // the first controller's
int s_SecondRow = ROW_LEVEL;  // the second one's, on Luigi's side
int s_Pick = 0;
size_t s_Depth = 0;           // of the page among the lists; 0: it isn't open
bool s_IsSecondsList = false;  // the list of badges or items on top was opened by the second controller
const char* s_Message = nullptr;  // why the last press changed nothing

std::u16string Tr(const char* english) { return pce::paper_cut::ToGameText(portTrGame(english)); }
/** A text of ours, with its buttons as the game's pictures. */
std::u16string ToTags(const std::u16string& text) { return pce::paper_cut::ToGameText(pce::shared::ToUtf8(text).c_str()); }
std::u16string Number(int number) { return pce::hud::ToText(number); }

PortVersusSetup& GetSetup() { return *portVersusSetup(); }

bool HasSecond() { return pce::coop::IsPlaying(SECOND_PLAYER) && GetSetup().side[SIDE_LUIGI].controller == PORT_VERSUS_LOCAL; }

int GetSpare(const PortVersusSide& side) { return side.level - 1 - side.hpUps - side.fpUps - side.bpUps; }

std::u16string GetPartnerName(int partner) {
    static const char* const LABELS[PARTNER_COUNT] = {"",           "name_party0", "name_party1", "name_party2",
                                                      "name_party3_naming", "name_party4", "name_party5", "name_party6"};
    return partner > 0 && partner < PARTNER_COUNT ? pce::hud::GetGameText(LABELS[partner]) : u"-";
}

// ---- Changes ----

bool IsTaken(int side, int slot, int partner) {
    const PortVersusSetup& setup = GetSetup();
    for (int k = 0; k < PORT_VERSUS_PARTNERS; k++) {
        if ((k != slot && setup.side[side].partners[k] == partner) || setup.side[1 - side].partners[k] == partner) {
            return true;
        }
    }
    return false;
}

/** Badges come off from the last while they need more BP than there are. */
void FitBadges(PortVersusSide* side) {
    for (int k = PORT_VERSUS_BADGES - 1; k >= 0 && portVersusBpUsed(side) > portVersusBp(side); k--) {
        side->badges[k] = 0;
    }
}

void ChangeSide(int which, int row, int dir) {
    PortVersusSide& side = GetSetup().side[which];
    int* const ups[] = {&side.hpUps, &side.fpUps, &side.bpUps};
    switch (row) {
    case ROW_LEVEL:
        side.level = std::clamp(side.level + dir, 1, LEVEL_MOST);
        while (GetSpare(side) < 0) {
            (*(side.bpUps > 0 ? &side.bpUps : side.fpUps > 0 ? &side.fpUps : &side.hpUps))--;
        }
        FitBadges(&side);
        break;
    case ROW_HP:
    case ROW_FP:
    case ROW_BP: {
        int* const up = ups[row - ROW_HP];
        if (dir > 0 ? GetSpare(side) > 0 : *up > 0) {
            *up += dir;
        }
        FitBadges(&side);
        break;
    }
    case ROW_GEAR: side.gear = (side.gear - 1 + dir + GEARS) % GEARS + 1; break;
    case ROW_PARTNER1:
    case ROW_PARTNER2:
    case ROW_PARTNER3: {
        const int slot = row - ROW_PARTNER1;
        int partner = side.partners[slot];
        do {
            partner = (partner + dir + PARTNER_COUNT) % PARTNER_COUNT;
        } while (partner != 0 && IsTaken(which, slot, partner));
        side.partners[slot] = partner;
        break;
    }
    case ROW_RANK: side.partnerRank = (side.partnerRank + dir + RANKS) % RANKS; break;
    default: break;
    }
    s_Message = nullptr;
}

/** The luck badges aren't allowed any more: they come off both sides. */
void DropLuck() {
    PortVersusSetup& setup = GetSetup();
    for (PortVersusSide& side : setup.side) {
        for (short& badge : side.badges) {
            badge = badge != 0 && !portVersusBadgeAllowed(badge, &setup.rules) ? 0 : badge;
        }
    }
}

// ---- The lists of badges and items ----

int CountOf(const short* list, int size, int id) { return static_cast<int>(std::count(list, list + size, static_cast<short>(id))); }

bool Put(short* list, int size, int from, int to) {
    short* const place = std::find(list, list + size, static_cast<short>(from));
    if (place == list + size) {
        return false;
    }
    *place = static_cast<short>(to);
    return true;
}

void ToggleBadge(int which, int badge) {
    PortVersusSide& side = GetSetup().side[which];
    s_Message = nullptr;
    if (Put(side.badges, PORT_VERSUS_BADGES, badge, 0)) {
        return;
    }
    if (!Put(side.badges, PORT_VERSUS_BADGES, 0, badge)) {
        s_Message = "No room for more badges.";
    } else if (portVersusBpUsed(&side) > portVersusBp(&side)) {
        Put(side.badges, PORT_VERSUS_BADGES, badge, 0);
        s_Message = "Not enough BP for this badge.";
    }
}

void ChangeItem(int which, int item, int dir) {
    PortVersusSide& side = GetSetup().side[which];
    s_Message = nullptr;
    if (dir > 0) {
        s_Message = Put(side.items, PORT_VERSUS_ITEMS, 0, item) ? nullptr : "The bag is full: six items at most.";
    } else {
        s_Message = Put(side.items, PORT_VERSUS_ITEMS, item, 0) ? nullptr : "None of these to take back.";
    }
}

std::u16string GetBadgeSum(const PortVersusSide& side) { return Number(portVersusBpUsed(&side)) + u"/" + Number(portVersusBp(&side)); }

std::u16string GetSideName(int side) { return Tr(side == SIDE_MARIO ? "Mario" : "Luigi"); }

void OpenGoods(int which, bool isBadges, bool isSeconds) {
    std::vector<int> ids;
    for (int id = 1; id < ITEM_NUMBERS; id++) {
        if (isBadges ? portVersusBadgeAllowed(id, &GetSetup().rules) : portVersusItemAllowed(id)) {
            ids.push_back(id);
        }
    }
    s_Message = nullptr;
    s_IsSecondsList = isSeconds;
    ListPage page;
    page.title = [which, isBadges] {
        const PortVersusSide& side = GetSetup().side[which];
        const std::u16string sum = isBadges ? GetBadgeSum(side) + u" BP"
                                            : Number(PORT_VERSUS_ITEMS - CountOf(side.items, PORT_VERSUS_ITEMS, 0)) + u"/" + Number(PORT_VERSUS_ITEMS);
        return GetSideName(which) + u": " + Tr(isBadges ? "Badges" : "Items") + u" " + sum;
    };
    page.rows = [which, isBadges, ids] {
        const PortVersusSide& side = GetSetup().side[which];
        std::vector<ListRow> rows;
        for (const int id : ids) {
            const char* const name = pce::field::GetItemName(id);
            const wld::fld::item::ItemData* const data = wld::fld::data::GetItemData(name);
            ListRow row;
            row.name = pce::randomizer::GetItemName(name);
            row.icon = [name](::gfx::models::DefaultObj* icon) { return pce::game_ui::PutItemOnIcon(icon, name); };
            row.help = Tr(s_Message != nullptr ? s_Message
                          : isBadges           ? "{A} puts the badge on or takes it off. {B} goes back."
                                               : "{A} or right adds one, left takes one back. {B} goes back.");
            if (isBadges) {
                row.value = Number(data != nullptr ? data->needBp : 0) + u" BP";
                row.isChecked = CountOf(side.badges, PORT_VERSUS_BADGES, id) != 0;
                row.choose = [which, id] { ToggleBadge(which, id); };
            } else {
                const int count = CountOf(side.items, PORT_VERSUS_ITEMS, id);
                row.value = count > 0 ? Number(count) : std::u16string();
                row.isChecked = count > 0;
                row.choose = [which, id] { ChangeItem(which, id, 1); };
                row.turn = [which, id](int dir) { ChangeItem(which, id, dir); };
            }
            rows.push_back(row);
        }
        return rows;
    };
    page.closed = [] {
        s_IsSecondsList = false;
        s_Message = nullptr;
    };
    pce::game_ui::OpenList(page);
}

// ---- The page ----

std::u16string GetValue(int which, int row) {
    const PortVersusSide& side = GetSetup().side[which];
    switch (row) {
    case ROW_LEVEL: return Number(side.level) + (GetSpare(side) > 0 ? u" (+" + Number(GetSpare(side)) + u")" : u"");
    case ROW_HP: return Number(portVersusMaxHp(&side));
    case ROW_FP: return Number(portVersusMaxFp(&side));
    case ROW_BP: return Number(portVersusBp(&side));
    case ROW_GEAR: return Tr(GEAR_NAMES[std::clamp(side.gear, 1, GEARS) - 1]);
    case ROW_PARTNER1:
    case ROW_PARTNER2:
    case ROW_PARTNER3: return GetPartnerName(side.partners[row - ROW_PARTNER1]);
    case ROW_RANK: return Tr(GEAR_NAMES[std::clamp(side.partnerRank, 0, RANKS - 1)]);
    case ROW_BADGES: return GetBadgeSum(side);
    case ROW_ITEMS: return Number(PORT_VERSUS_ITEMS - CountOf(side.items, PORT_VERSUS_ITEMS, 0)) + u"/" + Number(PORT_VERSUS_ITEMS);
    default: return std::u16string();
    }
}

void PressRow(int which, int row, int dir, bool isSeconds) {
    if (row == ROW_BADGES || row == ROW_ITEMS) {
        OpenGoods(which, row == ROW_BADGES, isSeconds);
    } else {
        ChangeSide(which, row, dir);
    }
}

void Fight() {
    const char* why = nullptr;
    if ((s_Pick == PICK_LADDER ? portVersusLadderStart(&why) : portVersusStart(&why)) == 0) {
        s_Message = why;
        return;
    }
    pce::game_ui::CloseAllLists();
    if (pce::game_ui::IsStartMenuUp()) {
        pce::game_ui::Notice(pce::features::ToWide(portTr("It starts once the menu is closed.")));
    }
}

const char* GetFightNote() {
    static const char* const NOTES[PICK_COUNT] = {
        "Starts the fight: Mario on controller 1, Luigi on 2.",
        "The ladder: a stronger Luigi each win, until Mario falls.",
        "A set: the first side to win 2 bouts takes it. Grubba draws a card each bout.",
        "A set: the first side to win 3 bouts takes it. Grubba draws a card each bout.",
        "Players pass the controllers; the winner stays on. Three straight wins take the belt.",
        "Every pair of players fights once; the most wins take the belt.",
    };
    if (s_Pick == 0 && GetSetup().side[SIDE_LUIGI].controller == PORT_VERSUS_COMPUTER) {
        return "Starts the fight: Mario on controller 1, the computer plays Luigi.";
    }
    return NOTES[s_Pick];
}

std::vector<ListRow> MakeRows() {
    std::vector<ListRow> rows;
    const auto add = [&](const char* name, const std::u16string& value, const std::u16string& help, std::function<void(int)> turn) {
        ListRow row;
        row.name = Tr(name);
        row.value = value;
        row.help = s_Message != nullptr ? Tr(s_Message) : help;
        row.turn = turn;
        row.choose = [turn] { turn(1); };
        rows.push_back(row);
        return &rows.back();
    };
    const auto turnRow = [](auto change) {
        return [change](int dir) {
            s_Message = nullptr;
            change(dir);
        };
    };
    ListRow* const head = add("Mario", GetSideName(s_Side), ToTags(pce::hud::GetText("VERSUS_OTHER_SIDE")), turnRow([](int) { s_Side = 1 - s_Side; }));
    head->name = GetSideName(SIDE_MARIO) + u" : " + GetSideName(SIDE_LUIGI);
    for (int i = 0; i < SIDE_ROW_COUNT; i++) {
        ListRow* const row = add(ROW_NAMES[i], GetValue(SIDE_MARIO, i) + u" : " + GetValue(SIDE_LUIGI, i), Tr(ROW_NOTES[i]), [i](int dir) { PressRow(s_Side, i, dir, false); });
        row->isChecked = HasSecond() && !s_IsSecondsList && i == s_SecondRow;
    }
    PortVersusRules& rules = GetSetup().rules;
    const PortVersusSide& luigi = GetSetup().side[SIDE_LUIGI];
    add("Stage", pce::paper_cut::ToGameText(portVersusStageName(rules.stage)),
        Tr("Where the fight is: the Glitz Pit's ring, or a battle stage from one of the chapters, with its audience and music."),
        turnRow([&rules](int dir) { rules.stage = (rules.stage + dir + PORT_VERSUS_STAGES) % PORT_VERSUS_STAGES; }));
    add("Turn timer", rules.turnTimer > 0 ? Number(rules.turnTimer) + u" s" : Tr("Off"), Tr("How long each command can take; when it runs out the turn is passed."),
        turnRow([&rules](int dir) {
            const int count = static_cast<int>(std::size(TIMERS));
            const int* const now = std::find(std::begin(TIMERS), std::end(TIMERS), rules.turnTimer);
            rules.turnTimer = TIMERS[(now - TIMERS + dir + count) % count];
        }));
    add("Luck badges", Tr(rules.luckBadges ? "On" : "Off"), Tr("Close Call, Pretty Lucky, Lucky Day and Lucky Start leave hits to chance: off by default."),
        turnRow([&rules](int) {
            rules.luckBadges = !rules.luckBadges;
            DropLuck();
        }));
    add("Showstopper KO", Tr(rules.showstopperKo ? "On" : "Off"),
        Tr("Off: Showstopper takes up to a third of each foe's HP instead of knocking them out. On: as in the story."),
        turnRow([&rules](int) { rules.showstopperKo = !rules.showstopperKo; }));
    const int player = luigi.controller == PORT_VERSUS_COMPUTER ? luigi.skill + 1 : 0;
    add("Luigi's side", Tr(PLAYERS[std::clamp(player, 0, PLAYER_KINDS - 1)]),
        Tr("Who plays Luigi's side: a player on the second controller, or the computer, easy, normal or hard."), turnRow([player](int dir) {
            PortVersusSide& side = GetSetup().side[SIDE_LUIGI];
            const int next = (player + dir + PLAYER_KINDS) % PLAYER_KINDS;
            side.controller = next > 0 ? PORT_VERSUS_COMPUTER : PORT_VERSUS_LOCAL;
            side.skill = next > 0 ? next - 1 : side.skill;
        }));
    ListRow* const fight = add("Fight!", Tr(s_Pick == PICK_LADDER ? "The ladder" : portVersusFormatName(s_Pick)), Tr(GetFightNote()), turnRow([](int dir) {
        const int count = portVersusShowdownOn() ? PICK_COUNT : PICK_LADDER + 1;
        s_Pick = (s_Pick + dir + count) % count;
        if (s_Pick != PICK_LADDER) {  // (that isn't kept)
            GetSetup().rules.format = s_Pick;
        }
    }));
    fight->choose = Fight;
    return rows;
}

void Open() {
    s_Side = SIDE_MARIO;
    s_SecondRow = ROW_LEVEL;
    s_Message = nullptr;
    s_IsSecondsList = false;
    if (s_Pick != PICK_LADDER) {
        s_Pick = portVersusShowdownOn() ? std::clamp(GetSetup().rules.format, 0, PICK_COUNT - 1) : 0;
    }
    ListPage page;
    page.title = [] { return Tr("Versus battle"); };
    page.rows = MakeRows;
    page.closed = [] {
        s_Depth = 0;
        portVersusSave();
    };
    pce::game_ui::OpenList(page);
    s_Depth = pce::game_ui::GetListDepth();
}

/** The second controller: its cursor on the page, or the list that it has opened. */
pce::features::EachFrame s_Frame([] {
    if (s_Depth == 0) {
        return;
    }
    if (pce::game_ui::GetListDepth() < s_Depth) {
        s_Depth = 0;  // (the lists were swept away with their scene)
        return;
    }
    if (!HasSecond()) {
        return;
    }
    const hid::BasePad& pad = pce::coop::GetPlayerPad(SECOND_PLAYER);
    const u32 up = hid::PAD_UP | hid::PAD_LS_UP, down = hid::PAD_DOWN | hid::PAD_LS_DOWN;
    const u32 left = hid::PAD_LEFT | hid::PAD_LS_LEFT, right = hid::PAD_RIGHT | hid::PAD_LS_RIGHT;
    const u32 pressed = (pad.m_Repeat[0] & (up | down | left | right)) | (pad.m_Trigger & (hid::PAD_A | hid::PAD_B));
    if (pce::game_ui::GetListDepth() > s_Depth) {
        if (s_IsSecondsList) {
            pce::game_ui::PressList(pressed);
        }
        return;
    }
    if ((pressed & (up | down)) != 0) {
        s_SecondRow = (s_SecondRow + ((pressed & up) != 0 ? -1 : 1) + SIDE_ROW_COUNT) % SIDE_ROW_COUNT;
        pce::game_ui::Play(pce::game_ui::SOUND_MOVE);
    } else if ((pressed & hid::PAD_A) != 0) {
        pce::game_ui::Play(pce::game_ui::SOUND_CHOOSE);
        PressRow(SIDE_LUIGI, s_SecondRow, 1, true);
    } else if ((pressed & (left | right)) != 0 && s_SecondRow != ROW_BADGES && s_SecondRow != ROW_ITEMS) {
        pce::game_ui::Play(pce::game_ui::SOUND_MOVE);
        ChangeSide(SIDE_LUIGI, s_SecondRow, (pressed & left) != 0 ? -1 : 1);
    }
});

// ---- Its rows in the Start menu's Modes ----

enum { FORM_SETUP, FORM_FIGHT, FORM_LADDER, FORM_BEST };

int GetFormRows(PortPauseRow* out, int max) {
    int count = 0;
    const auto add = [&](const PortPauseRow& row) {
        if (count < max) {
            out[count++] = row;
        }
    };
    const unsigned dim = portVersusOn() ? PORT_PAUSE_ROW_DIM : 0;
    add(portPauseRow("Versus battle", nullptr, nullptr, -1, PORT_PAUSE_ROW_HEADING));
    PortPauseRow setup = portPauseRow(nullptr, "Mario's team against Luigi's. Two players, one screen. Set up both sides, then fight in the Glitz Pit.", nullptr,
                                       FORM_SETUP, dim);
    portTextForGame(pce::shared::ToUtf8(pce::hud::GetText("VERSUS_SETUP")).c_str(), setup.text, sizeof(setup.text));
    add(setup);
    add(portPauseRow("Fight with the last set-up", "Starts the fight: Mario on controller 1, Luigi on 2.", nullptr, FORM_FIGHT,
                     dim != 0 ? dim : PORT_PAUSE_ROW_CONFIRM));
    add(portPauseRow("Climb the ladder", "The ladder: a stronger Luigi each win, until Mario falls.", nullptr, FORM_LADDER,
                     dim != 0 ? dim : PORT_PAUSE_ROW_CONFIRM));
    int best = 0, last = -1;
    portVersusLadder(&best, &last);
    if (best > 0) {
        PortPauseRow row = portPauseRow("The most rungs won:", nullptr, nullptr, FORM_BEST, PORT_PAUSE_ROW_DIM);
        snprintf(row.value, sizeof(row.value), "%d", best);
        add(row);
    }
    return count;
}

const char* ActOnForm(int id, int dir) {
    if (dir != 0 || id == FORM_BEST || id < 0) {
        return nullptr;
    }
    if (portVersusOn()) {
        return "A versus fight is on already.";
    }
    const char* why = nullptr;
    switch (id) {
    case FORM_SETUP: Open(); return nullptr;
    case FORM_FIGHT: return portVersusStart(&why) ? "It starts once the menu is closed." : why;
    case FORM_LADDER: return portVersusLadderStart(&why) ? "It starts once the menu is closed." : why;
    default: return nullptr;
    }
}

const PortPauseForm s_Form = {"Modes", "Versus battle", GetFormRows, ActOnForm, 0};
const bool s_HasForm = (portPauseAddForm(&s_Form), true);

}  // namespace

void pce::versus::OpenSetup() { Open(); }

extern "C" const char* portVersusStageName(int stage) {
    // The places' own names, as the places in GetStageBattle (loadouts.cpp).
    static const char* const AREAS[PORT_VERSUS_STAGES] = {"tou", "hei", "gon", "win", "jin", "muj", "las", "tik"};
    static std::string s_Name;
    const int at = stage >= 0 && stage < PORT_VERSUS_STAGES ? stage : 0;
    s_Name = at == 0 ? portTrGame("Glitz Pit") : pce::field::GetGameText((std::string("menu_monosiri_") + AREAS[at]).c_str());
    return s_Name.c_str();
}

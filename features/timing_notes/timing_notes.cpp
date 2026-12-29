// Notes over our units that tell how near to its time a press was, a bar of the frames around the moment, and how the tries went. Everything is read from what the battle keeps of the
// buttons (one entry for each frame of the game); nothing is changed. All is told in those frames: the clocks of guards, Stylish moves and
// some commands count sixtieths of a second, two or more to a frame, and are turned into them.
#include <algorithm>
#include <cmath>

#include "battle_ui/battle_ui.h"
#include "encore/feature_events.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "encore/special_moves.h"
#include "hud/hud.h"
#include "pace/pace.h"
#include "paper_cut/fights_rules.h"
#include "port/dojo.h"
#include "port/dojo_results.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace wld {
namespace btl {
namespace ac {
s32 TimingWideMain();
s32 GaugeTimingMain();
}  // namespace ac
}  // namespace btl
}  // namespace wld

using namespace wld::btl;
using unit::BTLUNIT;

const BTLUNIT* pce_GetGuardComing(f32* left);  // features/battle_cues
void pce_LearnGuard();                          // features/battle_cues

namespace {

const s32 SHOWN_FRAMES = 45;       // of the picture
const s32 EARLY_FRAMES = 15;       // a press longer ago had nothing to do with it
const s32 LATE_FRAMES = 10;         // so long a press that comes too late is waited for

struct Note {
    s32 unitId;
    s32 framesLeft;
    std::u16string text;
    pce::battle_ui::WordColor color;
} s_Note;

const s32 NOT_MEASURED = -99;

/** What the bar below shows of the last try: the frames in which a press counted, and the press. */
struct Verdict {
    s32 type = -1;              // PORT_DOJO_*, -1: none
    s32 window = 0;             // frames; 0: a command without a moment of its own
    s32 superWindow = 0;        // the last ones of those, in which B gives a Superguard
    s32 press = NOT_MEASURED;   // counted from the first of them
    bool isB = false;
    s32 framesLeft = 0;
} s_Verdict;

const s32 VERDICT_FRAMES = 75;  // of the picture

void Show(const BTLUNIT* unit, const std::u16string& text, pce::battle_ui::WordColor color) { s_Note = {unit->m_Id, SHOWN_FRAMES, text, color}; }
std::u16string Say(const char* english) { return pce::features::ToWide(portTr(english)); }
void ShowPerfect(const BTLUNIT* unit) { Show(unit, Say("Perfect!"), pce::battle_ui::WORD_YELLOW); }
void ShowNoPress(const BTLUNIT* unit) { Show(unit, Say("No press"), pce::battle_ui::WORD_GREEN); }
void ShowEarly(const BTLUNIT* unit, s32 frames) {
    Show(unit, frames <= 1 ? Say("1 frame early") : pce::features::ToWide(portTrf("%d frames early", frames)), pce::battle_ui::WORD_BLUE);
}
void ShowLate(const BTLUNIT* unit, s32 frames) {
    Show(unit, frames <= 1 ? Say("1 frame late") : pce::features::ToWide(portTrf("%d frames late", frames)), pce::battle_ui::WORD_RED);
}

void Judge(s32 type, s32 window, s32 superWindow, s32 press, bool isB) {
    s_Verdict.type = type;
    s_Verdict.window = window;
    s_Verdict.superWindow = superWindow;
    s_Verdict.press = press;
    s_Verdict.isB = isB;
    s_Verdict.framesLeft = VERDICT_FRAMES;
}

/** The setting "dojo_feedback", and always in the dojo itself. */
bool IsOn() { return pce::fights::GetRule("dojo_feedback") != 0 || portDojoRunning() != 0; }

/** One try for the results on the dojo's page: `offset` frames early (below 0) or late, where that was `isMeasured`. */
void Count(s32 type, bool isGood, s32 offset, bool isMeasured = true) {
    if (type < 0) {
        return;
    }
    portDojoReadLife();
    portDojoAddTo(&gPortDojoSession[type], isGood, isMeasured, static_cast<float>(offset));
    if (portDojoRunning() != 0) {
        portDojoAddTo(&gPortDojoLife[type], isGood, isMeasured, static_cast<float>(offset));
        gPortDojoLifeDirty = 1;
        portDojoWriteLife();
    }
}
/** The same for a command or a guard: in the dojo itself the mode has counted it (features/paper_cut/fights_battles.cpp). */
void CountOutside(s32 type, bool isGood, s32 offset, bool isMeasured = true) {
    if (portDojoRunning() == 0) {
        Count(type, isGood, offset, isMeasured);
    }
}
bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && (unit == g_BattleWork->getMario() || unit == g_BattleWork->getParty());
}

/** The clocks' time that goes by in a frame of the game. */
f32 GetStep() { return std::max(pouch::g_PouchData->fieldTimeStep, 1.0f); }
/** The first frame at or after `time` of a clock. */
s32 ToFrames(f32 time) { return static_cast<s32>(std::ceil(time / GetStep() - 0.01f)); }

/** How many frames ago one of `keys` was pressed last, -1: not lately. */
s32 GetPressAge(u32 keys) {
    for (s32 i = 0; i < EARLY_FRAMES; i++) {
        if (g_BtlPads[0].m_Trigger[i] & keys) {
            return i;
        }
    }
    return -1;
}

/** A moment has gone by without a press: one that comes soon after is late. */
struct Wait {
    s32 unitId = 0;
    u32 keys = 0;  // 0: none is waited for
    s32 frames = 0;
    s32 type = -1, window = 0, superWindow = 0;
} s_Wait;

void WaitForPress(const BTLUNIT* unit, u32 keys, s32 type, s32 window, s32 superWindow = 0) { s_Wait = {unit->m_Id, keys, 0, type, window, superWindow}; }

/** How often one of `keys` was pressed in the last `frames`. */
s32 CountPresses(u32 keys, s32 frames) {
    s32 count = 0;
    for (s32 i = 0; i < frames && i < BTL_PAD_HISTORY; i++) {
        count += (g_BtlPads[0].m_Trigger[i] & keys) != 0;
    }
    return count;
}

const s32 MASH_FRAMES = 10;

/** More than one press close together doesn't count, however well one of them was timed. */
void ShowMashed(const BTLUNIT* unit, s32 type, s32 window) {
    Show(unit, Say("Too many presses"), pce::battle_ui::WORD_RED);
    Judge(type, window, 0, NOT_MEASURED, false);
    CountOutside(type, false, 0, false);
}

const data::WEAPON* s_GuardedWeapon;  // of the hit that a guard was last asked for
s32 s_GuardedUnit;         // whose guard is being judged in this frame, 0: nobody's
bool s_IsCommandNoted = true;
bool s_IsStylishOn;

/** The frames before a hit in which A guards, or B gives a Superguard, with all that makes them more; `mash`: those in which a second press spoils it. */
void GetGuardWindows(s32* guard, s32* superguard, s32* mash) {
    *guard = *superguard = 0;
    *mash = MASH_FRAMES;
    const BTLUNIT* const mario = g_BattleWork->getMario();
    const data::WeaponAC* const rows[] = {data::g_WeaponACTable.Find("MARIO_WEAPON_DEFENCE"), data::g_WeaponACTable.Find("MARIO_WEAPON_COUNTER")};
    if (rows[0] == nullptr || rows[1] == nullptr || mario == nullptr) {
        return;
    }
    const s32 level = std::min(std::max(mario->m_BadgeAcDifficult - mario->m_BadgeAcEasy + 3, 0), 6);
    *guard = rows[0]->m_Params[level][0];
    *superguard = rows[1]->m_Params[level][0];
    pce_WidenGuard(guard, superguard);
    *mash = ToFrames(static_cast<f32>(pce_StretchGuard(*guard + rows[0]->m_Params[level][1])));
    *guard = ToFrames(static_cast<f32>(pce_StretchGuard(*guard)));
    *superguard = ToFrames(static_cast<f32>(pce_StretchGuard(*superguard)));
}

void NoteGuard() {
    if (s_GuardedUnit == 0) {
        return;
    }
    const BTLUNIT* unit = g_BattleWork->getUnit(s_GuardedUnit);
    s_GuardedUnit = 0;
    if (!IsOurs(unit)) {
        return;
    }
    s32 guard, superguard, mash;
    GetGuardWindows(&guard, &superguard, &mash);
    const s32 age = GetPressAge(BTLPAD_A | BTLPAD_B);
    const bool isB = age >= 0 && (g_BtlPads[0].m_Trigger[age] & BTLPAD_B) != 0;
    const s32 type = isB ? PORT_DOJO_SUPERGUARD : PORT_DOJO_GUARD, window = isB ? superguard : guard;
    switch (g_BattleWork->m_AC->m_ResultACDefence) {
    case ac::DFACRESULT_COUNTER:
    case ac::DFACRESULT_SUCCESS:
        if (age < 0 || age >= window) {
            break;  // guarded for the player
        }
        ShowPerfect(unit);
        Judge(type, window, isB ? window : superguard, window - 1 - age, isB);
        CountOutside(type, true, 0);
        break;
    case ac::DFACRESULT_FAILED_EARLY:
    case ac::DFACRESULT_FAILED_LATE: {
        if (isB && s_GuardedWeapon != nullptr && s_GuardedWeapon->m_CounterAllowed == 0 && CountPresses(BTLPAD_A | BTLPAD_B, mash) < 2) {
            // (no try at anything that this attack allows: it isn't counted)
            Show(unit, Say("This attack can't be Superguarded"), pce::battle_ui::WORD_RED);
            Judge(type, window, window, NOT_MEASURED, true);
        } else if (age < 0) {
            WaitForPress(unit, BTLPAD_A | BTLPAD_B, PORT_DOJO_GUARD, guard, superguard);
        } else if (age < window || CountPresses(BTLPAD_A | BTLPAD_B, mash) >= 2) {
            // A press inside the window that did not count was one of several.
            ShowMashed(unit, type, window);
        } else {
            const s32 early = age - window + 1;
            ShowEarly(unit, early);
            Judge(type, window, isB ? window : superguard, -early, isB);
            CountOutside(type, false, -early);
        }
        break;
    }
    }
}

/** The stick held for the hammer: it counts to let go while the last light is lit. */
struct Hold {
    s32 inside = 0, after = 0;  // frames since the light, and since it went out
} s_Hold;

/** The stick's gauge that rises, pauses at its light and falls (GaugeTimingMain). */
bool IsHold(const ACWork* ac) { return ac->m_MainFunc == ac::GaugeTimingMain && ac->m_Params[2] == 1 && ac->m_Params[4] > 0; }

void FollowHold(const ACWork* ac) {
    if (!IsHold(ac) || ac->m_Step <= AC_STEP_START) {
        s_Hold = Hold();
    } else if (ac->m_StickHeld) {
        s_Hold.inside++;
    } else if (s_Hold.inside > 0) {
        s_Hold.after++;
    }
}

/** How many frames it is still until the light, by the gauge's own curve. */
s32 GetFramesToLight(const ACWork* ac) {
    const s32 MOST = 90;
    for (s32 i = 1; i < MOST; i++) {
        const f32 angle = (ac->m_StickFillTime + static_cast<f32>(i) * GetStep()) * 360.0f / static_cast<f32>(ac->m_Params[4]);
        if (angle >= 90.0f || IntplValue(0.0f, 100.0f, 5, static_cast<s32>(angle), 90, false) >= static_cast<f32>(ac->m_Params[3])) {
            return i;
        }
    }
    return MOST;
}

void NoteHold(const ACWork* ac, s32 type) {
    const s32 window = std::max(ToFrames(static_cast<f32>(ac->m_Params[7])), 1);
    if (ac->m_ResultAC == ac::ACRESULT_SUCCESS || ac->m_ResultAC == ac::ACRESULT_PERFECT) {
        ShowPerfect(ac->m_Unit);
        Judge(type, window, 0, std::min(std::max(s_Hold.inside - 1, 0), window - 1), false);
        CountOutside(type, true, 0);
    } else if (s_Hold.inside == 0 && ac->m_ResultAC == ac::ACRESULT_FAILED_LATE) {
        ShowNoPress(ac->m_Unit);  // (never held at all)
        Judge(type, window, 0, NOT_MEASURED, false);
        CountOutside(type, false, 0, false);
    } else if (s_Hold.inside == 0) {
        const s32 early = GetFramesToLight(ac);
        ShowEarly(ac->m_Unit, early);
        Judge(type, window, 0, -early, false);
        CountOutside(type, false, -early);
    } else {
        const s32 late = std::max(s_Hold.after, 1);
        Show(ac->m_Unit, pce::features::ToWide(portTrf("Held too long (%d frames late)", late)), pce::battle_ui::WORD_RED);
        Judge(type, window, 0, window - 1 + late, false);
        CountOutside(type, false, late);
    }
}

void NoteCommand() {
    const ACWork* ac = g_BattleWork->m_AC;
    if (ac->m_MainFunc == nullptr || ac->m_MainFunc == ac::TimingAMain || ac->m_Result == ac::ACSTATUS_WAIT) {
        s_IsCommandNoted = false;
        return;
    }
    if (s_IsCommandNoted || ac->m_ResultAC == ac::ACRESULT_NONE || !IsOurs(ac->m_Unit)) {
        return;
    }
    s_IsCommandNoted = true;
    const s32 type = pce_GetCommandType(ac->m_Unit);
    if (IsHold(ac)) {
        NoteHold(ac, type);
        return;
    }
    if (ac->m_MainFunc == ac::TimingWideMain) {
        const s32 time = static_cast<s32>(ac->m_TimingWideTime), now = ToFrames(static_cast<f32>(time));
        const s32 first = ToFrames(static_cast<f32>(ac->m_Params[2])), end = ToFrames(static_cast<f32>(ac->m_Params[3]));
        Judge(type, end - first, 0, now - first, false);
        if (time < ac->m_Params[2]) {
            const s32 early = std::max(first - now, 1);
            ShowEarly(ac->m_Unit, early);
            CountOutside(type, false, -early);
            return;
        }
        if (time >= ac->m_Params[3] && time <= ac->m_Params[1]) {
            const s32 late = std::max(now - end + 1, 1);
            ShowLate(ac->m_Unit, late);
            CountOutside(type, false, late);
            return;
        }
        CountOutside(type, true, 0);
    } else {
        Judge(type, 0, 0, NOT_MEASURED, false);
        CountOutside(type, ac->m_ResultAC == ac::ACRESULT_SUCCESS || ac->m_ResultAC == ac::ACRESULT_PERFECT, 0, false);
    }
    // The others are gauges, rows of buttons and the like, where a number of frames says nothing.
    switch (ac->m_ResultAC) {
    case ac::ACRESULT_SUCCESS:
    case ac::ACRESULT_PERFECT: ShowPerfect(ac->m_Unit); break;
    case ac::ACRESULT_FAILED_EARLY: Show(ac->m_Unit, Say("Too early"), pce::battle_ui::WORD_BLUE); break;
    case ac::ACRESULT_FAILED_LATE: Show(ac->m_Unit, Say("Too late"), pce::battle_ui::WORD_RED); break;
    case ac::ACRESULT_MISS: Show(ac->m_Unit, Say("Missed"), pce::battle_ui::WORD_RED); break;
    }
}

/** The frames of a Stylish move in which a press counts: the first one and how many. */
void GetStylishWindow(s32* first, s32* window) {
    const ACWork* const ac = g_BattleWork->m_AC;
    *first = ToFrames(static_cast<f32>(ac->m_AcrobatStart));
    *window = std::max(ToFrames(static_cast<f32>(ac->m_AcrobatEnd + 1)) - *first, 1);
}

void NoteStylishMove() {
    const ACWork* ac = g_BattleWork->m_AC;
    const bool wasOn = s_IsStylishOn;
    s_IsStylishOn = ac->m_AcrobatActive;
    const BTLUNIT* unit = g_BattleWork->getUnit(ac->m_AcrobatUnit);
    if (!wasOn || s_IsStylishOn || !IsOurs(unit)) {
        return;
    }
    s32 first, window;
    GetStylishWindow(&first, &window);
    const s32 frame = ToFrames(ac->m_AcrobatFrame), early = std::max(first - frame, 1), late = std::max(frame - first - window + 1, 1);
    Judge(PORT_DOJO_STYLISH, window, 0, frame - first, false);
    switch (ac->m_AcrobatResult) {  // of BattleAcrobatMain; 1: no press, which is no try
    case 2:
        ShowPerfect(unit);
        Count(PORT_DOJO_STYLISH, true, 0);
        break;
    case -1:
        ShowEarly(unit, early);
        Count(PORT_DOJO_STYLISH, false, -early);
        break;
    case -2:
        ShowLate(unit, late);
        Count(PORT_DOJO_STYLISH, false, late);
        break;
    default:
        s_Verdict.press = NOT_MEASURED;
        if (portDojoRunning() != 0) {
            ShowNoPress(unit);  // (shown for practice, not counted)
        } else {
            s_Verdict.framesLeft = 0;
        }
        break;
    }
}

pce::features::EachFrame s_Frame([] {
    if (!IsOn() || !pce::hud::IsInBattle()) {
        s_Note.framesLeft = 0;
        s_Verdict.framesLeft = 0;
        s_Wait.keys = 0;
        s_GuardedUnit = 0;
        s_IsStylishOn = false;
        return;
    }
    if (s_Note.framesLeft > 0) {
        s_Note.framesLeft--;
    }
    if (s_Verdict.framesLeft > 0) {
        s_Verdict.framesLeft--;
    }
    if (s_Wait.keys != 0) {
        s_Wait.frames++;
        const BTLUNIT* unit = g_BattleWork->getUnit(s_Wait.unitId);
        if (!IsOurs(unit) || s_Wait.frames > LATE_FRAMES) {
            CountOutside(s_Wait.type, false, 0, false);
            s_Wait.keys = 0;
        } else if (g_BtlPads[0].m_Trigger[0] & s_Wait.keys) {
            const s32 late = s_Wait.frames;
            const bool isB = (g_BtlPads[0].m_Trigger[0] & s_Wait.keys & BTLPAD_B) != 0;
            const s32 type = isB ? PORT_DOJO_SUPERGUARD : s_Wait.type, window = isB ? s_Wait.superWindow : s_Wait.window;
            ShowLate(unit, late);
            Judge(type, window, isB ? window : s_Wait.superWindow, window - 1 + late, isB);
            CountOutside(type, false, late);
            s_Wait.keys = 0;
        }
    }
    NoteGuard();
    NoteCommand();
    FollowHold(g_BattleWork->m_AC);
    NoteStylishMove();
});

/** In the letters of the game's own "Nice!", smaller and higher up. */
pce::hud::Updater s_Updater([] {
    static pce::battle_ui::Mark s_Word("Battle_Txt_AttackJudge");
    if (s_Note.framesLeft <= 0 || !pce::hud::IsInBattle()) {
        return;
    }
    const BTLUNIT* unit = g_BattleWork->getUnit(s_Note.unitId);
    if (unit == nullptr) {
        return;
    }
    math::Vec3 head = unit->m_Position;
    head.set_y(head.get_y() + static_cast<f32>(unit->m_Height) + 20.0f);
    pce::hud::Point place;
    if (pce::hud::ProjectBattle(head, &place)) {
        pce::battle_ui::SetWord(s_Word, {place.x, place.y - 100.0f}, 0.55f, s_Note.text, s_Note.color);
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// The bar: a light for each frame around the moment, lit where a press counts, with the button at the press; under it how the
// tries of this kind went. The lights and the button are those of the game's own commands, the strip is the battle's.
// ---------------------------------------------------------------------------------------------------------------------

const s32 MOST_LIGHTS = 25;
const f32 LIGHT_STEP = 44.0f, BAR_Y = 905.0f, STRIP_Y = 985.0f, STRIP_SCALE = 0.8f;
const f32 OVER_HELP = -185.0f;

/** The game's explanation of a command opens where the bar is: the bar goes above it for as long. */
f32 GetLift() {
    const wld::btl::ui::UIHelpAC* const help = g_BattleWork->m_UIManager != nullptr ? g_BattleWork->m_UIManager->getUI<wld::btl::ui::UIHelpAC>() : nullptr;
    return help != nullptr && help->m_State != wld::btl::ui::HELP_AC_STATE_NONE ? OVER_HELP : 0.0f;
}

/** `now`: the frame that it is while the moment is still to come, or NOT_MEASURED. */
void DrawBar(s32 window, s32 superWindow, s32 press, bool isB, s32 now) {
    static pce::battle_ui::Marks s_Lights("AC_Parts_Smalllight"), s_Stars("AC_Parts_Redstar");
    static pce::battle_ui::Mark s_Key("AC_Parts_Key");
    const s32 mark = press != NOT_MEASURED ? press : now;
    s32 from = -3, to = window + 2;
    if (mark != NOT_MEASURED) {
        from = std::min(from, mark);
        to = std::max(to, mark);
    }
    if (to - from >= MOST_LIGHTS) {
        // Far off, it stands at the end of the bar.
        if (mark != NOT_MEASURED && mark < 0) {
            from = to - MOST_LIGHTS + 1;
        } else {
            to = from + MOST_LIGHTS - 1;
        }
    }
    const f32 left = 960.0f - 0.5f * LIGHT_STEP * static_cast<f32>(to - from);
    const f32 y = BAR_Y + GetLift();
    size_t lights = 0, stars = 0;
    for (s32 i = from; i <= to; i++) {
        const bool isIn = i >= 0 && i < window, isSuper = isIn && i >= window - superWindow;
        const pce::hud::Point place = {left + LIGHT_STEP * static_cast<f32>(i - from), y};
        if (isSuper) {
            s_Stars.get(stars++).set(place, 0.5f, {{"AC_Parts_Redstar_Type_Star", 0}, {"AC_Parts_Redstar_On", 1}});
        } else {  // (one that is off can't be seen without the gauge around it: the frames outside are small ones)
            s_Lights.get(lights++).set(place, isIn ? 0.8f : 0.3f, {{"AC_Parts_Smalllight_On", 0}});
        }
    }
    if (mark != NOT_MEASURED) {
        const s32 at = std::min(std::max(mark, from), to);
        s_Key.without({"Lct_Check"}).set({left + LIGHT_STEP * static_cast<f32>(at - from), y - 62.0f}, 0.6f,
                                         {{"AC_Parts_Key_Type", 0, isB ? 1.0f : 0.0f},
                                          {press != NOT_MEASURED ? "AC_Parts_Key_Pressed" : "AC_Parts_Key_Default", 1},
                                          {now >= 0 && now < window ? "AC_Parts_Key_Glow" : "AC_Parts_Key_Glow_Off", 3}});
    }
}

/** A jump that is about to land, or a foe who is: the frames in which a press counts, and which one it is now. False when none comes. */
bool GetComing(bool* isGuard, s32* window, s32* superWindow, s32* now) {
    const s32 SOON = 20;  // frames
    const ACWork* const ac = g_BattleWork->m_AC;
    const BTLUNIT* const unit = ac->m_Unit;
    f32 left = 0.0f;
    *superWindow = 0;
    *isGuard = false;
    if (ac->m_MainFunc == ac::TimingAMain && IsOurs(unit)) {
        if (ac->m_Step > AC_STEP_START || unit->m_MoveFrame <= 0.0f || unit->m_MoveTargetPosition.get_y() <= 1.0f) {
            return false;
        }
        left = unit->m_MoveFrame;
        *window = g_TimingATables[ac->m_Difficulty][0].frames;
    } else if (const BTLUNIT* const target = (ac->m_MainFunc == nullptr || ac->m_Result != ac::ACSTATUS_WAIT) ? pce_GetGuardComing(&left) : nullptr; IsOurs(target)) {
        s32 mash;
        *isGuard = true;
        GetGuardWindows(window, superWindow, &mash);
    } else {
        return false;
    }
    const s32 frames = ToFrames(left);
    *now = *window - 1 - frames;
    return *window > 0 && frames <= SOON + *window;
}

/** "Jump: 3 of 5 / 1.2 early": how far off the presses were on average */
std::u16string GetTally(s32 type) {
    const char* const name = portDojoTypeLabel(type);
    const std::string kind = name != nullptr ? name : portTr(portDojoTypeName(type));
    const PortDojoStats& stats = gPortDojoSession[type];
    if (stats.attempts == 0) {
        return pce::features::ToWide(kind);
    }
    std::string line = kind + ": " + portTrf("%d of %d", stats.hits, stats.attempts);
    if (stats.measured > 0) {
        const f32 average = stats.offsetSum / static_cast<f32>(stats.measured);
        line += " / ";
        line += average <= -0.5f  ? portTrf("%.1f early", static_cast<double>(-average))
                : average >= 0.5f ? portTrf("%.1f late", static_cast<double>(average))
                                  : std::string(portTr("on time"));
    }
    return pce::features::ToWide(line);
}

pce::hud::Updater s_Bar([] {
    if (!IsOn() || !pce::hud::IsInBattle()) {
        return;
    }
    static pce::battle_ui::Mark s_Strip("Battle_TargetName");
    const ACWork* const ac = g_BattleWork->m_AC;
    s32 type = -1;
    bool isGuard = false;
    s32 window = 0, superWindow = 0, now = 0;
    std::u16string text;
    if (ac->m_AcrobatActive && ac->m_AcrobatEnd >= ac->m_AcrobatStart && IsOurs(g_BattleWork->getUnit(ac->m_AcrobatUnit))) {
        // The moment of a Stylish move runs through the bar while it can still be hit.
        type = PORT_DOJO_STYLISH;
        s32 first;
        GetStylishWindow(&first, &window);
        DrawBar(window, 0, NOT_MEASURED, false, ToFrames(ac->m_AcrobatFrame) - first);
    } else if (s_Verdict.framesLeft > 0 && s_Verdict.type >= 0) {
        type = s_Verdict.type;
        if (s_Verdict.window > 0) {
            DrawBar(s_Verdict.window, s_Verdict.superWindow, s_Verdict.press, s_Verdict.isB, NOT_MEASURED);
        }
    }
    if (type >= 0) {
        text = GetTally(type);
    } else if (GetComing(&isGuard, &window, &superWindow, &now)) {
        DrawBar(window, superWindow, NOT_MEASURED, false, now);
        text = Say(isGuard ? "Guard" : "Timed press");
    }
    if (!text.empty()) {
        pce::battle_ui::SetStrip(s_Strip, {960.0f, STRIP_Y + GetLift()}, 1.3f * pce::battle_ui::MeasureStrip(text, STRIP_SCALE), STRIP_SCALE, text, true);
    }
});

}  // namespace

/** A beat of an attack that two make together: a press at frame `press` of a moment `window` frames long (-99: none), or, not timed, only how it went. */
extern "C" void portDojoTeamJudged(int isTimed, int window, int press, char button, int result) {
    if (!IsOn()) {
        return;
    }
    const bool isMeasured = isTimed != 0 && press != NOT_MEASURED;
    if (isTimed != 0) {
        // (the team attacks count sixtieths of a second)
        window = (window + 1) / 2;
        press = isMeasured ? static_cast<int>(std::floor(static_cast<f32>(press) / 2.0f)) : press;
    }
    const s32 offset = press < 0 ? press : press >= window ? press - window + 1 : 0;
    Judge(PORT_DOJO_TEAM, isTimed != 0 ? window : 0, 0, isTimed != 0 ? press : NOT_MEASURED, button == 'B');
    Count(PORT_DOJO_TEAM, isMeasured ? offset == 0 : isTimed == 0 && result >= 1, isMeasured ? offset : 0, isMeasured);
}

void pce_NoteGuardedWeapon(const data::WEAPON* weapon) { s_GuardedWeapon = weapon; }

void pce_GuardIsJudged(const BTLUNIT* unit) {
    pce_LearnGuard();
    if (IsOn()) {
        s_GuardedUnit = unit->m_Id;
    }
}

void pce_JumpIsJudged() {
    const ACWork* ac = g_BattleWork->m_AC;
    if (!IsOn() || !IsOurs(ac->m_Unit)) {
        return;
    }
    // As TimingAResult reads the window.
    const TimingAEntry* entry = g_TimingATables[ac->m_Difficulty];
    s32 frames = entry->frames;
    if (ac->m_TimingFlags & ac::AC_TIMING_FLAG_TIMING_VARIABLE) {
        if (ac->m_ResultCountAC >= 100000) {
            return;
        }
        while (ac->m_ResultCountAC > entry->count) {
            entry++;
        }
        frames = entry->frames;
    }
    const s32 age = GetPressAge(BTLPAD_A), type = pce_GetCommandType(ac->m_Unit);
    if (age < 0) {
        WaitForPress(ac->m_Unit, BTLPAD_A, type, frames);
    } else if (age < frames) {
        // Two presses close together count as mashing, and fail all the same.
        s32 presses = 0;
        for (s32 i = 0; i < ac->m_Params[0] && i < BTL_PAD_HISTORY; i++) {
            presses += (g_BtlPads[0].m_Trigger[i] & BTLPAD_A) != 0;
        }
        if (presses >= 2) {
            ShowMashed(ac->m_Unit, type, frames);
        } else {
            ShowPerfect(ac->m_Unit);
            Judge(type, frames, 0, frames - 1 - age, false);
            CountOutside(type, true, 0);
        }
    } else if (CountPresses(BTLPAD_A, std::max(ac->m_Params[0], MASH_FRAMES)) >= 2) {
        ShowMashed(ac->m_Unit, type, frames);
    } else {
        const s32 early = age - frames + 1;
        ShowEarly(ac->m_Unit, early);
        Judge(type, frames, 0, -early, false);
        CountOutside(type, false, -early);
    }
}

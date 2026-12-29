#pragma once
// The bouts of a versus fight and of the Glitz Pit Showdown, by Paper Cut's own rules (port/versus_rules.h). For
// features/versus, which fights them.

namespace pce {
namespace paper_cut {

struct VersusBout {
    int number;    // from 1
    int seats[2];  // of a night: who plays Mario's side and who the other, from 0; -1 in a set
    int card;      // PORT_VERSUS_CARD_*
    int underdog;  // the side that lost the last bout and has the crowd behind it, or -1
    int stage;     // of Paper Cut's eight, from 0
};

/** The mode begins, by the rules as they are set now: a set or a night, or one fight, or the ladder if that was asked for. False: these
 *  can't be played now. */
bool BeginVersus(bool isShowdown);
/** The bout that is next. Its card is drawn here, so this is asked once for each. */
VersusBout GetVersusBout();
/** `winner`: 0 Mario's side, 1 the other. True: another bout follows. The record is kept here. */
bool EndVersusBout(int winner);
/** The computer plays the other side: how well (PORT_VERSUS_EASY to _HARD), or -1 for a player. From BeginVersus on. */
int GetVersusSkill();
/** The rung of the ladder that is being climbed, from 1; 0: none. */
int GetVersusRung();
/** The host of the room has begun one: this game goes into the same mode. False: it can't now. */
bool RequestVersus(bool isShowdown);
/** Asked for, or on. */
bool IsVersusOn();

}  // namespace paper_cut
}  // namespace pce

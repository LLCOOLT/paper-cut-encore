#ifndef PORT_BATTLE_LOG_H
#define PORT_BATTLE_LOG_H

/* Battle log ("battle_log"; core/settings/features/battle_log.cpp its reader and its row): the battle's turns as
 * lines, who did what, the damage, guards and statuses. The game's side tells what happened (Paper Cut's:
 * port/src/common/battle_log_pc.c), in names already in the game's text; core/src/common/battle_log_lines_pc.c
 * keeps it and makes the lines. */

#ifdef __cplusplus
extern "C" {
#endif

/* --- told by the game's side, while the log is kept --- */
/* a battle is set up: the log starts over */
void portBattleLogClear(void);
/* the battle's turn, before each of the following: an earlier one (a battle put back) starts the log over */
void portBattleLogTurn(int turn);
/* Mario's side's command as it is made */
enum {
    PORT_BATTLE_LOG_USES, /* what: the move, the item */
    PORT_BATTLE_LOG_DEFENDS,
    PORT_BATTLE_LOG_APPEALS,
    PORT_BATTLE_LOG_RUNS,
    PORT_BATTLE_LOG_CHANGES, /* partners */
    PORT_BATTLE_LOG_WAITS,
    PORT_BATTLE_LOG_CROWD, /* after a fan winding up a throw */
};
void portBattleLogAddCommand(const char* who, int how, const char* what);
/* a foe attacks (what "": a move without a name) */
void portBattleLogAddAttack(const char* who, const char* what);
/* nobody's attack: something of the stage's falls or sprays, or the crowd throws something */
enum { PORT_BATTLE_LOG_STAGE = 1, PORT_BATTLE_LOG_THROWN };
void portBattleLogAddStage(int how);
/* a hit landed on unit (only told apart from the others by it), called who */
#define PORT_BATTLE_LOG_HEAL 1u
#define PORT_BATTLE_LOG_GUARDED 2u
#define PORT_BATTLE_LOG_SUPERGUARDED 4u
#define PORT_BATTLE_LOG_DEFEATED 8u
void portBattleLogAddHit(const void* unit, const char* who, int damage, int fpDamage, unsigned how);
/* a status rolled (landed 1, shrugged off 0), by the GameCube game's numbers: portBattleLogStatusName's English
 * names, "" past the last; turns 0: none said */
#define PORT_BATTLE_LOG_STATUSES 28
const char* portBattleLogStatusName(int status);
void portBattleLogAddStatus(const void* unit, const char* who, int status, int turns, int landed);
void portBattleLogAddRecover(const void* unit, const char* who, int hp, int fp);
/* the battle's end (won 1, lost 0, fled 2) */
void portBattleLogAddEnd(int how);

/* --- read --- */
/* the reader (battle_log.cpp): the log's lines in the game's encoding, oldest first, wrapped at cols columns,
   at most max (the newest), each one's kind in kinds (may be NULL: 0 a turn's heading, 1 an action, 2 what came
   of it, indented); and how many events there are */
int portBattleLogLines(char (*out)[160], int* kinds, int max, int cols);
int portBattleLogCount(void);
/* the reader is there (1: battle_log.cpp says so as it starts), and the Tactics entry or a
   test asked for it (taken: 1 once, then 0) */
extern int gPortBattleLogReader;
int portBattleLogOpenAsked(void);
/* the newest turn's lines as one text (the game's encoding), for Read text aloud as the reader opens */
int portBattleLogNewestTurn(char* out, unsigned size);

#ifdef __cplusplus
}
#endif

#endif

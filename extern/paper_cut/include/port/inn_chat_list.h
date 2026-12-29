#ifndef PORT_INN_CHAT_LIST_H
#define PORT_INN_CHAT_LIST_H

/* A chat of two partners at an inn, and the reunions: Paper Mario 64's partners with the partner whose place each takes
 * (the setting "pm64_reunions"). Paper Cut's own lines, in English, for portTr. {1}..{7} are the names of the game's
 * partners by party id, {A}..{H} Paper Mario 64's, 1 to 8. */

#ifdef __cplusplus
extern "C" {
#endif

#define INN_CHAT_LINES 6
#define INN_CHAT_PM64 10 /* a Paper Mario 64 partner's who: this and his number (port/pm64.h) */

typedef struct InnChatLine {
    int who; /* party id, or INN_CHAT_PM64 + ...; 0 past the last line */
    const char* text;
} InnChatLine;

typedef struct InnChat {
    int chapter; /* portStatsChapter's: 1-8; 0 a reunion */
    int a, b;    /* who talks */
    InnChatLine lines[INN_CHAT_LINES];
} InnChat;

/* reunion i, NULL past the last */
const InnChat* portInnReunion(int i);

#ifdef __cplusplus
}
#endif

#endif

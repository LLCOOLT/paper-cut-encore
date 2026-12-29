#ifndef PORT_MESSAGE_DUMP_H
#define PORT_MESSAGE_DUMP_H

/* Game text packs (Language tab; its row: core/settings/features/message_dump_row.cpp): the game's own messages, written
 * from the player's copy into their mods folder as a text pack's starting point. How the game keeps its messages, and what
 * a pack of it looks like, are its own (the GameCube game's: port/settings/features/message_dump.cpp). */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortMessageDump {
    int files, messages, failed;
} PortMessageDump;

/* writes the pack, over one that is there, and leaves it off; on the game's frame */
void portMessageDumpWrite(PortMessageDump* out);
/* its folder in the mods folder, and whether there is one already */
const char* portMessageDumpFolder(void);
int portMessageDumpThere(void);

/* once a frame of the game: a pack asked for from another thread is written */
void portMessageDumpFrame(void);

#ifdef __cplusplus
}
#endif

#endif

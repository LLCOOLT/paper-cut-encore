// What the file select tells the adventure options.
#include "challenge_seals/challenge_seals.h"
#include "encore/adventure.h"
#include "hardcore/hardcore.h"
#include "new_game_plus/new_game_plus.h"

void pce_FileRead(s32 slot) {
    if (slot >= 0 && slot < 4) {
        pce::new_game_plus::NoteFile(slot);
        pce::hardcore::NoteFile(slot);
        pce::challenge_seals::NoteFile(slot);
    }
}

void pce_NewFile(const pouch::PouchData* files, const bool* hasData) {
    pce::new_game_plus::Apply(files, hasData);
    pce::hardcore::Begin();
    pce::challenge_seals::Begin();
}

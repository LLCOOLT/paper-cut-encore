// The file select shows on each card as whom that file is played. The card's layout has nine pictures of Mario's head, by his emblems,
// and four of them are gold and look the same: the last three are the other heads (faces.h), and a golden Mario has the first.
#include "../file_settings/file_settings.h"
#include "../framework/kit.h"
#include "encore/file_cards.h"
#include "faces.h"
#include "port/luigi.h"

namespace {

const s32 FRAME_GOLD = 5;  // and after it Luigi, Peach, Bowser

int GetHero(int slot) {
    using pce::file_settings::GetOfFile;
    const int who = GetOfFile(slot, "brothers_mode", 0) != 0 ? 0 : GetOfFile(slot, "playable_luigi", 0);
    return who > PORT_PLAY_AS_MARIO && who <= PORT_PLAY_AS_BOWSER ? who : 0;
}

/** The heads are made before the file select opens, once a file needs one. */
pce::features::EachFrame s_Prepare([] {
    static int s_Frames = 0;  // since a file was played
    if (pce::features::IsInGame()) {
        s_Frames = 0;
        return;
    }
    if (++s_Frames != 30 || pce::faces::GetCards() != nullptr) {
        return;
    }
    for (int slot = 0; slot < 4; slot++) {
        if (GetHero(slot) != 0) {
            pce::faces::TakeCards();
            return;
        }
    }
});

}  // namespace

u32 pce_GetFileCardFrame(s32 slot, u32 frame) {
    if (const int who = pce::faces::GetCards() != nullptr ? GetHero(slot) : 0) {
        return FRAME_GOLD + who;
    }
    return frame > FRAME_GOLD && pce::faces::GetCards() != nullptr ? FRAME_GOLD : frame;
}

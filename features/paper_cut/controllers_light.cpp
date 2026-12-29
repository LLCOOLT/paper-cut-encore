// What the light of the controller shows of the game, for Paper Cut's code (settings/features/controller_light.cpp).
#include "pouch/pouch.h"
#include "types.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

extern "C" {

/** Mario's HP and the most he can have; 0 when no file is being played. */
int portLightMarioHp(int* current, int* maximum) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (pouch == nullptr || pouch->maxHp <= 0) {
        return 0;
    }
    *current = pouch->hp;
    *maximum = pouch->maxHp;
    return 1;
}

/** The partner who is out with Mario, by Paper Cut's numbers; 0: none. */
int portLightPartner(void) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (pouch == nullptr || wld::fld::player::g_Manager == nullptr) {
        return 0;
    }
    switch (pouch->followingParty) {
    case pouch::PARTY_CHRISTINE: return 1;   // Goombella
    case pouch::PARTY_NOKOTARO: return 2;    // Koops
    case pouch::PARTY_BARREL: return 3;      // Bobbery
    case pouch::PARTY_YOSHI: return 4;
    case pouch::PARTY_CLOUD: return 5;       // Flurrie
    case pouch::PARTY_VIVIAN: return 6;
    case pouch::PARTY_CHUCHULINA: return 7;  // Ms. Mowz
    default: return 0;
    }
}

}  // extern "C"

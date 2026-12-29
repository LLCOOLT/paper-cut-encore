#include "flame_colour.h"

#include <string.h>

#include <map>

#include "../framework/kit.h"
#include "eft/effect.h"
#include "eft/emitter.h"
#include "nn/vfx/vfx_Emitter.h"
#include "sys/system.h"

namespace pce {
namespace hero_moves {
namespace {

/** A colour of a particle at a time of its life. An emitter's data has eight for each of its two colours. */
struct Key {
    f32 red, green, blue, time;
};
struct Keys {
    Key first[8];
    Key alpha0[8];
    Key second[8];
};
const size_t PLACE_KEYS = 0x3c0;  // in the emitter's data (docs/EFFECTS.md)

const u32 COOL_DOWN = 90;  // counts until the last sparks are gone

auto& s_Originals = *new std::map<u8*, Keys>;  // (never freed: the game may be gone first)
s32 s_Rank = 1;
u32 s_HeldFrame = 0;

/** The game's are all from yellow to red: how much green there is says how hot it is. */
Key Heat(const Key& own, s32 rank) {
    if (rank == 2) {
        return {own.green * 0.35f + own.blue, own.green * 0.9f + own.red * 0.12f, own.red, own.time};
    }
    const f32 green = own.green + (own.red - own.green) * 0.4f;
    return {own.red, green, own.blue + (green - own.blue) * 0.55f, own.time};
}

void Write(s32 rank) {
    for (const auto& [data, own] : s_Originals) {
        Keys keys;
        memcpy(&keys, data + PLACE_KEYS, sizeof(keys));
        for (int i = 0; i < 8; i++) {
            keys.first[i] = rank == 1 ? own.first[i] : Heat(own.first[i], rank);
            keys.second[i] = rank == 1 ? own.second[i] : Heat(own.second[i], rank);
        }
        memcpy(data + PLACE_KEYS, &keys, sizeof(keys));
    }
    s_Rank = rank;
}

void Update() {
    if (s_Rank != 1 && sys::g_Counter - s_HeldFrame > COOL_DOWN) {
        Write(1);
    }
}
features::EachFrame s_Update(Update);

}  // namespace

void ColourFlame(::eft::Effect* flame, s32 rank) {
    if (flame == nullptr || (rank == 1 && s_Rank == 1)) {
        return;
    }
    for (::eft::Emitter* emitter : flame->m_Emitters) {
        auto* const own = dynamic_cast<::eft::EffectEmitter*>(emitter);
        if (own == nullptr || !own->m_Handle.IsValid()) {
            continue;
        }
        auto* const set = const_cast<nn::vfx::EmitterSet*>(own->m_Handle.GetEmitterSet());
        for (s32 i = 0; i < set->m_CreatedEmitterCount; i++) {
            const nn::vfx::Emitter* const one = set->GetAliveEmitter(i);
            u8* const data = one != nullptr && one->m_pEmitterRes != nullptr ? reinterpret_cast<u8*>(one->m_pEmitterRes->m_pResEmitter) : nullptr;
            if (data != nullptr && s_Originals.count(data) == 0) {
                Keys keys;
                memcpy(&keys, data + PLACE_KEYS, sizeof(keys));
                s_Originals[data] = keys;
            }
        }
    }
    Write(rank);
    HoldFlameColour();
}

void HoldFlameColour() { s_HeldFrame = sys::g_Counter; }

}  // namespace hero_moves
}  // namespace pce

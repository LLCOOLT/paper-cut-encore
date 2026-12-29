// The sounds of a character pack (character_packs.cpp). A pack brings no sound of its own: it names sounds of the GameCube game
// for Mario's steps, jumps and voice. Which of this game's is meant by such a name says Paper Cut's table of the two games' pairs
// (port/remake_sfx.h), read the other way round, or else the name itself, since many are alike but for their beginning
// ("SFX_VOICE_MARIO_NOD1", "SE_VOICE_MARIO_NOD1").
#include "character_sounds.h"

#include <stdlib.h>
#include <string.h>

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "character_packs.h"
#include "port/char_pack.h"
#include "port/play_as_picks.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "snd/data/data.h"
#include "snd/manager.h"

namespace snd {
namespace data {
s32 GetVoiceDataNum();
s32 GetSeqVoiceDataNum();
}  // namespace data
}  // namespace snd

namespace linked {
namespace {

const float OCTAVE = 12288.0f;  // of the pitch wheel, whose whole way of 8192 is eight semitones

/** This game's sounds. Those that a pack names get a number, as Paper Cut's code wants one (13 bits, too few for all of them). */
struct Sounds {
    std::recursive_mutex mutex;
    std::unordered_map<uint64_t, std::string> byClip;  // the entries of the game's list, by the hash of the clip that each plays
    std::vector<std::string> entries{std::string()};   // by their numbers; 0 is none
    std::unordered_map<uint64_t, int> numbers;         // by the clip
    std::unordered_map<std::string, uint64_t> pairs;  // the GameCube game's name, and the hash of this game's clip
};

Sounds& GetSounds() {
    static Sounds& s_Sounds = *[] {
        Sounds* const sounds = new Sounds;  // (never deleted: sounds may begin until the very end)
        for (int i = 0; i < kPortRemakeSfxPairCount; i++) {
            const PortRemakeSfxPairRow& row = kPortRemakeSfxPairs[i];
            sounds->pairs.emplace(row.gc, strncmp(row.remake, "#h", 2) == 0 ? strtoull(row.remake + 2, nullptr, 16) : rtNameHash(row.remake, strlen(row.remake)));
        }
        const auto add = [&](const char* clip, const char* entry) { sounds->byClip.emplace(rtNameHash(clip, strlen(clip)), entry); };
        snd::data::VoiceInfo* info;
        const s32 count = snd::data::GetVoiceDataNum();
        // An entry that is called like its clip comes before others that play the same one.
        for (const bool isOwn : {true, false}) {
            for (s32 i = 0; i < count; i++) {
                const snd::data::VoiceData* const data = snd::data::GetVoiceData(static_cast<u32>(i), &info, true);
                if (data == nullptr || data->isAlias != 0 || data->name == nullptr || data->soundLabel == nullptr) {
                    continue;
                }
                if (isOwn == (strcmp(data->soundLabel, data->name) == 0)) {
                    add(data->soundLabel, data->name);
                }
            }
        }
        // Steps and the like: one of several clips in turn or at random.
        snd::data::SeqVoiceInfo* sequenceInfo;
        const s32 sequenceCount = snd::data::GetSeqVoiceDataNum();
        for (s32 i = 0; i < sequenceCount; i++) {
            const snd::data::SeqVoiceData* const data = snd::data::GetSeqVoiceData(static_cast<u32>(i), &sequenceInfo, true);
            for (s32 k = 0; data != nullptr && data->name != nullptr && data->elements != nullptr && k < data->elementNum; k++) {
                if (data->elements[k].soundLabel != nullptr) {
                    add(data->elements[k].soundLabel, data->name);
                }
            }
        }
        // Last, an entry by its own name.
        for (s32 i = 0; i < count; i++) {
            const snd::data::VoiceData* const data = snd::data::GetVoiceData(static_cast<u32>(i), &info, true);
            if (data != nullptr && data->name != nullptr) {
                add(data->name, data->name);
            }
        }
        for (s32 i = 0; i < sequenceCount; i++) {
            const snd::data::SeqVoiceData* const data = snd::data::GetSeqVoiceData(static_cast<u32>(i), &sequenceInfo, true);
            if (data != nullptr && data->name != nullptr) {
                add(data->name, data->name);
            }
        }
        sounds->entries.reserve(1 << 13);  // (their names are given away: they must stay where they are)
        return sounds;
    }();
    return s_Sounds;
}

int GiveNumber(Sounds* sounds, uint64_t clip) {
    const auto known = sounds->numbers.find(clip);
    if (known != sounds->numbers.end()) {
        return known->second;
    }
    const auto found = sounds->byClip.find(clip);
    if (found == sounds->byClip.end() || sounds->entries.size() >= sounds->entries.capacity()) {
        return 0;
    }
    sounds->entries.push_back(found->second);
    return sounds->numbers[clip] = static_cast<int>(sounds->entries.size()) - 1;
}

/** 0: this game has none that stands for it. */
int FindSound(const char* name) {
    Sounds& sounds = GetSounds();
    std::lock_guard<std::recursive_mutex> lock(sounds.mutex);
    const auto pair = sounds.pairs.find(name);
    const int paired = pair != sounds.pairs.end() ? GiveNumber(&sounds, pair->second) : 0;
    if (paired != 0 || strncmp(name, "SFX_", 4) != 0) {
        return paired;
    }
    const std::string own = std::string("SE_") + (name + 4);
    return GiveNumber(&sounds, rtNameHash(own.c_str(), own.size()));
}

}  // namespace

PackSound GetPackStep(const char* step) {
    static const struct {
        const char* start;
        int sound;
    } KINDS[] = {
        {"FSL_", PORT_PICK_SFX_STEP_L}, {"FSWL_", PORT_PICK_SFX_STEP_L}, {"FSR_", PORT_PICK_SFX_STEP_R},          {"FSWR_", PORT_PICK_SFX_STEP_R},
        {"Jump_", PORT_PICK_SFX_JUMP},  {"LND_", PORT_PICK_SFX_LAND},    {"KururinJump_Landing", PORT_PICK_SFX_HIP_DROP2}, {"KururinJump", PORT_PICK_SFX_HIP_DROP},
    };
    PackSound sound;
    if (GetWornPack(0) < 0) {
        return sound;
    }
    const PortPick* const pick = portPick(portPlayAsLook());
    const PortPick* const base = pick != nullptr ? portPick(pick->base) : nullptr;
    for (const auto& kind : KINDS) {
        if (strncmp(step, kind.start, strlen(kind.start)) != 0) {
            continue;
        }
        if (base != nullptr && pick->sfx[kind.sound] != nullptr && pick->sfx[kind.sound] != base->sfx[kind.sound]) {
            const int number = FindSound(pick->sfx[kind.sound]);
            sound.isGiven = number != 0;
            sound.name = number != 0 ? GetSounds().entries[static_cast<size_t>(number)].c_str() : nullptr;
        }
        break;
    }
    return sound;
}

PackSound GetPackVoice(const char* clip) {
    PackSound sound;
    const int pack = GetWornPack(0);
    if (pack < 0) {
        return sound;
    }
    Sounds& sounds = GetSounds();
    int number = 0, pitch = 0, volume = 256;
    std::lock_guard<std::recursive_mutex> lock(sounds.mutex);  // (the pack looks its names up on the first question)
    const int mario = GiveNumber(&sounds, rtNameHash(clip, strlen(clip)));
    if (mario == 0 || portCharPackVoice(pack, mario, &number, &pitch, &volume) == 0) {
        return sound;
    }
    sound.isGiven = true;
    sound.name = number > 0 && static_cast<size_t>(number) < sounds.entries.size() ? sounds.entries[static_cast<size_t>(number)].c_str() : nullptr;
    sound.pitch = static_cast<float>(pitch) / OCTAVE;
    sound.volume = static_cast<float>(volume) / 256.0f;
    return sound;
}

}  // namespace linked

extern "C" int portCharPackSound(const char* name) { return name != nullptr ? linked::FindSound(name) : 0; }

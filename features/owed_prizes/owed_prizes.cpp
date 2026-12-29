#include "owed_prizes.h"

#include <stdio.h>
#include <stdlib.h>

#include <sstream>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "encore/borrowed_file.h"
#include "encore/restart.h"
#include "encore/tools.h"
#include "framework/mode.h"
#include "port/playmodes.h"
#include "save_states/state.h"
#include "shared/save_files.h"
#include "shared/shared.h"

namespace pce {
namespace owed_prizes {
namespace {

typedef bool (*Lost)(int amount, unsigned bits, bool isSameFile);

struct Known {
    std::string name;
    Lost lost;
};
std::vector<Known>& GetKinds() {
    static std::vector<Known> s_Kinds;
    return s_Kinds;
}

/** Given, and in no save yet. The file has the mark too (a record of its own), so one without it never got the prize. */
struct Owed {
    std::string name;
    int mark = 0;  // 0: not given yet, a mode still has the file
    int slot = 0;
    int amount = 0;
    unsigned bits = 0;
};

std::filesystem::path GetPath() { return shared::GetSaveFolder() / "owed_prizes.txt"; }

std::vector<Owed>& GetOwed() {
    static std::vector<Owed>* const s_Owed = [] {
        std::vector<Owed>* const all = new std::vector<Owed>;
        for (const std::string& line : shared::ReadLines(GetPath())) {
            std::istringstream words(line);
            Owed owed;
            if (words >> owed.name >> owed.mark >> owed.slot >> owed.amount >> owed.bits) {
                all->push_back(owed);
            }
        }
        return all;
    }();
    return *s_Owed;
}

void Write() {
    std::vector<std::string> lines;
    for (const Owed& owed : GetOwed()) {
        if (owed.mark != 0) {
            lines.push_back(owed.name + " " + std::to_string(owed.mark) + " " + std::to_string(owed.slot) + " " + std::to_string(owed.amount) + " " +
                            std::to_string(owed.bits));
        }
    }
    shared::WriteLines(GetPath(), lines);
}

std::string GetRecordName(const Owed& owed) { return "OWED_" + owed.name; }

/** The pouch is the player's own file's, and no mode, level, chapter or replay has it. */
bool IsFilePlayed() {
    return shared::IsInGame() && !features::IsModeOn() && !pce_KeepsFile() && portChapterActive() == 0 && pce_IsReplayOff() && !states::IsLoading() &&
           shared::GetSlot() < 4;
}

/** True: it is dealt with. */
bool TakeBack(const Owed& owed, bool isSameFile) {
    for (const Known& kind : GetKinds()) {
        if (kind.name == owed.name) {
            return kind.lost(owed.amount, owed.bits, isSameFile);
        }
    }
    return true;
}

void Give(Owed* owed) {
    owed->mark = 1 + adventure::Random(0x7ffffffe);
    owed->slot = shared::GetSlot();
    // What went before and no save has yet stands under the new mark too.
    std::vector<Owed>& all = GetOwed();
    for (Owed& other : all) {
        if (&other != owed && other.name == owed->name && other.mark != 0 && adventure::GetRecord(GetRecordName(other).c_str()) == other.mark) {
            owed->amount += other.amount;
            owed->bits |= other.bits;
            other.name.clear();
        }
    }
    adventure::SetRecord(GetRecordName(*owed).c_str(), owed->mark);
    fprintf(stderr, "[owed] %s: %d, %x, until the file is saved\n", owed->name.c_str(), owed->amount, owed->bits);
}

void Clear() {
    std::vector<Owed>& all = GetOwed();
    for (size_t i = all.size(); i-- > 0;) {
        if (all[i].name.empty()) {
            all.erase(all.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    Write();
}

shared::EachFrame s_Frame([] {
    if (GetOwed().empty()) {
        return;
    }
    bool isChanged = false;
    const bool isPlayed = IsFilePlayed();
    if (!isPlayed && shared::IsInGame()) {
        return;
    }
    for (size_t i = 0; i < GetOwed().size(); i++) {
        const Owed owed = GetOwed()[i];
        if (owed.name.empty()) {
            continue;
        }
        if (owed.mark == 0) {
            if (isPlayed) {
                Give(&GetOwed()[i]);
            } else {  // the mode ended on the title screen, and what it had for the file with it
                GetOwed()[i].name.clear();
                TakeBack(owed, false);
            }
            isChanged = true;
        } else if (isPlayed && shared::IsFieldFree() && adventure::GetRecord(GetRecordName(owed).c_str()) != owed.mark) {
            GetOwed()[i].name.clear();
            if (TakeBack(owed, shared::GetSlot() == owed.slot)) {
                fprintf(stderr, "[owed] %s: the file never got it\n", owed.name.c_str());
                isChanged = true;
            } else {
                GetOwed()[i].name = owed.name;
            }
        }
    }
    if (isChanged) {
        Clear();
    }
});

shared::WhenSaved s_WhenSaved([](int, const std::string&) {
    bool isChanged = false;
    for (Owed& owed : GetOwed()) {
        if (owed.mark != 0 && adventure::GetRecord(GetRecordName(owed).c_str()) == owed.mark) {
            fprintf(stderr, "[owed] %s: a save has it\n", owed.name.c_str());
            owed.name.clear();
            isChanged = true;
        }
    }
    if (isChanged) {
        Clear();
    }
});

}  // namespace

Kind::Kind(const char* name, Lost lost) { GetKinds().push_back({name, lost}); }

void Pay(const char* name, int amount, unsigned bits) {
    if (amount != 0 || bits != 0) {
        Owed owed;
        owed.name = name;
        owed.amount = amount;
        owed.bits = bits;
        GetOwed().push_back(owed);
    }
}

}  // namespace owed_prizes
}  // namespace pce

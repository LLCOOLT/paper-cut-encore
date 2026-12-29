// The tracker of Star Pieces and Shine Sprites. Each has a flag of its own in the file, and the data of the room that holds
// it names the flag, whether it lies about, hangs in the air, is under a panel or in someone's hands.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "fs/elf_file.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/menu_text.h"
#include "shared/shared.h"
#include "wld/fld/manager.h"
#include "wld/res/res.h"
#include "wld/res/res_script.h"

namespace {

using namespace pce;

const int STAR_PIECES = 100;
const int SHINE_SPRITES = 42;
const char STAR_PIECE[] = "GSWF_STARPIECE_";
const char SHINE_SPRITE[] = "GSWF_SHINE_";

struct Kind {
    const char* prefix;
    int number;                      // in the whole game
    std::vector<std::string> flags;  // of those in this room
};
Kind s_Kinds[] = {{STAR_PIECE, STAR_PIECES, {}}, {SHINE_SPRITE, SHINE_SPRITES, {}}};
std::string s_Room;  // the room s_Kinds is about

/** Adds the flags that a data file of the room names, each once. */
void Search(const wld::res::ResElf* data) {
    const fs::ElfFile* file = data != nullptr ? data->m_File : nullptr;
    if (file == nullptr || file->getData() == nullptr) {
        return;
    }
    const char* begin = reinterpret_cast<const char*>(file->getData());
    const char* end = begin + file->getSize();
    for (Kind& kind : s_Kinds) {
        const size_t length = strlen(kind.prefix);
        for (const char* at = begin;; at++) {
            at = std::search(at, end, kind.prefix, kind.prefix + length);
            if (end - at < static_cast<ptrdiff_t>(length + 3)) {
                break;
            }
            // Two digits and the end of the text.
            if (at[length + 2] == '\0') {
                const std::string flag = at;
                if (std::find(kind.flags.begin(), kind.flags.end(), flag) == kind.flags.end()) {
                    kind.flags.push_back(flag);
                }
            }
        }
    }
}

void LookAtRoom() {
    if (s_Room == pouch::g_PouchData->mapName) {
        return;
    }
    s_Room = pouch::g_PouchData->mapName;
    for (Kind& kind : s_Kinds) {
        kind.flags.clear();
    }
    const wld::fld::Manager* field = wld::fld::g_Manager;
    for (const auto& data : field->m_MobjElfs) {
        Search(data.get());
    }
    Search(field->m_AobjElf.get());
    Search(field->m_ItemElf.get());
}

int CountFound(const Kind& kind) {
    return static_cast<int>(std::count_if(kind.flags.begin(), kind.flags.end(),
                                          [](const std::string& flag) { return pouch::g_Switch->getGswf(flag.c_str()); }));
}

int CountAllFound(const Kind& kind) {
    int count = 0;
    for (int i = 0; i < kind.number; i++) {
        char flag[32];
        snprintf(flag, sizeof(flag), "%s%02d", kind.prefix, i);
        count += pouch::g_Switch->getGswf(flag);
    }
    return count;
}

hud::Updater s_Updater([] {
    if (!hud::IsInGame()) {
        s_Room.clear();
    } else if (hud::IsFieldFree()) {
        LookAtRoom();  // its data is loaded for certain once Mario can walk
    }
});

features::OnButton s_Here("finds.here", [] {
    const Kind& pieces = s_Kinds[0];
    const Kind& sprites = s_Kinds[1];
    std::u16string text =
        pieces.flags.empty() && sprites.flags.empty()
            ? shared::GetText("FINDS_ROOM_NONE")
            : shared::GetText("FINDS_ROOM", {hud::ToText(CountFound(pieces)), hud::ToText(static_cast<s32>(pieces.flags.size())),
                                             hud::ToText(CountFound(sprites)), hud::ToText(static_cast<s32>(sprites.flags.size()))});
    text += u"\n" + shared::GetText("FINDS_ALL", {hud::ToText(CountAllFound(pieces)), hud::ToText(pieces.number),
                                                    hud::ToText(CountAllFound(sprites)), hud::ToText(sprites.number)});
    shared::OpenMenuText(text);
});

hud::Painter s_Painter([](hud::Canvas& canvas) {
    const s32 corner = pce_GetOption("finds.tracker");
    if (corner == 0 || !hud::IsFieldFree() || s_Room != pouch::g_PouchData->mapName ||
        (s_Kinds[0].flags.empty() && s_Kinds[1].flags.empty())) {
        return;
    }
    const f32 width = 150.0f, height = 56.0f, edge = 50.0f;
    f32 y = corner <= 2 ? edge + 90.0f : hud::HEIGHT - edge - height;  // below the status bar at the top
    const f32 x = corner % 2 != 0 ? edge : hud::WIDTH - edge - width;
    for (int i = 0; i < 2; i++) {
        const Kind& kind = s_Kinds[i];
        if (kind.flags.empty()) {
            continue;
        }
        const int found = CountFound(kind);
        const int all = static_cast<int>(kind.flags.size());
        canvas.box(x, y, width, height, 16.0f, hud::DARK);
        canvas.star(x + 32.0f, y + height / 2, i == 0 ? 15.0f : 20.0f, i == 0 ? hud::BLUE : hud::YELLOW);
        canvas.text(x + 62.0f, y + 10.0f, hud::ToText(found) + u"/" + hud::ToText(all),
                    {.size = 32, .color = found == all ? hud::YELLOW : hud::WHITE});
        y += corner <= 2 ? height + 8.0f : -height - 8.0f;
    }
});

}  // namespace

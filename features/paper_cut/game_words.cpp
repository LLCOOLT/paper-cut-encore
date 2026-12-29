// The few functions of the GameCube game itself that Paper Cut's shared files call by name: where the game is, a text by its
// tag, a number by its name in a script.
#include <algorithm>
#include <map>
#include <string>

#include "framework/kit.h"
#include "hud/hud.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"

using namespace pce;

extern "C" {

int seqGetSeq(void) {
    enum { SEQ_TITLE = 1, SEQ_GAME = 2, SEQ_BATTLE = 4 };
    return !features::IsInGame() ? SEQ_TITLE : tools::IsInBattle() ? SEQ_BATTLE : SEQ_GAME;
}

/** The text stays: each tag is read once in a language. */
const char* msgSearch(const char* tag) {
    static std::map<std::string, std::string> s_Texts;
    std::string& text = s_Texts[tag];
    text = shared::ToUtf8(hud::GetGameText(tag));
    return text.c_str();
}

// This game's pictures are freed by the game and the host themselves; there is no store of Aurora's to empty.
void AuroraFlushStaticTextureCaches(void) {}
void AuroraTrimPipelines(void) {}
void AuroraReduceGpuMemory(void) {}
unsigned AuroraOutOfMemoryCount(void) { return 0; }

}  // extern "C"

namespace port_evt {

/** The map editor's files may say "ITEM_MUSHROOM" or "GSWF_..." instead of a number. */
bool constantValue(const std::string& name, long long& value) {
    struct Name {
        const char* name;
        int number;
    };
    static const Name s_Names[] = {
#include "gc_names.inc"
    };
    const Name* const end = s_Names + sizeof(s_Names) / sizeof(s_Names[0]);
    const Name* const found = std::lower_bound(s_Names, end, name, [](const Name& one, const std::string& wanted) { return wanted.compare(one.name) > 0; });
    if (found == end || name != found->name) {
        return false;
    }
    value = found->number;
    return true;
}

}  // namespace port_evt

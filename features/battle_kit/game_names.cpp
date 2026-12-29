// The bosses' and the Glitz Pit teams' names as the game says them, in its language, in the place of the texts of texts/en.txt.
#include "game_names.h"

#include <map>

#include "framework/kit.h"
#include "framework/package.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "hud/hud.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message_file.h"
#include "script/game.h"
#include "text_packs/text_packs.h"

namespace pce {
namespace kit {
namespace {

/** The text without the tags that colour it or let it wait. */
std::u16string Strip(const u16* text, size_t count) {
    std::u16string plain;
    for (size_t i = 0; i < count && text[i] != 0; i++) {
        if (text[i] == LMS_CHAR_TAG && i + 3 < count) {
            i += 3 + text[i + 3] / sizeof(u16);
        } else if (text[i] == LMS_CHAR_TAG_END) {
            i += 2;
        } else {
            plain.push_back(static_cast<char16_t>(text[i]));
        }
    }
    return plain;
}

const struct {
    const char* id;    // "BATTLE_KIT_BOSS_" and this
    const char* unit;  // "btl_un_" and this
    const char* more;  // of the game's texts, or null
    const char* join;  // what stands between the two and behind them
    const char* end;
} BOSS_NAMES[] = {
    {"CRUMP", "kanbu1", nullptr, "", ""},
    {"BLOOPER", "gesso", nullptr, "", ""},
    {"GOLD_FUZZY", "gold_chorobon", nullptr, "", ""},
    {"HOOKTAIL", "gonbaba", nullptr, "", ""},
    {"MAGNUS", "magnum_battender", nullptr, "", ""},
    {"GRUBBA", "macho_gance", nullptr, "", ""},
    {"DOOPLISS", "rampell", nullptr, "", ""},
    {"CORTEZ", "cortez", nullptr, "", ""},
    {"CRUMP_SHIP", "kanbu3", "menu_monosiri_muj", " (", ")"},
    {"SMORG", "moamoa", nullptr, "", ""},
    {"MAGNUS_2", "magnum_battender_mkii", nullptr, "", ""},
    {"GLOOMTAIL", "bunbaba", nullptr, "", ""},
    {"GRODUS", "batten_leader", nullptr, "", ""},
    {"BOWSER", "koopa", "btl_un_kamec_obaba", " & ", ""},
    {"QUEEN", "shadow_queen", nullptr, "", ""},
    {"RAWK_HAWK", "champion", nullptr, "", ""},
    {"BONETAIL", "zonbaba", nullptr, "", ""},
    {"WHACKA", "koburon", nullptr, "", ""},
    {"PRINCE_MUSH", "prince_mash", nullptr, "", ""},
};

void TakeNames() {
    for (const auto& boss : BOSS_NAMES) {
        std::u16string name = hud::GetGameText((std::string("btl_un_") + boss.unit).c_str());
        const std::u16string more = boss.more != nullptr ? hud::GetGameText(boss.more) : std::u16string();
        if (name.empty() || (boss.more != nullptr && more.empty())) {
            continue;
        }
        if (boss.more != nullptr) {
            name += features::ToWide(boss.join) + more + features::ToWide(boss.end);
        }
        features::SetText(std::string("BATTLE_KIT_BOSS_") + boss.id, name);
    }
    for (int team = 0; team <= 22; team++) {
        if (team == 20) {
            continue;  // Mario himself
        }
        char label[32];
        snprintf(label, sizeof(label), "stg3_tou_sensyu_%02d", team);
        const std::u16string name = GetAreaText("tou", label);
        if (!name.empty()) {
            const std::string id = team == 0 ? "CHAMPION" : team == 21 ? "WINGS" : team == 22 ? "DESTRUCTORS" : std::to_string(team);
            features::SetText("BATTLE_KIT_TEAM_" + id, name);
        }
    }
}

// The feature's texts are read again now and then (another language, another file), and then these too.
const std::u16string* s_Taken = nullptr;
features::EachFrame s_Frame([] {
    const char SIGN[] = "BATTLE_KIT_BOSS_BLOOPER";
    if (hud::IsInGame() && features::FindText(SIGN) != s_Taken) {
        TakeNames();
        s_Taken = features::FindText(SIGN);
    }
});

}  // namespace

std::u16string GetAreaText(const char* file, const char* label) {
    static s32 s_Language = -1;
    static std::map<std::string, msg::MessageFile*> s_Files;
    if (s_Language != static_cast<s32>(sys::g_Language)) {
        for (const auto& entry : s_Files) {
            if (entry.second != nullptr) {
                entry.second->m_Manager->release(entry.second);
            }
        }
        s_Files.clear();
        s_Language = static_cast<s32>(sys::g_Language);
    }
    if (s_Files.count(file) == 0) {
        const std::string path = text_packs::GetMessageFolder() + "/" + file + ".msbt";
        s_Files[file] = fs::g_Manager->exists(path.c_str()) ? fs::g_Manager->openNow<msg::MessageFile>(path.c_str(), &fs::g_Memory) : nullptr;
    }
    const msg::MessageFile* const found = s_Files[file];
    if (found == nullptr || found->m_Binary == nullptr) {
        return std::u16string();
    }
    const s32 index = LMS_GetTextIndexByLabel(found->m_Binary, label);
    return index >= 0 ? Strip(static_cast<const u16*>(LMS_GetTextByLabel(found->m_Binary, label)), LMS_GetTextSize(found->m_Binary, index) / sizeof(u16))
                      : std::u16string();
}

}  // namespace kit
}  // namespace pce

// A name on a plate at each speech balloon.
#include "who_speaks.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/feature_events.h"
#include "encore/features.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/linked_fights.h"
#include "paper_cut/linked_members.h"
#include "people.h"
#include "port/discover.h"
#include "port/luigi.h"
#include "port/members.h"
#include "port/play_as_text.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

static const pce::paper_cut::Setting s_NamesSetting("who_speaks");
static const pce::paper_cut::Setting s_TagSetting("who_speaks_tag");

using pce::hud::GetGameText;
using pce::hud::GetText;

namespace {

/**
 * The kinds of people by the voice their messages have ("SE_SYS_MSG_" and one of these), which is the same for all of a
 * kind: the longer ones first. The names are the game's own where it has one, else those of texts/en.txt. Null for those who
 * have no name that fits all with that voice. Whose own name the player knows is in people.cpp.
 */
const char* const VOICE = "SE_SYS_MSG_";
const struct {
    const char* voice;
    const char* label;
} s_People[] = {
    {"KNPKSH", "WHO_SPEAKS_NAME_TOAD"},
    {"NOKTGA", "btl_un_togenoko_ace"},
    {"GBBBK", nullptr},
    {"GBNSM", "btl_un_macho_gance"},
    {"KMKBB", "btl_un_kamec_obaba"},
    {"KNPKW_B", nullptr},
    {"KNPCH", "WHO_SPEAKS_NAME_PRINCE_MUSH"},
    {"KNPKW", "WHO_SPEAKS_NAME_JOLENE"},
    {"PCHBK", nullptr},
    {"TRSAT", "btl_un_atmic_teresa"},
    {"BOMB", "btl_un_bomhei"},
    {"CLDA", "btl_un_clauda"},
    {"CRTZ", "btl_un_cortez"},
    {"GBBZ", "btl_un_zonbaba"},
    {"GBNG", "WHO_SPEAKS_NAME_GRUBBA"},
    {"GDNN", "btl_un_gundan_zako"},
    {"KNPN", "WHO_SPEAKS_NAME_ZESS_T"},
    {"METT", nullptr},
    {"PNIG", "WHO_SPEAKS_NAME_PUNIO"},
    {"YOSB", nullptr},
    {"BOM", "btl_un_bomhei"},
    {"BRD", "btl_un_borodo"},
    {"BTT", "WHO_SPEAKS_NAME_CHARLIETON"},
    {"BRS", "btl_un_hammer_bros"},
    {"BSA", "btl_un_basabasa"},
    {"CBN", "btl_un_chorobon"},
    {"CBR", "WHO_SPEAKS_NAME_WHACKA"},
    {"DAL", "WHO_SPEAKS_NAME_MERLON"},
    {"DOP", nullptr},
    {"GBB", "btl_un_gonbaba"},
    {"GES", "btl_un_gesso"},
    {"GHK", "btl_un_champion"},
    {"HAN", "btl_un_hannya"},
    {"JGM", "btl_un_jyugem"},
    {"KAG", nullptr},
    {"KMK", "btl_un_kamec"},
    {"KNP", "WHO_SPEAKS_NAME_TOAD"},
    {"KPA", "btl_un_koopa"},
    {"KRN", "btl_un_honenoko"},
    {"KUR", "btl_un_kuriboo"},
    {"LUG", "WHO_SPEAKS_NAME_LUIGI"},
    {"MOT", "WHO_SPEAKS_NAME_PIANTA"},
    {"MRK", "WHO_SPEAKS_NAME_FLAVIO"},
    {"NOK", "btl_un_nokonoko"},
    {"PCH", "WHO_SPEAKS_NAME_PEACH"},
    {"PNI", "WHO_SPEAKS_NAME_PUNI"},
    {"RPL", nullptr},
    {"RPT", "WHO_SPEAKS_NAME_REPORTER"},
    {"SNB", "btl_un_sambo"},
    {"TGD", "btl_un_togedaruma"},
    {"TRS", "btl_un_teresa"},
    {"WAN", "btl_un_wanwan"},
    {"YOS", "btl_un_yoshi"},
};

/** The name of Mario, Peach or Bowser out of the feature's own texts, as the game's texts say it while somebody is played for Mario. */
std::u16string GetHeroText(const char* label) {
    const std::u16string name = GetText(label);
    const int pick = portPlayAsText();
    if (pick <= PORT_PLAY_AS_MARIO) {
        return name;
    }
    const std::string text = pce::shared::ToUtf8(name);
    std::vector<char> out(text.size() * 2 + 64);
    portPlayAsSwapTextIn(text.c_str(), out.data(), pick, PORT_TEXT_UTF8, portPlayAsGameTextLang());
    return pce::features::ToWide(out.data());
}

std::u16string GetUnitName(wld::btl::unit::BTLUNIT* unit) {
    if (unit->m_Kind == "UNITKIND_MARIO") {
        return GetHeroText("WHO_SPEAKS_NAME_MARIO");
    }
    // Doopliss in Mario's body: whom he passes as, or the tag would give him away.
    if (unit->m_Kind == "UNITKIND_ENEMY_FAKER_MARIO_GRA" || unit->m_Kind == "UNITKIND_ENEMY_FAKER_MARIO") {
        return GetHeroText("WHO_SPEAKS_NAME_MARIO");
    }
    const wld::btl::unit::UNITPARTS* part = unit->findBodyParts();
    const char* label = unit->m_Kind == "UNITKIND_PARTY_YOSHI" ? pouch::g_PouchData->getYoshiName()
                        : part != nullptr ? part->m_Name : nullptr;
    return label != nullptr ? GetGameText(label) : u"";
}

}  // namespace

namespace {

/** Whether he comes from a linked game or is a friend of Luigi's, and his name: his voice or figure would say "Toad" or "Blooper". */
bool GetLinkedName(const wld::fld::npc::Npc& person, std::u16string* name) {
    // Luigi's friends stand in Rogueport in any game, each with a figure of their own.
    static const char* const FRIENDS[] = {"キック", "チェリー", "トルク", "ラクガン", "ス・クリーミ"};
    const char* const model = person.m_Data != nullptr ? person.m_Data->model : nullptr;
    for (int i = 0; model != nullptr && i < 5; i++) {
        if (strcmp(model, FRIENDS[i]) == 0) {
            *name = pce::features::ToWide(linked::GetName(PORT_MEMBER_LUIGI_FIRST + i));
            return true;
        }
    }
    const char* const npc = person.m_Name;
    static const struct {
        const char* start;
        int first;  // the member with the number 1; 0: a fight's place
    } STARTS[] = {{"linked_npc_", PORT_MEMBER_PM64_FIRST}, {"luigi_waits_", PORT_MEMBER_LUIGI_FIRST}, {"linked_boss_", 0}};
    static const char* const DOJO[] = {"linked_dojo_chan", "linked_dojo_lee", "linked_dojo_master"};
    for (int i = 0; npc != nullptr && i < 3; i++) {
        if (strcmp(npc, DOJO[i]) == 0) {
            *name = pce::features::ToWide(linked::fights::GetName(linked::fights::FIGHT_DOJO + i));
            return true;
        }
    }
    for (const auto& one : STARTS) {
        if (npc == nullptr || strncmp(npc, one.start, strlen(one.start)) != 0) {
            continue;
        }
        const int number = atoi(npc + strlen(one.start));
        *name = pce::features::ToWide(one.first != 0 ? linked::GetName(one.first + number - 1)
                                                     : linked::fights::GetName(linked::GetPlaceFight(number)));
        return true;
    }
    return false;
}

}  // namespace

std::u16string who_speaks::GetNpcName(const wld::fld::npc::Npc& npc) {
    std::u16string linked;
    if (GetLinkedName(npc, &linked)) {
        return linked;
    }
    const std::u16string own = who_speaks::GetOwnName(npc);
    if (!own.empty()) {
        return own;
    }
    const char* voice = npc.m_Data != nullptr ? npc.m_Data->voiceSE : nullptr;
    if (voice == nullptr || strncmp(voice, VOICE, strlen(VOICE)) != 0) {
        return u"";
    }
    voice += strlen(VOICE);
    for (const auto& entry : s_People) {
        if (strncmp(voice, entry.voice, strlen(entry.voice)) == 0) {
            return entry.label != nullptr ? who_speaks::GetAnyText(entry.label) : u"";
        }
    }
    return u"";
}

namespace {

/** The name of a character on the field, by which of the lists it is in. */
std::u16string GetChrName(const wld::chr::Chr* speaker) {
    if (wld::fld::player::g_Manager != nullptr) {
        for (const wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
            if (&chr == speaker) {
                // Peach and Bowser have parts of the story of their own.
                static const char* const LABELS[] = {"WHO_SPEAKS_NAME_MARIO", "WHO_SPEAKS_NAME_PEACH", "WHO_SPEAKS_NAME_BOWSER"};
                return GetHeroText(LABELS[std::min<s32>(pouch::g_PouchData->side, 2)]);
            }
        }
    }
    if (wld::fld::party::g_Manager != nullptr) {
        for (const wld::fld::party::Party* party : wld::fld::party::g_Manager->m_PartyList) {
            if (party == speaker) {
                const s32 id = party->m_PartyMemberType;
                const char* label = id > 0 && id < pouch::PARTY_COUNT ? pouch::g_PouchData->getPartyName(id) : nullptr;
                return label != nullptr ? GetGameText(label) : u"";
            }
        }
    }
    if (wld::fld::npc::g_Manager != nullptr) {
        for (const wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            if (&chr == speaker) {
                return who_speaks::GetNpcName(static_cast<const wld::fld::npc::Npc&>(chr));
            }
        }
    }
    return u"";
}

/** A light colour of the name's own. */
pce::hud::Color GetColor(const std::u16string& name) {
    static const pce::hud::Color COLORS[] = {0xffd8d8f0, 0xd8e8fff0, 0xd8ffdcf0, 0xfff0c8f0,
                                             0xecd8fff0, 0xc8f4f4f0, 0xffdcf0f0, 0xe4ecd0f0};
    u32 hash = 2166136261u;
    for (const char16_t letter : name) {
        hash = (hash ^ letter) * 16777619u;
    }
    return COLORS[hash % 8];
}

}  // namespace

std::u16string who_speaks::GetSpeakerName(msg::Message& message) {
    if (message.m_Toge.m_TargetType == msg::Message::TARGET_UNIT) {
        wld::btl::unit::BTLUNIT* unit = message.m_Toge.m_TargetUnit.get();
        return unit != nullptr ? GetUnitName(unit) : u"";
    }
    if (message.m_Toge.m_TargetType == msg::Message::TARGET_CHR) {
        const wld::chr::Chr* chr = message.m_Toge.m_TargetChr.get();
        return chr != nullptr ? GetChrName(chr) : u"";
    }
    return u"";
}

namespace {

const s32 NAMES_AND_COLOURS = 2;  // the place of "colours" in options.txt
enum { TAG_TOP_LEFT, TAG_TOP_RIGHT, TAG_BOTTOM_LEFT, TAG_BOTTOM_RIGHT };

pce::hud::Painter s_Painter([](pce::hud::Canvas& canvas) {
    const s32 choice = s_NamesSetting.Get();
    if (choice == 0 || !pce::hud::IsInGame() || msg::g_Manager == nullptr) {
        return;
    }
    for (msg::Message& message : msg::g_Manager->m_Messages) {
        if (message.m_State <= msg::Message::STATE_OPEN_WAIT || message.m_State == msg::Message::STATE_CLOSE ||
            message.m_State == msg::Message::STATE_CLOSE_WAIT || message.m_State == msg::Message::STATE_FINISH ||
            message.isSmallTalk()) {
            continue;
        }
        const std::u16string name = who_speaks::GetSpeakerName(message);
        if (name.empty()) {
            continue;
        }
        static bool s_IsTold = false;
        if (!s_IsTold) {
            s_IsTold = true;
            portDiscoverUsed("who_speaks");
        }
        // The window's place counts from the middle of the screen, up. How far its corners are from it is an estimate from
        // the balloon's usual size.
        f32 scale = 1.0f;
        math::Vec3 place = message.m_Pos;
        pce_EnlargeWindow(message, &scale, &place);
        const s32 corner = s_TagSetting.Get();
        bool isRight = corner == TAG_TOP_RIGHT || corner == TAG_BOTTOM_RIGHT;
        const bool isBelow = corner == TAG_BOTTOM_LEFT || corner == TAG_BOTTOM_RIGHT;
        // The tail comes out of one of the sides, to the left or to the right of its middle: the tag goes to the other half.
        const msg::Toge& tail = message.m_Toge;
        if (tail.m_Visible && tail.m_ShownDir == (isBelow ? msg::Toge::DIR_DOWN : msg::Toge::DIR_UP) && tail.m_DirSign != 0 &&
            isRight == (tail.m_DirSign > 0)) {
            isRight = !isRight;
        }
        const f32 x = pce::hud::WIDTH / 2 + place.get_x() + (isRight ? 480.0f : -480.0f) * scale;
        const f32 y = pce::hud::HEIGHT / 2 - place.get_y() + (isBelow ? 135.0f : -185.0f) * scale;
        canvas.plate(x, y, name, {.size = 34.0f, .color = pce::hud::INK, .align = isRight ? pce::hud::ALIGN_RIGHT : pce::hud::ALIGN_LEFT},
                     choice == NAMES_AND_COLOURS ? GetColor(name) : pce::hud::PAPER);
    }
});

}  // namespace

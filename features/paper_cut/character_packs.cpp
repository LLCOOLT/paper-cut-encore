// Character packs (docs/CHARACTER_PACKS.md of Paper Cut): looks made by players for Mario, Luigi, Peach, Bowser or a partner, from
// the mods folder. Paper Cut's code reads and checks them (extern/paper_cut/src/common/char_pack_pc.c), and poses their models,
// which are made for the GameCube game; here they stand as paper in the character's place (linked_figure.h). A pack only looks:
// its base decides how the character plays.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "character_packs.h"
#include "framework/kit.h"
#include "linked_face_icon.h"
#include "linked_figure.h"
#include "linked_mario.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "linked_sprite.h"
#include "mods/mods.h"
#include "port/char_pack.h"
#include "port/costume.h"
#include "port/mods.h"
#include "port/play_as_picks.h"
#include "port/png_read.h"
#include "pouch/pouch.h"
#include "wardrobe/stage.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/chr/chr.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace linked {
namespace {

using namespace pce;

/** The motions of the GameCube Mario that are the same in battle as on the field. */
const char* const SAME_IN_BATTLE[] = {
    "M_S_3", "M_W_1", "M_R_1", "M_J_1B", "M_J_1C", "M_H_6", "M_H_6A", "M_H_6B", "M_B_1", "M_B_2",
    "M_D_1", "M_D_2", "M_I_1", "M_I_2",  "M_X_1",  "M_U_2", "M_C_2",  "M_B_3",  "M_V_2", "M_N_7",
};
bool IsSameInBattle(const char* motion) {
    return motion != nullptr &&
           std::any_of(std::begin(SAME_IN_BATTLE), std::end(SAME_IN_BATTLE), [motion](const char* known) { return strcmp(known, motion) == 0; });
}

/** The pack's models, as its character.txt names them; the second one, seen from behind, is often missing. */
struct Models {
    std::string front, back;
};
const Models& GetModels(int pack) {
    static std::vector<Models>& s_Models = *new std::vector<Models>(PORT_CHAR_PACKS_MAX);
    static std::vector<bool>& s_IsRead = *new std::vector<bool>(PORT_CHAR_PACKS_MAX);
    Models& models = s_Models[static_cast<size_t>(pack)];
    if (!s_IsRead[static_cast<size_t>(pack)]) {
        s_IsRead[static_cast<size_t>(pack)] = true;
        size_t size = 0;
        void* const data = portCharPackRead(pack, "character.txt", 64 << 10, &size);
        const std::string text(static_cast<const char*>(data != nullptr ? data : ""), data != nullptr ? size : 0);
        free(data);
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find_first_of("\r\n", at), text.size()), equals = text.find('=', at);
            if (equals < end) {
                const auto trim = [](std::string part) {
                    const size_t first = part.find_first_not_of(" \t"), last = part.find_last_not_of(" \t");
                    return first == std::string::npos ? std::string() : part.substr(first, last - first + 1);
                };
                const std::string key = trim(text.substr(at, equals - at)), value = trim(text.substr(equals + 1, end - equals - 1));
                if (key == "model") {
                    models.front = value;
                } else if (key == "back") {
                    models.back = value;
                }
            }
            at = end + 1;
        }
    }
    return models;
}

/** What the pack plays: in which of its models, and which of that one's motions. */
struct Part {
    Figure* figure = nullptr;
    int motion = -1;
};

bool IsSeenFromBehind(const std::string& motion) {
    return motion.size() > 4 && motion.back() == 'R' && motion[motion.size() - 2] != '_';
}

const char* GetPlain(const PortPickPlain& plain, const std::string& motion) {
    static const struct {
        const char* start;
        const char* PortPickPlain::*move;
    } KINDS[] = {
        {"M_Z_1", &PortPickPlain::idle},   {"M_W_", &PortPickPlain::walk},  {"M_R_", &PortPickPlain::run},    {"M_J_1A", &PortPickPlain::up},
        {"M_J_5A", &PortPickPlain::up},    {"M_A_3A", &PortPickPlain::up},  {"M_J_", &PortPickPlain::down},   {"M_A_", &PortPickPlain::down},
        {"M_Y_", &PortPickPlain::down},    {"M_D_", &PortPickPlain::hurt},  {"M_U_3", &PortPickPlain::hurt},  {"M_Z_", &PortPickPlain::hurt},
        {"M_I_2", &PortPickPlain::talk},   {"M_I_3", &PortPickPlain::talk}, {"M_N_B", &PortPickPlain::talk},  {"M_H_", &PortPickPlain::attack},
    };
    for (const auto& kind : KINDS) {
        const bool isWhole = kind.move == &PortPickPlain::idle;  // ("M_Z_10" is another kind)
        if (isWhole ? motion == kind.start || motion == std::string(kind.start) + "R" : motion.compare(0, strlen(kind.start), kind.start) == 0) {
            return plain.*kind.move;
        }
    }
    return plain.stand;
}

/** In Paper Cut's order: the motion of the same name, the one the pack names for it, a plain one; else nothing, and the base is seen. */
Part FindMotion(int pack, const PortPick& pick, std::string motion, bool isBattle) {
    const Models& models = GetModels(pack);
    Figure* const front = models.front.empty() ? nullptr : &Figure::GetPack(pack, models.front);
    Figure* const back = models.back.empty() || pick.frontOnly != 0 ? nullptr : &Figure::GetPack(pack, models.back);
    if (front == nullptr || !front->IsReady() || (back != nullptr && !back->IsReady())) {
        return {};
    }
    const bool isBehind = IsSeenFromBehind(motion);
    if (isBehind && pick.frontOnly != 0) {
        motion.pop_back();
    }
    if (isBehind && back != nullptr) {
        if (const int found = back->FindAnim(motion.c_str()); found >= 0) {
            return {back, found};
        }
    }
    int found = isBattle ? front->FindAnim((motion + "@b").c_str()) : -1;
    if (found < 0 && (!isBattle || IsSameInBattle(motion.c_str()))) {
        found = front->FindAnim(motion.c_str());
    }
    if (found >= 0) {
        return {front, found};
    }
    for (int i = 0; i < pick.mapCount; i++) {
        if (motion == pick.map[i].mario) {
            Figure* const figure = pick.map[i].back != 0 && back != nullptr ? back : front;
            return {figure, figure->FindAnim(pick.map[i].to)};
        }
    }
    if (pick.always != 0) {
        Figure* const figure = isBehind && back != nullptr ? back : front;
        const char* const plain = GetPlain(figure == back ? pick.rear : pick.front, motion);
        found = plain != nullptr ? figure->FindAnim(plain) : -1;
        return {figure, found >= 0 || pick.front.stand == nullptr ? found : figure->FindAnim(pick.front.stand)};
    }
    return {};
}

/** This game asks for many motions by the names that they had in the GameCube game; for the others there is a table. */
std::string GetAsked(const wld::chr::ModelCtrl& control, const char* start) {
    const std::string asked = control.m_AnimeNames.empty() ? "" : control.m_AnimeNames[0].c_str();
    return asked.compare(0, strlen(start), start) == 0 ? asked : "";
}

class Hero {
public:
    explicit Hero(bool isBattle) : m_Actor(isBattle), m_IsBattle(isBattle) {}

    void Update(wld::chr::ModelCtrl* control) {
        wld::base::Model* const model = control != nullptr ? control->m_Model.get() : nullptr;
        const int pack = model != nullptr ? GetWornPack(0) : -1;
        const PortPick* const pick = pack >= 0 ? portPick(portPlayAsLook()) : nullptr;
        if (pick == nullptr) {
            Leave();
            return;
        }
        std::string motion = GetAsked(*control, "M_");
        motion = motion.empty() ? GetPose(model, m_IsBattle) : motion;
        const Part part = FindMotion(pack, *pick, motion, m_IsBattle);
        View view;
        view.size = pick->scale;
        m_IsShown = true;
        m_Actor.Update(model, part.motion >= 0 ? part.figure : nullptr, part.motion, 1.0f, view);
    }

private:
    void Leave() {
        if (m_IsShown) {
            m_IsShown = false;
            m_Actor.Update(nullptr, nullptr, -1, 1.0f, View());
        }
    }

    Actor m_Actor;
    bool m_IsBattle, m_IsShown = false;
};

/** The letters that the partner's motions begin with there, and what each kind of doing is called after them. */
const char* const PARTNER_STARTS[] = {"", "PKR_", "PNK_", "", "PYS_", "PWD_", "PTR_", "PCH_"};
const char* const PARTNER_MOTIONS[] = {
    "S_1", "W_1", "R_1", "J_1A", "J_1B", "T_1", "D_1", "Y_1", "A_1", "Q_1", "D_3", "Z_1", "N_1", "X_1", "G_1", "Y_1", "I_1", "D_1",
};
static_assert(std::size(PARTNER_MOTIONS) == DOING_BURN + 1, "one for each");

class Friend {
public:
    explicit Friend(bool isBattle) : m_Actor(isBattle) {}

    /** `place`: the partner, 1 to 7, also where one from a linked game stands. */
    void Update(wld::chr::ModelCtrl* control, int place) {
        wld::base::Model* const model = control != nullptr ? control->m_Model.get() : nullptr;
        const int pack = model != nullptr && place > 0 ? GetWornPack(place) : -1;
        const std::string name = pack >= 0 ? GetModels(pack).front : "";
        Figure* const figure = !name.empty() ? &Figure::GetPack(pack, name) : nullptr;
        if (figure == nullptr || !figure->IsReady()) {
            if (m_IsShown) {
                m_IsShown = false;
                m_Actor.Update(nullptr, nullptr, -1, 1.0f, View());
            }
            return;
        }
        const std::string start = PARTNER_STARTS[place];
        std::string motion = start.empty() ? "" : GetAsked(*control, start.c_str());
        motion = motion.empty() ? start + PARTNER_MOTIONS[GetDoing(model)] : motion;
        int found = Find(figure, pack, motion);
        found = found >= 0 || GetDoing(model) != DOING_ACT ? found : Find(figure, pack, start + "A1_1");
        View view;
        view.size = portCharPackScale(pack) * GetFitting(figure, control);
        m_IsShown = true;
        m_Actor.Update(model, found >= 0 ? figure : nullptr, found, 1.0f, view);
    }

    /** Its motions are named as the partner's, with "PKR_" or without; where it has none of a name, a stand-in or the nearest it has. */
    static int Find(Figure* figure, int pack, const std::string& motion) {
        const size_t start = motion.find('_');
        const std::string plain = start == 3 ? motion.substr(4) : motion;
        const auto find = [figure, &motion, start](const std::string& name) {
            const int whole = start == 3 ? figure->FindAnim((motion.substr(0, 4) + name).c_str()) : -1;
            return whole >= 0 ? whole : figure->FindAnim(name.c_str());
        };
        int found = find(plain);
        for (const std::string& name : {motion, plain}) {
            const char* const other = found < 0 ? portCharPackStandIn(pack, name.c_str()) : nullptr;
            found = other != nullptr ? find(other) : found;
        }
        const size_t kind = plain.find('_');
        if (found < 0 && kind != std::string::npos) {
            const std::string nearest = plain.substr(0, kind) + "_1";
            found = find(nearest);
            found = found >= 0 ? found : find(nearest + "A");
        }
        return found >= 0 ? found : find("S_1");
    }

private:
    /** A partner's pack is as high as the partner. */
    static float GetFitting(Figure* figure, const wld::chr::ModelCtrl* control) {
        float bottom = 0.0f, top = 0.0f;
        figure->GetHeights(&bottom, &top);
        const float own = control->m_MotionSource != nullptr ? control->m_MotionSource->m_RenderHeight * 21.8f / 4.0f : 0.0f;
        const float fitting = own > 1.0f && top - bottom > 1.0f ? own / (top - bottom) : 1.0f;
        return fitting < 0.25f || fitting > 4.0f ? 1.0f : fitting;
    }

    Actor m_Actor;
    bool m_IsShown = false;
};

wld::chr::ModelCtrl* GetControl(wld::btl::unit::BTLUNIT* unit) {
    wld::btl::unit::UNITPARTS* const part = unit != nullptr ? unit->findBodyParts() : nullptr;
    wld::btl::unit::Model* const model = part != nullptr ? part->m_Model.get() : nullptr;
    return model != nullptr ? &model->m_ModelLoads : nullptr;
}

AfterWorld s_World([] {
    // (never deleted: the game may be gone first)
    static Hero &s_Hero = *new Hero(false), &s_Fighter = *new Hero(true);
    static Friend &s_Friend = *new Friend(false), &s_Ally = *new Friend(true);
    if (portCharPackCount() == 0) {
        return;
    }
    auto* const battle = wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active ? wld::btl::g_BattleWork : nullptr;
    s_Fighter.Update(battle != nullptr ? GetControl(battle->getMario()) : nullptr);
    wld::btl::unit::BTLUNIT* const ally = battle != nullptr ? battle->getParty() : nullptr;
    s_Ally.Update(GetControl(ally), ally != nullptr ? battle->getPartyId(ally->m_Kind) : 0);
    wld::fld::player::Player* const player = features::IsInGame() && battle == nullptr ? features::GetPlayer() : nullptr;
    const bool isMario = pouch::g_PouchData != nullptr && pouch::g_PouchData->side == pouch::SIDE_MARIO;
    s_Hero.Update(player != nullptr && isMario ? &player->m_ModelLoads : nullptr);
    wld::fld::party::Party* const party = player != nullptr ? player->m_Party : nullptr;
    s_Friend.Update(party != nullptr ? &party->m_ModelLoads : nullptr, party != nullptr ? party->m_PartyMemberType : 0);
});

/** The menus stand still for the world, so the one on the Wardrobe's stage has a frame of his own. */
features::EachFrame s_Stage([] {
    static Hero& s_Hero = *new Hero(false);
    static Friend& s_Friend = *new Friend(false);
    if (portCharPackCount() == 0) {
        return;
    }
    int who = wardrobe::STAGE_NOBODY;
    wld::chr::ModelCtrl* const control = wardrobe::GetControlOnStage(&who);
    s_Hero.Update(who == wardrobe::STAGE_PLAYER ? control : nullptr);
    s_Friend.Update(who > 0 && who < pouch::PARTY_COUNT ? control : nullptr, who);
});

}  // namespace

int GetWornPack(int place) {
    if (portCharPackCount() == 0) {
        return -1;
    }
    if (place == 0) {
        return portCostumeCurrent() == 0 ? portPlayAsPack() : -1;
    }
    const bool isOwn = place > 0 && place < static_cast<int>(std::size(PARTNER_STARTS)) && GetWorn(place) == place;
    const int skin = isOwn ? portSkinOf(place) : -1;
    return skin >= 0 ? portSkinPack(skin) : -1;
}

bool ReadPackFace(int pack, std::vector<uint8_t>* rgba) {
    size_t size = 0;
    void* const file = portCharPackRead(pack, "faces/hud.png", 1 << 20, &size);
    int width = 0, height = 0;
    uint8_t* pixels = nullptr;
    const bool isRead = file != nullptr && portPngRead(file, size, &width, &height, &pixels) != 0 && width > 0 && height > 0;
    if (isRead) {
        // Its longer side fills the icon. The edges mix by how much each pixel covers.
        rgba->assign(static_cast<size_t>(FACE_SIZE) * FACE_SIZE * 4, 0);
        const float step = static_cast<float>(std::max(width, height)) / FACE_SIZE;
        for (int y = 0; y < FACE_SIZE; y++) {
            for (int x = 0; x < FACE_SIZE; x++) {
                const float u = (x + 0.5f - FACE_SIZE * 0.5f) * step + width * 0.5f - 0.5f, v = (y + 0.5f - FACE_SIZE * 0.5f) * step + height * 0.5f - 0.5f;
                const int left = static_cast<int>(floorf(u)), top = static_cast<int>(floorf(v));
                float sum[4] = {};
                for (int i = 0; i < 4; i++) {
                    const int px = left + (i & 1), py = top + (i >> 1);
                    if (px >= 0 && py >= 0 && px < width && py < height) {
                        const uint8_t* const from = pixels + (static_cast<size_t>(py) * width + px) * 4;
                        const float share = ((i & 1) != 0 ? u - left : 1.0f - (u - left)) * ((i >> 1) != 0 ? v - top : 1.0f - (v - top)) * from[3];
                        for (int c = 0; c < 3; c++) {
                            sum[c] += from[c] * share;
                        }
                        sum[3] += share;
                    }
                }
                uint8_t* const to = &(*rgba)[(static_cast<size_t>(y) * FACE_SIZE + x) * 4];
                for (int c = 0; c < 3 && sum[3] > 0.0f; c++) {
                    to[c] = static_cast<uint8_t>(sum[c] / sum[3] + 0.5f);
                }
                to[3] = static_cast<uint8_t>(sum[3] + 0.5f);
            }
        }
    }
    free(pixels);
    free(file);
    return isRead;
}

std::shared_ptr<const Picture> GetPackMenuPicture(int pack, int place, bool isWalking, float frame) {
    Figure* figure = nullptr;
    int motion = -1;
    View view;
    if (place == 0) {
        const PortPick* const pick = portPick(portPlayAsLook());
        if (pick == nullptr) {
            return nullptr;
        }
        const Part part = FindMotion(pack, *pick, isWalking ? "M_W_1" : "M_S_1", false);
        figure = part.figure;
        motion = part.motion;
        view.size = pick->menuScale;
    } else if (!GetModels(pack).front.empty()) {
        figure = &Figure::GetPack(pack, GetModels(pack).front);
        motion = figure->IsReady() ? Friend::Find(figure, pack, std::string(PARTNER_STARTS[place]) + (isWalking ? "W_1" : "S_1")) : -1;
        view.size = portCharPackScale(pack);
    }
    if (figure == nullptr || motion < 0) {
        return nullptr;
    }
    const float length = figure->GetLength(motion);
    return figure->GetPicture(motion, length > 0.0f ? fmodf(frame, length) : 0.0f, view);
}

}  // namespace linked

/** A member of a zipped pack, in memory of the C library's, which the reader gives back. */
static void* ReadZipped(const char* zip, const char* member, size_t most, size_t* size) {
    std::vector<uint8_t> bytes;
    if (!portModsReadZip(zip, member, bytes) || bytes.empty() || bytes.size() > most) {
        return nullptr;
    }
    char* const copy = static_cast<char*>(malloc(bytes.size() + 1));  // (texts are read to a zero at their end)
    if (copy != nullptr) {
        memcpy(copy, bytes.data(), bytes.size());
        copy[bytes.size()] = '\0';
        *size = bytes.size();
    }
    return copy;
}

/** The name of a zip's member by its number, nullptr past the last. */
static const char* GetZippedName(const char* zip, int number) {
    static std::string s_Zip;
    static std::vector<std::pair<std::string, uint32_t>> s_Members;
    if (number == 0 || s_Zip != zip) {
        std::string why;
        s_Zip = zip;
        s_Members.clear();
        portModsZipList(s_Zip, s_Members, why);
    }
    return static_cast<size_t>(number) < s_Members.size() ? s_Members[number].first.c_str() : nullptr;
}

void pce::paper_cut::ReadCharacterPacks() {
    portCharPackSetZip(ReadZipped, GetZippedName);
    portCharPacksInit();
}

extern "C" {

const char* portCharPackCant(int) { return nullptr; }

int portPlayAsSameInBattle(const char* motion) { return linked::IsSameInBattle(motion) ? 1 : 0; }

}  // extern "C"

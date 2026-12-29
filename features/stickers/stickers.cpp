// Stickers: pictures of items and badges that the player has had, of his friends and of the enemies in his tattle log, stuck
// anywhere in the world.
//
// A sticker is an item of the game as it lies in a shop, which nobody can pick up, only without anything to bump into. The
// game clears all items when a map ends, so the stickers of a map are made again whenever they are missing.
//
// A sticker of a character is its paper model alone (wardrobe_costumes/figure.h), small, standing still and always turned to
// the camera. In the file its ITEM is "@" and the name of the model.
//
// They are chosen, stuck and peeled off on Paper Cut's Wardrobe page, which asks for them by port/costume.h.
//
// They belong to the save file but are not part of it: "stickers/file1.txt" in the save folder, one line for each:
//
//   MAP ITEM X Y Z
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "as/string.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "math/matrix.h"
#include "msg/manager.h"
#include "nn/util/util_MathTypes.h"
#include "port/costume.h"
#include "port/luigi.h"
#include "port/replay.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "shared/shared.h"
#include "ui/hud/monosiri.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/player/player.h"

using namespace pce::features;

namespace {

namespace item = wld::fld::item;
using wld::fld::data::ItemData;

const size_t MAP_MAX = 24;         // the most in one map, and in one file: Paper Cut's numbers
const size_t FILE_MAX = 400;
const float BEHIND = 0.5f;         // how far behind Mario, away from the camera
const int FRAMES_BETWEEN = 20;     // how often the map is looked at
const char NAME[] = "pce_sticker";  // the items' names begin with it

const float SMALL = 0.6f;          // the size of a character's sticker

/** A friend, by his number in the party, or 0 for Mario; his name, in English; and his model. Yoshi's depends on his colour. */
struct Friend {
    s32 party;
    const char* name;
    const char* file;
};
const Friend FRIENDS[] = {
    {0, "Mario", "MAR"},
    {pouch::PARTY_CHRISTINE, "Goombella", "KURS"},
    {pouch::PARTY_NOKOTARO, "Koops", "NOKT"},
    {pouch::PARTY_CLOUD, "Flurrie", "CLDA"},
    {pouch::PARTY_YOSHI, "Yoshi", nullptr},
    {pouch::PARTY_VIVIAN, "Vivian", "VVA"},
    {pouch::PARTY_BARREL, "Bobbery", "BOMB"},
    {pouch::PARTY_CHUCHULINA, "Ms. Mowz", "TYUR"},
};
const char* const YOSHIS[] = {"YOSB", "YOSBR", "YOSBB", "YOSBO", "YOSBP", "YOSBBL", "YOSBW"};

/** An enemy as the tattle log calls it, and its model. The bosses too big for a sticker are left out. */
struct Enemy {
    const char* kind;
    const char* file;
};
const Enemy ENEMIES[] = {
    {"KURIBOO", "KUR"}, {"PATAKURI", "KURPT"}, {"TOGEKURI", "KURTG"}, {"HYPER_KURIBOO", "KURH"}, {"HYPER_PATAKURI", "KURPTH"},
    {"HYPER_TOGEKURI", "KURTGH"}, {"YAMI_KURIBOO", "KURY"}, {"YAMI_PATAKURI", "KURPTY"}, {"YAMI_TOGEKURI", "KURTGY"},
    {"NOKONOKO", "NOKY"}, {"PATAPATA", "PATY"}, {"NOKONOKO_FIGHTER", "NOKYY"}, {"PATAPATA_FIGHTER", "PATYY"},
    {"URA_NOKO", "NOKUR"}, {"URA_PATA", "PATUR"}, {"YAMI_NOKO", "NOKYP"}, {"YAMI_PATA", "PATYP"}, {"TOGENOKO", "NOKTG"},
    {"TOGENOKO_ACE", "NOKTGA"}, {"HONENOKO", "KRNG"}, {"RED_HONENOKO", "KRNR"}, {"KARON", "KRN"}, {"BLACK_KARON", "KRNBK"},
    {"HAMMER_BROS", "BRSH"}, {"BOOMERANG_BROS", "BRSB"}, {"FIRE_BROS", "BRSF"}, {"JYUGEM", "JGM"}, {"HYPER_JYUGEM", "JGMK"},
    {"TOGEZO", "TGZ"}, {"HYPER_TOGEZO", "TGZB"}, {"MET", "MET"}, {"TOGEMET", "METTG"}, {"PATAMET", "METPT"},
    {"PATATOGEMET", "METTGPT"}, {"CRIMSON_TOGEMET", "METTGH"}, {"KAMEC", "KMK"}, {"KAMEC_RED", "KMKR"}, {"KAMEC_WHITE", "KMKW"},
    {"KAMEC_GREEN", "KMKG"}, {"KAMEC_OBABA", "KMKBB"}, {"MONBAN", "MBN"}, {"DARK_KEEPER", "MBNY"}, {"BORODO", "BRD"},
    {"BORODO_KING", "BRDK"}, {"BADGE_BORODO", "BRDB"}, {"HINNYA", "HANN"}, {"HANNYA", "HAN"}, {"HENNYA", "HANT"},
    {"CHOROBON", "CBN"}, {"GOLD_CHOROBON", "CBNGD"}, {"GREEN_CHOROBON", "CBNG"}, {"FLOWER_CHOROBON", "CBNF"}, {"SAMBO", "SNB"},
    {"SAMBO_MUMMY", "SNBM"}, {"MONOCHROME_PAKKUN", "PKFT"}, {"POISON_PAKKUN", "PKFP"}, {"ICE_PAKKUN", "PKFA"},
    {"PAKKUN_FLOWER", "PKF"}, {"PANSY", "PNS"}, {"TWINKLING_PANSY", "PNSK"}, {"PIDERS", "PAD"}, {"CHURANTALAR", "PADB"},
    {"BASABASA", "BSA"}, {"BASABASA_CHURURU", "BSACR"}, {"BASABASA_GREEN", "BSAG"}, {"KUROKUMORN", "KMN"},
    {"MONOCHROME_KUROKUMORN", "KMNWB"}, {"BLLIZARD", "KMNB"}, {"DOKUGASSUN", "KMNG"}, {"TERESA", "TRS"},
    {"ATMIC_TERESA", "TRSAT"}, {"PURPLE_TERESA", "TRSP"}, {"HERMOS", "ELM"}, {"BUBBLE", "BBL"}, {"PHANTOM", "BBLG"},
    {"SINNOSUKE", "SNK"}, {"HYPER_SINNOSUKE", "SNKH"}, {"SINEMON", "SMN"}, {"HYPER_SINEMON", "SMNH"},
    {"MONOCHROME_SINEMON", "SMNMN"}, {"IRON_SINEMON", "SMNA"}, {"IRON_SINEMON2", "SMNM"}, {"TOGEDARUMA", "TGD"},
    {"YAMITOGEDARUMA", "TGDY"}, {"BOMHEI", "BOM"}, {"HEAVY_BOM", "BOMHY"}, {"GIANT_BOMB", "BOMGT"}, {"WANWAN", "WAN"},
    {"BURST_WANWAN", "WANB"}, {"KILLER_CANNON", "KLLT"}, {"KILLER", "KLL"}, {"SUPER_KILLER_CANNON", "KLLTG"},
    {"SUPER_KILLER", "KLLG"}, {"MAHORN", "MAH"}, {"SUPER_MAHORN", "MAHB"}, {"MAHORN_CUSTOM", "MAHW"}, {"CHAMPION", "GHK"},
    {"MACHO_GANCE", "GBNSM"}, {"RAMPELL", "RPL"}, {"GUNDAN_ZAKO", "GDNN"}, {"GUNDAN_ZAKO_MAGICIAN", "GDNM"},
    {"GUNDAN_ZAKO_ELITE", "GDNE"}, {"BARRIERN", "BRA"}, {"BARRIERN_Z", "BRAZ"}, {"BARRIERN_CUSTOM", "BRAC"}, {"KANBU3", "PKD"},
    {"BATTEN_LEADER", "BTG"}, {"MAJOLYNE1", "MJR"}, {"MARILYN1", "MRR"}, {"VIVIAN1", "VVA_E"}, {"KOBURON", "CBR"},
    {"PRINCE_MASH", "KNPCH"}, {"KOOPA", "KPA"},
};

struct Sticker {
    std::string map, item;
    float x, y, z;
};
std::vector<Sticker> s_Stickers;
std::map<size_t, std::unique_ptr<pce::wardrobe::Figure>> s_Figures;  // of the stickers of characters, by their number
s32 s_Slot = -1;  // whose stickers they are; -1: of none

s32 GetSlot() { return save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr ? save::g_Manager->m_Pouch->m_Slot : -1; }
std::string GetFileName(s32 slot) { return "stickers/file" + std::to_string(slot + 1) + ".txt"; }

/** Whether an ITEM of the file is something this program sticks: a character's model of the lists, or a name. */
bool IsAllowed(const std::string& id) {
    if (id[0] != '@') {
        return true;  // what kind of item it is can be asked once it is needed: CanShow
    }
    const auto isIt = [&id](const char* file) { return file != nullptr && id.compare(1, std::string::npos, file) == 0; };
    return std::any_of(std::begin(FRIENDS), std::end(FRIENDS), [&](const Friend& who) { return isIt(who.file); }) ||
           std::any_of(std::begin(YOSHIS), std::end(YOSHIS), isIt) ||
           std::any_of(std::begin(ENEMIES), std::end(ENEMIES), [&](const Enemy& enemy) { return isIt(enemy.file); });
}

void Read(s32 slot) {
    s_Slot = slot;
    s_Stickers.clear();
    if (slot < 0) {
        return;
    }
    std::map<std::string, size_t> counts;  // by map
    for (const std::string& line : ReadLines(GetFileName(slot))) {
        Sticker sticker;
        // The file can be anything: somebody may have written it by hand.
        if (std::istringstream(line) >> sticker.map >> sticker.item >> sticker.x >> sticker.y >> sticker.z && IsAllowed(sticker.item) &&
            counts[sticker.map]++ < MAP_MAX) {
            s_Stickers.push_back(sticker);
        }
    }
}

void Write() {
    std::vector<std::string> lines;
    for (const Sticker& sticker : s_Stickers) {
        std::ostringstream line;
        line << sticker.map << ' ' << sticker.item << ' ' << sticker.x << ' ' << sticker.y << ' ' << sticker.z;
        lines.push_back(line.str());
    }
    if (!WriteLines(GetFileName(s_Slot), lines)) {
        fprintf(stderr, "[stickers] %s could not be written\n", GetFileName(s_Slot).c_str());
    }
}

/** Whether the player has had the item. The game's save notes it for each. */
bool IsKnown(const ItemData* data) {
    return item::IsCollected(as::string(data->id)) || pouch::g_PouchData->checkItem(data->id) > 0;
}

/** Whether an item can be a sticker: a usable one or a badge. Those without an icon would be a model of their own. */
bool CanShow(const ItemData* data) {
    return data != nullptr && data->icon != nullptr &&
           ((data->kind >= item::ITEM_KIND_USE_NORMAL && data->kind <= item::ITEM_KIND_USE_COOK) ||
            (data->kind >= item::ITEM_KIND_BADGE_JUMP && data->kind <= item::ITEM_KIND_BADGE_OTHER));
}

/** Calls `run` with each sticker that is on the map now. */
template <class T>
void ForEachShown(T&& run) {
    for (wld::chr::Chr& chr : item::g_Manager->m_ChrList) {
        if (strncmp(chr.m_Name, NAME, sizeof(NAME) - 1) == 0 && (chr.m_StatusFlags & wld::chr::STATUS_REMOVABLE) == 0) {
            run(static_cast<item::Item&>(chr));
        }
    }
}

/** Takes all stickers off the screen; the next look at the map makes those that shall be there. */
void HideAll() {
    ForEachShown([](item::Item& shown) { shown.m_StatusFlags |= wld::chr::STATUS_REMOVABLE; });
    s_Figures.clear();
}

/** Reads the stickers of the file that is played, if they are another's. */
void FollowFile() {
    if (GetSlot() != s_Slot) {
        HideAll();
        Read(GetSlot());
    }
}

const char MARIO[] = "MAR";

/** The model of a character's sticker: Mario's is whoever is played for him. In the file it stays Mario. */
std::string GetModelFile(const std::string& file) {
    static const char* const PICKS[] = {MARIO, "LUG", "PCH", "KPA"};
    const int pick = pce::features::IsReady("play_as") ? portPlayAs() : PORT_PLAY_AS_MARIO;
    return file == MARIO && pick > PORT_PLAY_AS_MARIO && pick < PORT_PLAY_AS_COUNT ? PICKS[pick] : file;
}

/** Turns the characters' stickers to the camera, every frame. Those of a map that is gone went with Mario's model. */
void UpdateFigures() {
    const std::string map = pouch::g_PouchData != nullptr ? std::string(pouch::g_PouchData->mapName) : std::string();
    for (auto it = s_Figures.begin(); it != s_Figures.end();) {
        pce::wardrobe::Figure& figure = *it->second;
        if (figure.isGone() || it->first >= s_Stickers.size() || s_Stickers[it->first].map != map) {
            it = s_Figures.erase(it);
            continue;
        }
        const Sticker& sticker = s_Stickers[it->first];
        ++it;
        if (figure.build()) {
            if (gfx::models::DefaultObj* obj = pce::wardrobe::GetObj(figure.getModel(), 0)) {
                for (const char* anime : {"N_StopA1", "N_WaitA1"}) {
                    if (obj->m_AnimSet->hasAnime(anime)) {
                        obj->m_AnimSet->play(anime, 0, 0);
                        break;
                    }
                }
            }
            figure.show(true);
        }
        if (wld::base::Model* model = figure.getModel()) {
            const float size = GetModelFile(sticker.item.substr(1)) == "KPA" ? SMALL * 0.7f : SMALL;
            const float turn = nn::util::DegreeToRadian(360.0f - model->getCameraAngle());
            figure.setPlace(math::Mtx43::MakeScale(math::Vec3(size, size, size)) *
                            math::Mtx43::MakeRotation(math::Vec3(0.0f, turn, 0.0f)) *
                            math::Mtx43::MakeTranslation(math::Vec3(sticker.x, sticker.y, sticker.z)));
        }
    }
}

/** Makes the item, set up as the shops do it. */
void Show(const Sticker& sticker, const std::string& name) {
    item::SetupParam param;
    param.name = name.c_str();
    param.itemId = sticker.item.c_str();
    param.pos = math::Vec3(sticker.x, sticker.y, sticker.z);
    param.fromType = item::FROM_TYPE_STAY;
    param.noTypeSetup = true;
    param.noRelateEffect = true;
    item::Item* made = item::g_Manager->entry(&param).get();
    if (made == nullptr) {
        return;
    }
    made->m_GetEventType = item::GET_EVENT_SHOP;
    made->m_ItemFlags |= item::ITEM_FLG_NO_GET | item::ITEM_FLG_NO_AUTO_COLLECT;
    made->setCheckToHitMap(false);
    if (made->m_HitShape != nullptr) {
        made->m_HitShape->m_Enabled = false;
    }
}

void Update() {
    static int s_Frame = 0;
    UpdateFigures();
    if (++s_Frame % FRAMES_BETWEEN != 0 || !IsFieldFree() || item::g_Manager == nullptr) {
        return;
    }
    FollowFile();
    if (portReplayActive()) {  // they are this player's own, and the replay may be another's
        HideAll();
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    for (size_t i = 0; i < s_Stickers.size(); i++) {
        if (s_Stickers[i].map == map && s_Stickers[i].item[0] == '@') {
            const wld::base::Model* host = GetPlayer()->m_ModelLoads.m_Model.get();
            if (s_Figures.count(i) == 0 && host != nullptr) {
                s_Figures[i].reset(new pce::wardrobe::Figure(host, {GetModelFile(s_Stickers[i].item.substr(1))}, false));
            }
            continue;
        }
        if (s_Stickers[i].map != map || !CanShow(item::GetData(s_Stickers[i].item.c_str()))) {
            continue;
        }
        const std::string name = NAME + std::to_string(i);
        bool isShown = false;
        ForEachShown([&](const item::Item& shown) { isShown |= name == shown.m_Name; });
        if (!isShown) {
            Show(s_Stickers[i], name);
        }
    }
}

bool IsJoined(const Friend& who) { return who.party == 0 || pouch::g_PouchData->party[who.party].joined; }
std::string GetFile(const Friend& who) {
    return who.file != nullptr ? who.file : YOSHIS[pouch::g_PouchData->party[who.party].color % (sizeof(YOSHIS) / sizeof(YOSHIS[0]))];
}
bool IsTattled(const Enemy& enemy) {
    return pouch::g_Switch->getGswf(("GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_" + std::string(enemy.kind)).c_str());
}

/** One that can be stuck, whether or not the player has met it. */
struct Entry {
    int kind;  // PORT_STICKER_*
    const Friend* who;
    const ItemData* item;
    const Enemy* enemy;
};
const std::vector<Entry>& GetAll() {
    static std::vector<Entry> s_All;
    if (s_All.empty() && wld::fld::data::GetItemTable() != nullptr) {
        for (const Friend& who : FRIENDS) {
            s_All.push_back({PORT_STICKER_FACE, &who, nullptr, nullptr});
        }
        for (const ItemData* data = wld::fld::data::GetItemTable(); data->id != nullptr; data++) {
            // Those without an order can't be got.
            if (data->kindOrder >= 0 && data->labelName != nullptr && CanShow(data)) {
                s_All.push_back({PORT_STICKER_ITEM, nullptr, data, nullptr});
            }
        }
        for (const Enemy& enemy : ENEMIES) {
            s_All.push_back({PORT_STICKER_ENEMY, nullptr, nullptr, &enemy});
        }
    }
    return s_All;
}
const Entry* GetEntry(int i) { return i >= 0 && i < static_cast<int>(GetAll().size()) ? &GetAll()[i] : nullptr; }

/** A text of the game by its label. */
std::string GetGameText(const char* label) {
    u16 text[0x100] = {};
    msg::g_Manager->copyLabelText(text, sizeof(text), label, false, false, false);
    return pce::shared::ToUtf8(msg::AsChar16(text));
}

bool IsHere(const Sticker& sticker) { return pouch::g_PouchData != nullptr && sticker.map == pouch::g_PouchData->mapName; }

/** The sticker of this map nearest to Mario. */
std::vector<Sticker>::iterator FindNearest() {
    auto nearest = s_Stickers.end();
    auto* player = GetPlayer();
    if (player == nullptr) {
        return nearest;
    }
    const math::Vec3 at = player->getPos();
    float distance = 0.0f;
    for (auto it = s_Stickers.begin(); it != s_Stickers.end(); ++it) {
        const float x = it->x - at.get_x(), y = it->y - at.get_y(), z = it->z - at.get_z(), square = x * x + y * y + z * z;
        if (IsHere(*it) && (nearest == s_Stickers.end() || square < distance)) {
            nearest = it;
            distance = square;
        }
    }
    return nearest;
}

int s_Kind = PORT_STICKER_FACE;
int s_Chosen[PORT_STICKER_KINDS] = {-1, -1, -1};

EachFrame s_EachFrame(Update);

}  // namespace

extern "C" {

int portStickerCount(void) { return static_cast<int>(GetAll().size()); }

int portStickerKind(int i) { return GetEntry(i) != nullptr ? GetEntry(i)->kind : -1; }

const char* portStickerName(int i) {
    static std::string s_Name;
    const Entry* entry = GetEntry(i);
    s_Name.clear();
    if (entry != nullptr && entry->who != nullptr) {
        s_Name = portTrGame(entry->who->party == 0 ? portPlayAsName() : entry->who->name);
    } else if (entry != nullptr && entry->item != nullptr) {
        s_Name = GetGameText(entry->item->labelName);
    } else if (entry != nullptr) {
        const auto* data = ui::hud::GetMonosiriData(("UNITKIND_ENEMY_" + std::string(entry->enemy->kind)).c_str());
        s_Name = data != nullptr && data->name != nullptr ? GetGameText(data->name) : entry->enemy->kind;
    }
    return s_Name.c_str();
}

int portStickerUnlocked(int i) {
    const Entry* entry = GetEntry(i);
    if (entry == nullptr || !IsInGame() || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return 0;
    }
    return entry->who != nullptr ? IsJoined(*entry->who) : entry->item != nullptr ? IsKnown(entry->item) : IsTattled(*entry->enemy);
}

int portStickerUnlockedCount(int kind) {
    int count = 0;
    for (int i = 0; i < portStickerCount(); i++) {
        count += GetAll()[i].kind == kind && portStickerUnlocked(i) != 0;
    }
    return count;
}

int portStickerKindChosen(void) { return s_Kind; }
void portStickerStepKind(int dir) { s_Kind = ((s_Kind + dir) % PORT_STICKER_KINDS + PORT_STICKER_KINDS) % PORT_STICKER_KINDS; }

void portStickerStep(int dir) {
    const int count = portStickerCount();
    int chosen = s_Chosen[s_Kind];
    if (chosen < 0) {
        chosen = dir > 0 ? -1 : count;
    }
    for (int i = 0; i < count; i++) {
        chosen = ((chosen + dir) % count + count) % count;
        if (GetAll()[chosen].kind == s_Kind && portStickerUnlocked(chosen)) {
            s_Chosen[s_Kind] = chosen;
            return;
        }
    }
    s_Chosen[s_Kind] = -1;
}

int portStickerChosen(void) {
    if (s_Chosen[s_Kind] < 0 || !portStickerUnlocked(s_Chosen[s_Kind])) {
        s_Chosen[s_Kind] = -1;  // the first of the kind that this file has met
        portStickerStep(1);
    }
    return s_Chosen[s_Kind];
}

int portStickersHere(void) {
    FollowFile();
    return static_cast<int>(std::count_if(s_Stickers.begin(), s_Stickers.end(), IsHere));
}

const char* portStickerWhyNot(int peel) {
    if (portReplayActive()) {
        return "Not in a replay.";
    }
    const int here = portStickersHere();
    if (peel) {
        return FindNearest() == s_Stickers.end() ? "No sticker in this room." : nullptr;
    }
    if (portStickerChosen() < 0) {
        return "No sticker of this kind yet.";
    }
    if (!IsInGame() || GetPlayer() == nullptr) {
        return "Only in the field, out of battle.";
    }
    if (s_Slot < 0) {
        return "Load a save file first.";
    }
    if (s_Stickers.size() >= FILE_MAX) {
        return "No room for more stickers.";
    }
    return here >= static_cast<int>(MAP_MAX) ? "This room is full of stickers." : nullptr;
}

int portStickerStick(void) {
    const Entry* entry = GetEntry(portStickerChosen());
    if (portStickerWhyNot(0) != nullptr || entry == nullptr) {
        return 0;
    }
    const std::string id = entry->who != nullptr    ? "@" + GetFile(*entry->who)
                           : entry->item != nullptr ? std::string(entry->item->id)
                                                    : "@" + std::string(entry->enemy->file);
    const math::Vec3 at = GetPlayer()->getPos();
    s_Stickers.push_back({pouch::g_PouchData->mapName, id, at.get_x(), at.get_y(), at.get_z() - BEHIND});
    Write();
    return 1;
}

int portStickerPeel(void) {
    if (portStickerWhyNot(1) != nullptr) {
        return 0;
    }
    HideAll();  // their numbers change, so all are made anew
    s_Stickers.erase(FindNearest());
    Write();
    return 1;
}

}  // extern "C"

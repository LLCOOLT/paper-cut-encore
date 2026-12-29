// What Paper Cut keeps beside a file, and the pages that read it (port/file_notes.h, qol.h, gameplus.h): badge loadouts,
// the Jukebox's tracks, Star Pieces and Shine Sprites still hidden, the fortunes told, the recipe book, the Troubles in the
// game's own words and the Glitz Pit's list of fighters.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "as/string.h"
#include "field_game.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "fs/elf_file.h"
#include "hud/hud.h"
#include "kitchen/recipes.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "new_items/items.h"
#include "port/file_notes.h"
#include "port/gameplus.h"
#include "port/qol.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "randomizer/places.h"
#include "script/tou_main.h"
#include "shared/shared.h"
#include "snd/custom_bgm.h"
#include "snd/gogo_s.h"
#include "tool_kit/tools.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "wld/res/res_script.h"

namespace {

using namespace pce;
using pouch::g_PouchData;
using wld::fld::data::UICollectData;

const int COIN_HINT_PRICE = 10;
const char COOKS_ROOM[] = "gor_01";
const char RECIPES_FILE[] = "field_recipes.txt";

bool s_HasNoteDue = false;  // a file was loaded and not asked yet what it had

/** A table of the game's data for its menus, which ends with an entry without a flag. */
const UICollectData* GetCollectTable(bool isShine) {
    if (g_Wld == nullptr) {
        return nullptr;
    }
    const wld::res::ResElf* const data = g_Wld->m_UiData.getAs<wld::res::ResElf>();
    if (data == nullptr || data->m_File == nullptr) {
        return nullptr;
    }
    return static_cast<const UICollectData*>(
        data->m_File->getSymbol(isShine ? "wld::fld::data::s_UIShineData" : "wld::fld::data::s_UIStarpieceData"));
}

/** Whether a text of the file with this name is there; it is asked for in each room once, and is there a moment later. */
bool HasText(const char* label, const char* file) {
    static std::string s_Asked;
    if (!field::GetGameText(label).empty()) {
        return true;
    }
    const std::string asked = g_PouchData->mapName + "/" + file;
    if (file[0] != '\0' && s_Asked != asked && features::IsFieldFree() && msg::g_Manager != nullptr) {
        s_Asked = asked;
        msg::g_Manager->loadFile(file, 1);
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// The fortunes told
// ---------------------------------------------------------------------------------------------------------------------

// The game marks each fortune it told as read, but not when. So the marks are watched, and a new one is noted: "p07:FILE"
// for the eighth Star Piece's, "s" for a Shine Sprite's, with the message file that has its text. Her fortunes about the way on
// are noted as she tells them: "n0012:FILE" for "un_next_0012".
std::vector<bool> s_Told[2];

std::string FindMessageFile(const char* label) {
    for (const msg::Manager::FileEntry& entry : msg::g_Manager->m_Files) {
        if (entry.first->isFlag(fs::File::FLAG_READY) && LMS_GetTextByLabel(entry.first->m_Binary, label) != nullptr) {
            return entry.first->m_Name;
        }
    }
    return std::string();
}

/** A fighter of the Glitz Pit's ranking. The game's own list and its names are only there while Mario is in Glitzville. */
struct Ranked {
    std::string name, title;
    bool isPlayer;
};
std::vector<Ranked> s_Roster;
int s_RosterFile = -1;

void ReadRoster() {
    static std::string s_Room;
    const std::string room = g_PouchData->mapName;
    if (room == s_Room || tou_main::g_Ranking.fighters == nullptr) {
        return;
    }
    s_Room = room;
    if (room.compare(0, 4, "tou_") != 0) {
        return;
    }
    s_Roster.clear();
    s_RosterFile = g_PouchData->config.saveSlot;
    for (int i = 0; i < tou_main::GetListFighterCount(false); i++) {
        // The row that is not open is Mario's. A fighter's second name has the same number behind another start.
        const bool isPlayer = tou_main::IsListFighterInactive(i);
        const std::string label = isPlayer ? "stg3_tou_sensyu_20" : tou_main::GetListFighterName(i, false);
        const size_t number = label.rfind('_');
        s_Roster.push_back({field::GetGameText(label.c_str()),
                            number != std::string::npos ? field::GetGameText((label.substr(0, number) + "2" + label.substr(number)).c_str()) : "",
                            isPlayer});
    }
}

const char WAY_ON[] = "un_next_";

void WatchFortunes() {
    if (msg::g_Manager == nullptr) {
        return;
    }
    char known[24];
    const bool isEmpty = !portFortuneGet(0, known, sizeof(known));
    for (int kind = 0; kind < 2; kind++) {
        const UICollectData* const table = GetCollectTable(kind == 1);
        const bool isFirst = s_Told[kind].empty();
        for (int i = 0; table != nullptr && table[i].flag != nullptr; i++) {
            char label[32];
            snprintf(label, sizeof(label), kind == 1 ? "un_supercoin_%04d" : "un_starpiece_%04d", i);
            const bool isTold = msg::GetReadFlag(label);
            if (static_cast<size_t>(i) >= s_Told[kind].size()) {
                s_Told[kind].push_back(isTold && !(isFirst && isEmpty));
            }
            // (those told before this was watched: noted once, in the order of the game's list)
            if (isTold && !s_Told[kind][static_cast<size_t>(i)]) {
                s_Told[kind][static_cast<size_t>(i)] = true;
                snprintf(label, sizeof(label), "%c%02d:%.15s", kind == 1 ? 's' : 'p', i, FindMessageFile(table[i].label).c_str());
                portFortuneRecord(label);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Recipes
// ---------------------------------------------------------------------------------------------------------------------

/** One way to make a dish. */
struct Recipe {
    std::string dish, first;
    bool isMixed = false;
};
std::vector<Recipe> s_Recipes;

/** Her recipes are in the script of the room she cooks in: read there once, and kept. */
void LearnRecipes() {
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : features::ReadLines(RECIPES_FILE)) {
            const size_t end = line.find(' ');
            if (end != std::string::npos) {
                s_Recipes.push_back({line.substr(0, end), line.substr(end + 3), line[end + 1] == '2'});
            }
        }
    }
    if (!s_Recipes.empty() || g_PouchData->mapName != COOKS_ROOM || !features::IsFieldFree()) {
        return;
    }
    std::vector<std::string> lines;
    for (const new_items::Recipe& recipe : new_items::GetRecipes(true)) {
        s_Recipes.push_back({recipe.dish, recipe.first, !recipe.second.empty()});
        lines.push_back(recipe.dish + (recipe.second.empty() ? " 1 " : " 2 ") + recipe.first);
    }
    if (!lines.empty()) {
        features::WriteLines(RECIPES_FILE, lines);
    }
}

/** The dishes that the Journal lists, by their place there; null at the end. */
const wld::fld::item::ItemData* GetDish(int index) {
    for (const wld::fld::item::ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        if (item->kind == wld::fld::item::ITEM_KIND_USE_COOK && item->kindOrder >= 0 && index-- == 0) {
            return item;
        }
    }
    return nullptr;
}

std::string GetItemText(const std::string& id) { return shared::ToUtf8(randomizer::GetItemName(id)); }

// ---------------------------------------------------------------------------------------------------------------------
// Star Pieces and Shine Sprites
// ---------------------------------------------------------------------------------------------------------------------

// The game has no list of what each room holds, but the room's data names the flag of each, whether it lies about, is under
// a panel or in someone's hands (as features/finds reads it).
struct Kind {
    const char* prefix;
    std::vector<std::string> flags;
};
Kind s_Kinds[] = {{"GSWF_STARPIECE_", {}}, {"GSWF_SHINE_", {}}};
std::string s_Room;

void Search(const wld::res::ResElf* data) {
    const fs::ElfFile* const file = data != nullptr ? data->m_File : nullptr;
    if (file == nullptr || file->getData() == nullptr) {
        return;
    }
    const char* const begin = reinterpret_cast<const char*>(file->getData());
    const char* const end = begin + file->getSize();
    for (Kind& kind : s_Kinds) {
        const size_t length = strlen(kind.prefix);
        for (const char* at = begin;; at++) {
            at = std::search(at, end, kind.prefix, kind.prefix + length);
            if (end - at < static_cast<ptrdiff_t>(length + 3)) {
                break;
            }
            // (two digits and the end of the text)
            if (at[length + 2] == '\0' && std::find(kind.flags.begin(), kind.flags.end(), at) == kind.flags.end()) {
                kind.flags.push_back(at);
            }
        }
    }
}

void LookAtRoom() {
    if (s_Room == g_PouchData->mapName || !features::IsFieldFree()) {
        return;  // (its data is there for certain once Mario can walk)
    }
    s_Room = g_PouchData->mapName;
    for (Kind& kind : s_Kinds) {
        kind.flags.clear();
    }
    for (const auto& data : wld::fld::g_Manager->m_MobjElfs) {
        Search(data.get());
    }
    Search(wld::fld::g_Manager->m_AobjElf.get());
    Search(wld::fld::g_Manager->m_ItemElf.get());
}

int CountFound(const Kind& kind) {
    return static_cast<int>(std::count_if(kind.flags.begin(), kind.flags.end(), [](const std::string& flag) { return field::IsSet(flag); }));
}

int CountTable(bool isShine) {
    int count = 0;
    const UICollectData* const table = GetCollectTable(isShine);
    for (int i = 0; table != nullptr && table[i].flag != nullptr; i++) {
        count += field::IsSet(std::string(table[i].flag));
    }
    return count;
}

// ---------------------------------------------------------------------------------------------------------------------
// Music
// ---------------------------------------------------------------------------------------------------------------------

/** Notes the music of the room or the battle as heard. */
void ListenToMusic() {
    static std::string s_Last;
    const snd::CustomBGM* const player = snd::g_GogoS != nullptr ? snd::g_GogoS->GetBGM() : nullptr;
    if (player == nullptr || player->m_Stack.empty()) {
        return;
    }
    const snd::BGM::Entry& top = player->m_Stack.back();
    if (top.m_IsPaused || top.m_IsMuted || s_Last == top.m_Channels[0].m_FlagName) {
        return;
    }
    s_Last = top.m_Channels[0].m_FlagName;
    for (int id = 1; !s_Last.empty() && id < portBgmCount(); id++) {
        if (portBgmOnDisc(id) != 0 && s_Last == portBgmName(id)) {
            portFileNotesTrackHeard(id);
            break;
        }
    }
}

/** The tune of the game's own Sound Gallery that plays this track, or null. */
const wld::fld::data::UIGallerySoundData* FindTune(const char* track) {
    for (s32 chapter = 0; chapter <= 9; chapter++) {
        for (const bool isOld : {false, true}) {
            for (s32 i = 0; i < wld::fld::data::GetGallerySoundCount(chapter, isOld); i++) {
                const wld::fld::data::UIGallerySoundData* const tune = wld::fld::data::GetGallerySound(chapter, isOld, i);
                if (tune != nullptr && tune->music != nullptr && strcmp(tune->music, track) == 0) {
                    return tune;
                }
            }
        }
    }
    return nullptr;
}

bool IsWorn(const std::string& slot) { return !slot.empty() && slot != pouch::ITEM_NULL; }

}  // namespace

void pce::field::LoadNotes(bool isNew) {
    gPortFileNotes.slot = -1;
    s_HasNoteDue = true;
    for (std::vector<bool>& told : s_Told) {
        told.clear();
    }
    if (isNew) {
        portFileNotesNewGame(GetSlot());
    }
}

void pce::field::WatchNotes() {
    static int s_Frames = 0;
    if (!IsOwnPlay()) {
        return;
    }
    LookAtRoom();
    if (++s_Frames % 30 == 0) {
        ListenToMusic();
        LearnRecipes();
        WatchFortunes();
        ReadRoster();
    }
}

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// The file's notes
// ---------------------------------------------------------------------------------------------------------------------

int portFileNotesPlaying(int* slot) {
    if (field::GetSlot() < 0 || !field::IsOwnPlay()) {
        return 0;
    }
    *slot = field::GetSlot();
    return 1;
}

const char* portFileNotesRelease(void) { return "nx"; }

void portFileNotesHad(void) {
    gPortFileNotes.hadKnown = 1;
    gPortFileNotes.hadPieces = CountTable(false);
    gPortFileNotes.hadSprites = portQol("jukebox_unlock") == 1 ? CountTable(true) : 0;
    gPortFileNotes.hadChapters = 0;  // (the pictures are opened by this game's own gallery)
    portFileNotesWrite();
}

void portFileNotesFrame(void) {
    int slot;
    if (s_HasNoteDue && portFileNotesPlaying(&slot)) {
        s_HasNoteDue = false;
        portFileNotesLoad();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Badge loadouts
// ---------------------------------------------------------------------------------------------------------------------

void portLoadoutSay(const char* text) { tools::Notify(features::ToWide(text)); }

int portLoadoutField(void) { return !shared::IsInGame() || tools::IsInBattle() ? 0 : features::IsFieldFree() ? 2 : 1; }

int portLoadoutMaxBp(void) { return g_PouchData != nullptr ? g_PouchData->maxBp : 0; }

int portLoadoutWornNow(short* badges, int max) {
    int count = 0;
    for (s32 slot = 0; slot < pouch::BADGE_COUNT && count < max; slot++) {
        const int number = IsWorn(g_PouchData->equipBadges[slot]) ? field::GetBadgeNumber(g_PouchData->haveBadges[slot]) : 0;
        if (number != 0) {
            badges[count++] = static_cast<short>(number);
        }
    }
    return count;
}

int portLoadoutFind(const short* badges, int count, int* cost, int wear) {
    pouch::PouchData& pouch = *g_PouchData;
    bool isTaken[pouch::BADGE_COUNT] = {};
    int found = 0;
    *cost = 0;
    for (int i = 0; i < count; i++) {
        const char* const name = field::GetBadgeName(badges[i]);
        for (s32 slot = 0; name != nullptr && slot < pouch::BADGE_COUNT; slot++) {
            if (!isTaken[slot] && pouch.haveBadges[slot] == name) {
                isTaken[slot] = true;
                *cost += wld::fld::item::GetData(name)->needBp;
                found++;
                break;
            }
        }
    }
    if (wear) {
        for (s32 slot = 0; slot < pouch::BADGE_COUNT; slot++) {
            pouch.equipBadges[slot] = isTaken[slot] ? pouch.haveBadges[slot] : std::string(pouch::ITEM_NULL);
        }
        pouch.reviseMarioParam();
        pouch.revisePartyParam();
    }
    return found;
}

// ---------------------------------------------------------------------------------------------------------------------
// The Jukebox's rules
// ---------------------------------------------------------------------------------------------------------------------

/** "By chapter" is this game's own rule, in its Sound Gallery: each tune there has a flag that opens it. */
int portJukeboxUnlocked(int id) {
    const int rule = portQol("jukebox_unlock");
    if (id <= 0 || id >= portBgmCount() || !portBgmOnDisc(id)) {
        return 0;
    }
    if (rule != 1 || !shared::IsInGame()) {
        return rule == 2 ? 1 : 0;
    }
    const wld::fld::data::UIGallerySoundData* const tune = FindTune(portBgmName(id));
    return tune != nullptr && (tune->flag == nullptr || field::IsSet(std::string(tune->flag))) ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Star Pieces and Shine Sprites
// ---------------------------------------------------------------------------------------------------------------------

int portCollectiblesHere(int* pieces, int* piecesTotal, int* sprites, int* spritesTotal) {
    *pieces = *piecesTotal = *sprites = *spritesTotal = 0;
    if (!shared::IsInGame() || tools::IsInBattle() || s_Room != g_PouchData->mapName) {
        return 0;
    }
    *pieces = CountFound(s_Kinds[0]);
    *piecesTotal = static_cast<int>(s_Kinds[0].flags.size());
    *sprites = CountFound(s_Kinds[1]);
    *spritesTotal = static_cast<int>(s_Kinds[1].flags.size());
    return *piecesTotal + *spritesTotal > 0 ? 1 : 0;
}

int portCoinHintPrice(void) { return COIN_HINT_PRICE; }

int portCoinHintBuy(char* out, int size) {
    if (!shared::IsInGame() || tools::IsInBattle()) {
        return -2;
    }
    if (g_PouchData->coin < COIN_HINT_PRICE) {
        return 0;
    }
    const auto isVisited = [](const char* area) {
        for (const bool isShine : {false, true}) {
            const UICollectData* const table = GetCollectTable(isShine);
            for (int i = 0; table != nullptr && table[i].flag != nullptr; i++) {
                if (strncmp(table[i].area, area, 3) == 0 && field::IsSet(std::string(table[i].flag))) {
                    return true;
                }
            }
        }
        return false;
    };
    // This area first, then those Mario has found something in, then any.
    const UICollectData* best = nullptr;
    int bestRank = 3;
    bool isBestShine = false;
    for (const bool isShine : {false, true}) {
        const UICollectData* const table = GetCollectTable(isShine);
        for (int i = 0; table != nullptr && table[i].flag != nullptr; i++) {
            if (field::IsSet(std::string(table[i].flag))) {
                continue;
            }
            const int rank = strncmp(table[i].area, g_PouchData->mapName.c_str(), 3) == 0 ? 0 : isVisited(table[i].area) ? 1 : 2;
            if (rank < bestRank) {
                bestRank = rank;
                best = &table[i];
                isBestShine = isShine;
            }
        }
    }
    if (best == nullptr) {
        return -1;
    }
    g_PouchData->coin = static_cast<s16>(g_PouchData->coin - COIN_HINT_PRICE);
    const std::string area = field::GetGameText(("menu_monosiri_" + std::string(best->area).substr(0, 3)).c_str());
    snprintf(out, static_cast<size_t>(size),
             portTrGame(isBestShine ? "A Shine Sprite is still hidden in %s." : "A Star Piece is still hidden in %s."), area.c_str());
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// The Notes page
// ---------------------------------------------------------------------------------------------------------------------

int portNotesTroubleTaken(void) {
    const int number = shared::IsInGame() && pouch::g_Switch != nullptr ? pouch::g_Switch->getGsw("GSW_IRI_NUM") : 0;
    return number >= 1 && number <= 30 ? number : 0;
}

int portNotesTroubleSolved(int id) {
    char flag[24];
    snprintf(flag, sizeof(flag), "GSWF_IRI_COMP_%02d", id);
    return !shared::IsInGame() ? -1 : field::IsSet(std::string(flag)) ? 1 : 0;
}

// The game never takes the wish for a hint back: left on, the hint would come again whenever it is closed.
static int s_HintFrames = 0;
static features::EachFrame s_HintFrame([] {
    wld::fld::player::Player* const mario = s_HintFrames > 0 ? tools::GetMario() : nullptr;
    if (s_HintFrames > 0 && --s_HintFrames == 0 && mario != nullptr) {
        mario->m_ForcePartyHint = false;
    }
});

/** The board's texts are in the file of the Trouble Center's room. Until it is there they are empty. */
void portNotesTroubleText(int id, char* client, int clientSize, char* contents, int contentsSize) {
    char label[32];
    field::Copy("", client, clientSize);
    field::Copy("", contents, contentsSize);
    if (!shared::IsInGame() || id < 1 || id > 30 || !HasText("irai_client_01", "gor_shop")) {
        return;
    }
    snprintf(label, sizeof(label), "irai_client_%02d", id);
    field::Copy(field::GetGameText(label), client, clientSize);
    snprintf(label, sizeof(label), "irai_contents_%02d", id);
    field::Copy(field::GetGameText(label), contents, contentsSize);
}

int portNotesFortune(int i, char* out, int size) {
    char note[24], kind = '\0', file[16] = "";
    int index = 0;
    if (size <= 0 || !shared::IsInGame() || !portFortuneGet(i, note, sizeof(note)) || sscanf(note, "%c%d:%15s", &kind, &index, file) < 2) {
        return 0;
    }
    if (kind == 'n') {
        char label[32];
        snprintf(label, sizeof(label), "%s%04d", WAY_ON, index);
        return HasText(label, file) && field::Copy(field::GetGameText(label), out, size) > 0 ? 1 : 0;
    }
    const UICollectData* const table = GetCollectTable(kind == 's');
    for (int entry = 0; table != nullptr && table[entry].flag != nullptr; entry++) {
        if (entry == index) {
            return table[entry].label != nullptr && HasText(table[entry].label, file) &&
                           field::Copy(field::GetGameText(table[entry].label), out, size) > 0
                       ? 1
                       : 0;
        }
    }
    return 0;
}

/** This game's partners have hints of their own for the place and the moment: the partner tells the one there is now. */
void portPartnerHintPress(void) {
    wld::fld::player::Player* const mario = tools::GetMario();
    if (mario != nullptr && features::IsFieldFree()) {
        mario->m_ForcePartyHint = true;
        s_HintFrames = 2;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The recipe book and the Glitz Pit
// ---------------------------------------------------------------------------------------------------------------------

int portRecipeCount(void) {
    static int s_Count = 0;
    while (GetDish(s_Count) != nullptr) {
        s_Count++;
    }
    return s_Count;
}

int portRecipeAt(int index, char* name, int nameSize, char* hint, int hintSize) {
    const wld::fld::item::ItemData* const dish = shared::IsInGame() && index >= 0 ? GetDish(index) : nullptr;
    if (dish == nullptr) {
        return -1;
    }
    field::Copy(GetItemText(dish->id), name, nameSize);
    field::Copy("", hint, hintSize);
    if (wld::fld::item::IsCollected(as::string(dish->id))) {
        return 1;
    }
    // One ingredient said, the other left to find. Without a hint until Mario has been where Zess T. cooks.
    for (const Recipe& recipe : s_Recipes) {
        if (recipe.dish == dish->id) {
            snprintf(hint, static_cast<size_t>(hintSize), portTrGame(recipe.isMixed ? "%s, with something else" : "%s, on its own"),
                     GetItemText(recipe.first).c_str());
            break;
        }
    }
    return 0;
}

/** The list of the ranking as Mario last saw it in Glitzville. */
int portTouRoster(int i, const char** name, const char** title, int* isPlayer) {
    if (!shared::IsInGame() || s_RosterFile != g_PouchData->config.saveSlot || i < 0 || static_cast<size_t>(i) >= s_Roster.size()) {
        return 0;
    }
    *name = s_Roster[static_cast<size_t>(i)].name.c_str();
    *title = s_Roster[static_cast<size_t>(i)].title.c_str();
    *isPlayer = s_Roster[static_cast<size_t>(i)].isPlayer ? 1 : 0;
    return 1;
}

}  // extern "C"

/** Merluvlee tells the fortune `label` about the way on (game/src/script/uranaisi.cpp). */
void pce_FortuneTold(const char* label) {
    if (strncmp(label, WAY_ON, strlen(WAY_ON)) == 0) {
        char note[24];
        snprintf(note, sizeof(note), "n%04d:%.15s", atoi(label + strlen(WAY_ON)), FindMessageFile(label).c_str());
        portFortuneRecord(note);
    }
}

// What Thwomp's Quiz Show asks about, out of this game's own tables (port/quiz_show_game.h): items and badges, shops, Tattles
// and the log's places, the areas' music, Crystal Stars and partners. The show itself is Paper Cut's code
// (extern/paper_cut, src/aurora/quiz_show_screen_aurora.c).
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "encore/items.h"
#include "framework/package.h"
#include "mode_kit/kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/pm2.h"
#include "msg/tag.h"
#include "paper_cut/characters_cards.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/text_tags.h"
#include "port/item_wheel.h"
#include "port/party.h"
#include "port/quiz_show_game.h"
#include "pouch/pouch.h"
#include "ui/hud/monosiri.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "wld/res/res.h"
#include "wld/manager.h"

namespace {

using namespace pce;
namespace item = wld::fld::item;

/** A text of the game with its numbers put in and its other tags left out; "<p>" where a page ends. */
std::string GetWords(const char* label) {
    if (label == nullptr || msg::g_Manager == nullptr) {
        return "";
    }
    char16_t words[0x800] = {};
    msg::pm2::InsertValues values;
    const s32 length = msg::pm2::ExpandText(values, words, static_cast<s32>(sizeof(words) - sizeof(char16_t)), label);
    std::string text;
    std::u16string part;
    for (s32 i = 0; i < length && words[i] != 0; i++) {
        if (words[i] == LMS_CHAR_TAG) {
            if (words[i + 1] == msg::TAG_GROUP_SYSTEM && words[i + 2] == msg::TAG_PAGE_BREAK) {
                text += paper_cut::FromGameText(part.c_str()) + "<p>";
                part.clear();
            }
            i += 3 + words[i + 3] / static_cast<s32>(sizeof(char16_t));
        } else if (words[i] == LMS_CHAR_TAG_END) {
            i += 2;
        } else {
            part.push_back(words[i]);
        }
    }
    return text + paper_cut::FromGameText(part.c_str());
}

/** The same for a name, which is asked for often. (Kept for each language: the label's text may be another later.) */
const char* KeepWords(std::map<std::string, std::string>* kept, const char* label) {
    std::string& words = (*kept)[label];
    words = GetWords(label);
    const bool isEmpty = std::all_of(words.begin(), words.end(), [](char c) { return static_cast<unsigned char>(c) <= ' '; });
    return isEmpty || words == label ? nullptr : words.c_str();
}

template <typename T>
const T* GetTable(const ::wld::res::ResElf* elf, const char* symbol) {
    return elf != nullptr && elf->m_File != nullptr ? static_cast<const T*>(elf->getSymbol(symbol)) : nullptr;
}

bool IsBadge(const item::ItemData& data) { return data.kind >= item::ITEM_KIND_BADGE_JUMP && data.kind <= item::ITEM_KIND_BADGE_OTHER; }
bool IsUsable(const item::ItemData& data) { return data.kind >= item::ITEM_KIND_USE_NORMAL && data.kind <= item::ITEM_KIND_USE_COOK; }

/**
 * The rows of the item table the show may meet: the badges, then what can be used, then the Crystal Stars. A thing's number is its place
 * here and one more, the same on every computer. The features' own items aren't among them.
 */
struct Things {
    std::vector<const item::ItemData*> rows;
    int badges = 0, usable = 0;
};
const char* const STARS[7] = {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
                              "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR"};

const Things& GetThings() {
    static Things s_Things;
    const item::ItemData* const table = g_Wld != nullptr ? GetTable<item::ItemData>(g_Wld->m_ItemData.getAs<::wld::res::ResElf>(), "wld::fld::data::s_Data") : nullptr;
    static const item::ItemData* s_Table = nullptr;
    if (table == nullptr || table == s_Table) {
        return s_Things;
    }
    s_Table = table;  // (new items make it another one)
    s_Things = Things();
    for (int pass = 0; pass < 2; pass++) {
        for (const item::ItemData* data = table; data->id != nullptr; data++) {
            if (!pce_IsNewItem(static_cast<s32>(data - table)) && data->labelName != nullptr && (pass == 0 ? IsBadge(*data) : IsUsable(*data))) {
                s_Things.rows.push_back(data);
                (pass == 0 ? s_Things.badges : s_Things.usable)++;
            }
        }
    }
    for (const char* star : STARS) {
        s_Things.rows.push_back(wld::fld::data::GetItemData(star));
    }
    return s_Things;
}

/** What the shops ask and give, by the item's name. */
struct Trade {
    int least = 0, most = 0;  // to buy it
    bool isOdd = false;       // some shop gives another price for it than the item table says
};
const std::map<std::string, Trade>& GetTrades() {
    static std::map<std::string, Trade> s_Trades;
    const wld::fld::data::UIShopData* row = s_Trades.empty() && g_Wld != nullptr
        ? GetTable<wld::fld::data::UIShopData>(g_Wld->m_UiData.getAs<::wld::res::ResElf>(), "wld::fld::data::s_UIShopData") : nullptr;
    for (; row != nullptr && (row->shop == nullptr || strcmp(row->shop, "END") != 0); row++) {
        const item::ItemData* const data = row->shop != nullptr && row->item != nullptr ? wld::fld::data::GetItemData(row->item) : nullptr;
        if (data == nullptr || row->price <= 0) {
            continue;
        }
        Trade& trade = s_Trades[row->item];
        if (strstr(row->shop, "_trade_") != nullptr) {
            trade.isOdd |= row->price != data->tradePrice;
        } else if (strstr(row->shop, "_goods_") != nullptr) {
            trade.least = trade.least == 0 ? row->price : std::min(trade.least, static_cast<int>(row->price));
            trade.most = std::max(trade.most, static_cast<int>(row->price));
        }
    }
    return s_Trades;
}

const ui::hud::MonosiriData* GetLogEntry(int unit) {
    const char* const kind = paper_cut::GetEnemyKind(unit);
    return kind != nullptr ? ui::hud::GetMonosiriData((std::string("UNITKIND_ENEMY_") + kind).c_str()) : nullptr;
}

const int PARTNERS[6] = {pouch::PARTY_CHRISTINE, pouch::PARTY_NOKOTARO, pouch::PARTY_CLOUD, pouch::PARTY_YOSHI, pouch::PARTY_VIVIAN, pouch::PARTY_BARREL};

// One tune for each of the log's places, as it plays there first.
const PortQuizTune TUNES[] = {
    {"BGM_FLD_Town_S0_A", "menu_monosiri_gor", 0},   {"BGM_FLD_Town_Under_1st", "menu_monosiri_tik", 0}, {"BGM_FLD_Plain_S1", "menu_monosiri_hei", 1},
    {"BGM_FLD_Village_S1", "menu_monosiri_nok", 1},  {"BGM_FLD_Castle_S1_A", "menu_monosiri_gon", 1},    {"BGM_FLD_Forest_S2", "menu_monosiri_win", 2},
    {"BGM_FLD_Big_Tree_S2", "menu_monosiri_mri", 2}, {"BGM_FLD_Town_S3", "menu_monosiri_tou", 3},        {"BGM_FLD_Town_S4", "menu_monosiri_usu", 4},
    {"BGM_FLD_Plain_S4", "menu_monosiri_gra", 4},    {"BGM_FLD_Temple_S4", "menu_monosiri_jin", 4},      {"BGM_FLD_Island_S5_A", "menu_monosiri_muj", 5},
    {"BGM_FLD_Cave_S5", "menu_monosiri_dou", 5},     {"BGM_FLD_Train_Noon_S6", "menu_monosiri_rsh", 6},  {"BGM_FLD_Station_Home_S6", "menu_monosiri_hom", 6},
    {"BGM_FLD_Station_Inside_S6_A", "menu_monosiri_eki", 6}, {"BGM_FLD_Hill_S6_A", "menu_monosiri_pik", 6}, {"BGM_FLD_Village_S7_A", "menu_monosiri_bom", 7},
    {"BGM_FLD_Plain_S7_A", "menu_monosiri_moo", 7},  {"BGM_FLD_Dungeon_1_S7", "menu_monosiri_aji", 7},   {"BGM_FLD_Dungeon_1_S8_A", "menu_monosiri_las", 8},
};

}  // namespace

extern "C" {

int portQuizGameItem(int id, PortQuizItem* out) {
    static std::map<std::string, std::string> s_Names, s_Texts;
    *out = PortQuizItem();
    out->icon = -1;
    const Things& things = GetThings();
    const item::ItemData* const data = id > 0 && id <= static_cast<int>(things.rows.size()) ? things.rows[static_cast<size_t>(id - 1)] : nullptr;
    if (data == nullptr) {
        return 0;
    }
    out->icon = portItemIcon(field::GetItemNumber(data->id));
    if (id <= things.badges) {
        out->bp = data->needBp;
    } else if (id <= things.badges + things.usable) {
        const auto trade = GetTrades().find(data->id);
        const bool isTraded = trade != GetTrades().end();
        out->hp = data->hpGain;
        out->fp = data->fpGain;
        out->sell = isTraded && trade->second.isOdd ? 0 : data->tradePrice;
        out->shopLeast = isTraded ? trade->second.least : 0;
        out->shopMost = isTraded ? trade->second.most : 0;
    }
    out->name = KeepWords(&s_Names, data->labelName);
    out->description = data->contentsLabel != nullptr ? KeepWords(&s_Texts, data->contentsLabel) : nullptr;
    return out->name != nullptr && data->kindOrder >= 0 ? 1 : 0;
}

void portQuizGameItems(int badge, int* first, int* count) {
    const Things& things = GetThings();
    *first = badge != 0 ? 1 : things.badges + 1;
    *count = badge != 0 ? things.badges : things.usable;
}

const char* portQuizGameTattle(int unit) {
    static std::map<std::string, std::string> s_Tattles;
    const ui::hud::MonosiriData* const entry = GetLogEntry(unit);
    return entry != nullptr && entry->tattle != nullptr ? KeepWords(&s_Tattles, entry->tattle) : nullptr;
}

const char* portQuizGamePlaceTag(int unit) {
    // ("nara": all those who are met all over)
    const ui::hud::MonosiriData* const entry = GetLogEntry(unit);
    return entry != nullptr && entry->place != nullptr && !entry->placeEtc && strcmp(entry->place, "menu_monosiri_nara") != 0 &&
                   portQuizGamePlaceName(entry->place) != nullptr
               ? entry->place
               : nullptr;
}

const char* portQuizGamePlaceName(const char* tag) {
    static std::map<std::string, std::string> s_Places;
    return KeepWords(&s_Places, tag);
}

int portQuizGameTunes(void) { return static_cast<int>(sizeof(TUNES) / sizeof(TUNES[0])); }
const PortQuizTune* portQuizGameTune(int i) { return &TUNES[i]; }

int portQuizGameStar(int i) { return GetThings().badges + GetThings().usable + 1 + i; }
int portQuizGamePal(int i) { return PARTNERS[i]; }

const char* portQuizGamePalName(int pal) {
    static std::string s_Names[pouch::PARTY_COUNT];
    if (pal < 1 || pal >= pouch::PARTY_COUNT) {
        return "?";
    }
    s_Names[pal] = modes::GetPartnerName(pal);
    return s_Names[pal].c_str();
}

int portQuizGamePalJoined(int pal) { return pouch::g_PouchData != nullptr && pal > 0 && pal < pouch::PARTY_COUNT && pouch::g_PouchData->party[pal].joined ? 1 : 0; }

int portQuizGameChapters(void) {
    // (bit 0 is the map's, Sweet Treat)
    return pouch::g_PouchData != nullptr ? __builtin_popcount(pouch::g_PouchData->starStones & 0xfeu) : 0;
}

}  // extern "C"

// The badges that stand for several of the game's: a set of twelve, and eight that the player makes.
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "directors_cut/directors_cut.h"
#include "encore/features.h"
#include "framework/package.h"
#include "items.h"
#include "pages/pages.h"
#include "paper_cut/text_tags.h"
#include "pce/files.h"
#include "port/battlex.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"

namespace pce {
namespace new_items {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

const struct {
    const char* id;  // behind "PCE_BADGE_", and behind "NEW_ITEMS_" the label of the name
    const char* look;
    const char* grants[MAX_GRANTS];
} BADGE_SET[] = {
    {"GLASS_CANNON", "ITEM_BADGE_POWER_PLUS", {"ITEM_BADGE_POWER_PLUS", "ITEM_BADGE_POWER_PLUS", "ITEM_BADGE_2BAI_DAMAGE"}},
    {"PAPER_ARMOR", "ITEM_BADGE_BOUGYO_PLUS", {"ITEM_BADGE_BOUGYO_PLUS", "ITEM_BADGE_NAMAKURA_YAIBA"}},
    {"SECOND_WIND", "ITEM_BADGE_HAPPY_HEART", {"ITEM_BADGE_HAPPY_HEART", "ITEM_BADGE_HAPPY_FLOWER"}},
    {"CHARMED_LIFE", "ITEM_BADGE_TAMA_NI_LUCKY", {"ITEM_BADGE_TAMA_NI_LUCKY", "ITEM_BADGE_PINCH_DE_LUCKY"}},
    {"LEECH_FOLD", "ITEM_BADGE_HEART_SUITORU", {"ITEM_BADGE_HEART_SUITORU", "ITEM_BADGE_FLOWER_SUITORU"}},
    {"SHOWSTOPPER", "ITEM_BADGE_SUPER_APPEAL", {"ITEM_BADGE_SUPER_APPEAL", "ITEM_BADGE_SUPER_APPEAL", "ITEM_BADGE_COIN_MODORU"}},
    {"RUSH_HOUR", "ITEM_BADGE_KIKEN_DE_POWER", {"ITEM_BADGE_PINCH_DE_GANBARU", "ITEM_BADGE_KIKEN_DE_POWER"}},
    // In the GameCube version it is Charge with Super Charge. This version has no Super Charge, so it is Charge for both.
    {"CHARGE_KIT", "ITEM_BADGE_CHARGE", {"ITEM_BADGE_CHARGE", "ITEM_BADGE_CHARGE_P"}},
    {"STOMP_KIT", "ITEM_BADGE_TUGITUGI_JUMP", {"ITEM_BADGE_GATSUN_JUMP", "ITEM_BADGE_TUGITUGI_JUMP"}},
    {"HAMMER_KIT", "ITEM_BADGE_GATSUN_NAGURI", {"ITEM_BADGE_GATSUN_NAGURI", "ITEM_BADGE_HAMMER_NAGERU"}},
    {"TREASURE_NOSE", "ITEM_BADGE_ITEM_DERU", {"ITEM_BADGE_HEART_DERU", "ITEM_BADGE_FLOWER_DERU", "ITEM_BADGE_ITEM_DERU"}},
    {"PAPER_SHIELD", "ITEM_BADGE_BOUGYO_PLUS_P", {"ITEM_BADGE_BOUGYO_PLUS_P", "ITEM_BADGE_PINCH_DE_LUCKY_P"}},
};

/** The numbers of the badges in the GameCube version: a badge's code is made of them, so it is good in both. */
const struct {
    int number;
    const char* id;
} NUMBERS[] = {
    {0xf0, "ITEM_BADGE_GATSUN_JUMP"},
    {0xf1, "ITEM_BADGE_TUGITUGI_JUMP"},
    {0xf2, "ITEM_BADGE_RENZOKU_JUMP"},
    {0xf3, "ITEM_BADGE_TATSUMAKI_JUMP"},
    {0xf4, "ITEM_BADGE_MINIMINI_FUMI"},
    {0xf5, "ITEM_BADGE_NEMURASE_FUMI"},
    {0xf6, "ITEM_BADGE_FUNYAFUNYA_JUMP"},
    {0xf7, "ITEM_BADGE_GATSUN_NAGURI"},
    {0xf8, "ITEM_BADGE_JISHIN_HAMMER"},
    {0xf9, "ITEM_BADGE_HAMMER_NAGERU"},
    {0xfa, "ITEM_BADGE_TSURANUKI_NAGURI"},
    {0xfb, "ITEM_BADGE_CONFUSE_HAMMER"},
    {0xfc, "ITEM_BADGE_FIRE_NAGURI"},
    {0xfd, "ITEM_BADGE_ICE_NAGURI"},
    {0xfe, "ITEM_BADGE_2KAI_ITEM"},
    {0xff, "ITEM_BADGE_2KAI_ITEM_P"},
    {0x100, "ITEM_BADGE_CHARGE"},
    {0x101, "ITEM_BADGE_CHARGE_P"},
    {0x102, "ITEM_BADGE_SUPER_APPEAL"},
    {0x103, "ITEM_BADGE_SUPER_APPEAL_P"},
    {0x104, "ITEM_BADGE_POWER_PLUS"},
    {0x105, "ITEM_BADGE_POWER_PLUS_P"},
    {0x106, "ITEM_BADGE_MOROHA_NO_YAIBA"},
    {0x107, "ITEM_BADGE_MOROHA_NO_YAIBA_P"},
    {0x108, "ITEM_BADGE_ITI_KA_BATI_KA"},
    {0x10a, "ITEM_BADGE_KIKEN_DE_POWER"},
    {0x10b, "ITEM_BADGE_KIKEN_DE_POWER_P"},
    {0x10c, "ITEM_BADGE_PINCH_DE_GANBARU"},
    {0x10d, "ITEM_BADGE_PINCH_DE_GANBARU_P"},
    {0x10e, "ITEM_BADGE_NAMAKURA_YAIBA"},
    {0x10f, "ITEM_BADGE_NAMAKURA_YAIBA_P"},
    {0x110, "ITEM_BADGE_PINCH_DE_MAMORU"},
    {0x111, "ITEM_BADGE_PINCH_DE_MAMORU_P"},
    {0x112, "ITEM_BADGE_BOUGYO_PLUS"},
    {0x113, "ITEM_BADGE_BOUGYO_PLUS_P"},
    {0x114, "ITEM_BADGE_NICE_DE_BOUGYO"},
    {0x115, "ITEM_BADGE_NICE_DE_BOUGYO_P"},
    {0x116, "ITEM_BADGE_HEART_FUERU"},
    {0x117, "ITEM_BADGE_HEART_FUERU_P"},
    {0x118, "ITEM_BADGE_FLOWER_FUERU"},
    {0x119, "ITEM_BADGE_FLOWER_SETUYAKU"},
    {0x11a, "ITEM_BADGE_FLOWER_SETUYAKU_P"},
    {0x11b, "ITEM_BADGE_ICENO_CHIKARA"},
    {0x11c, "ITEM_BADGE_TOGE_WO_GUARD"},
    {0x11d, "ITEM_BADGE_ITUMO_GENKI"},
    {0x11e, "ITEM_BADGE_ITUMO_GENKI_P"},
    {0x11f, "ITEM_BADGE_BIRIBIRI"},
    {0x120, "ITEM_BADGE_2BAI_DAMAGE"},
    {0x121, "ITEM_BADGE_JUMP_ONLY"},
    {0x122, "ITEM_BADGE_HAMMER_ONLY"},
    {0x123, "ITEM_BADGE_DAMAGE_GAESHI"},
    {0x124, "ITEM_BADGE_HAPPY_HEART"},
    {0x125, "ITEM_BADGE_HAPPY_HEART_P"},
    {0x126, "ITEM_BADGE_HAPPY_FLOWER"},
    {0x127, "ITEM_BADGE_HEART_SUITORU"},
    {0x128, "ITEM_BADGE_HEART_SUITORU_P"},
    {0x129, "ITEM_BADGE_FLOWER_SUITORU"},
    {0x12b, "ITEM_BADGE_PINCH_DE_LUCKY"},
    {0x12c, "ITEM_BADGE_PINCH_DE_LUCKY_P"},
    {0x12d, "ITEM_BADGE_TAMA_NI_LUCKY"},
    {0x12e, "ITEM_BADGE_TAMA_NI_LUCKY_P"},
    {0x12f, "ITEM_BADGE_KEKKOU_LUCKY"},
    {0x131, "ITEM_BADGE_COIN_MODORU"},
    {0x132, "ITEM_BADGE_DAMAGE_FLOWER"},
    {0x134, "ITEM_BADGE_QUICK_CHANGE"},
    {0x135, "ITEM_BADGE_HP_MIERU"},
    {0x136, "ITEM_BADGE_TIMING_OSHIEERU"},
    {0x137, "ITEM_BADGE_HEART_DERU"},
    {0x138, "ITEM_BADGE_FLOWER_DERU"},
    {0x139, "ITEM_BADGE_COIN_COIN"},
    {0x13a, "ITEM_BADGE_ITEM_DERU"},
    {0x13b, "ITEM_BADGE_PIKKYORO_P"},
    {0x13c, "ITEM_BADGE_PIKKYORO_B"},
    {0x13d, "ITEM_BADGE_PIKKYORO_R"},
    {0x13e, "ITEM_BADGE_PIKKYORO_Y"},
    {0x13f, "ITEM_BADGE_PIKKYORO_G"},
    {0x140, "ITEM_BADGE_SENSEI_SARENAI"},
    {0x141, "ITEM_BADGE_YATTUKE_ATTACK"},
    {0x142, "ITEM_BADGE_YATTUKE_TOUCH"},
    {0x143, "ITEM_BADGE_NORONORO_ARUUKU"},
    {0x144, "ITEM_BADGE_AC_EASY"},
    {0x145, "ITEM_BADGE_AC_DIFFICULT"},
    {0x146, "ITEM_BADGE_NANIKA_LUCKY"},
    {0x147, "ITEM_BADGE_SUPER_EMBLEM_L"},
    {0x148, "ITEM_BADGE_SUPER_EMBLEM_W"},
    {0x149, "ITEM_BADGE_3KAI_ITEM"},
};

const size_t MADE_COUNT = PORT_BADGE_CUSTOM_COUNT;
const size_t NAME_LENGTH = 30;
const char CODE_START[] = "PCBADGE1:";
const char DEFAULT_LOOK[] = "ITEM_BADGE_POWER_PLUS";

/** A badge of the player's; with no grants the place is empty. */
struct Made {
    std::string name;  // empty: named after its place
    std::vector<std::string> grants;
    std::string look = DEFAULT_LOOK;
};
Made s_Made[MADE_COUNT];

std::string GetMadeId(size_t slot) { return "PCE_MADE_" + std::to_string(slot + 1); }
std::string GetMadeLabel(size_t slot) { return "NEW_ITEMS_MADE_" + std::to_string(slot + 1); }

// The letters of the code: base 64 with '-' and '_'.
const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

bool Decode(const std::string& code, std::string* text) {
    unsigned value = 0;
    int bits = 0;
    text->clear();
    for (char c : code) {
        const char* at = c != '\0' ? strchr(LETTERS, c) : nullptr;
        if (at == nullptr) {
            return false;
        }
        value = value << 6 | static_cast<unsigned>(at - LETTERS);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            *text += static_cast<char>(value >> bits & 0xff);
        }
    }
    return true;
}

int GetNumber(const std::string& id) {
    for (const auto& entry : NUMBERS) {
        if (id == entry.id) {
            return entry.number;
        }
    }
    return 0;
}

std::string GetIdOfNumber(int number) {
    for (const auto& entry : NUMBERS) {
        if (number == entry.number) {
            return entry.id;
        }
    }
    return "";
}

/** Cuts the text to `size` bytes, not in the middle of a letter. */
void CutName(std::string* name, size_t size) {
    if (name->size() > size) {
        while (size > 0 && (static_cast<unsigned char>((*name)[size]) & 0xc0) == 0x80) {
            size--;
        }
        name->resize(size);
    }
}

/** A badge's code: "NAME|EFFECT,EFFECT..|LOOK", encoded. */
bool ReadCode(const std::string& typed, Made* made) {
    std::string code, text;
    for (char c : typed) {
        if (!strchr(" \t\r\n", c)) {
            code += c;
        }
    }
    const size_t start = code.find(CODE_START);
    if (start == std::string::npos || !Decode(code.substr(start + sizeof(CODE_START) - 1), &text)) {
        return false;
    }
    // The name may have a '|' of its own: the last two end the parts.
    const size_t second = text.rfind('|');
    const size_t first = second == std::string::npos || second == 0 ? std::string::npos : text.rfind('|', second - 1);
    if (first == std::string::npos) {
        return false;
    }
    Made read;
    read.name = text.substr(0, first);
    // A tag of the message window or a new line in a name would spoil the lists it stands in.
    read.name.erase(std::remove_if(read.name.begin(), read.name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }), read.name.end());
    CutName(&read.name, NAME_LENGTH);
    std::stringstream effects(text.substr(first + 1, second - first - 1));
    for (std::string effect; std::getline(effects, effect, ',') && read.grants.size() < static_cast<size_t>(MAX_GRANTS);) {
        const std::string id = GetIdOfNumber(atoi(effect.c_str()));
        if (IsUsable(id)) {
            read.grants.push_back(id);
        }
    }
    const std::string look = GetIdOfNumber(atoi(text.c_str() + second + 1));
    if (read.grants.empty()) {
        return false;
    }
    read.look = IsUsable(look) ? look : read.grants[0];
    *made = read;
    return true;
}

/**
 * What Paper Cut's badge maker (extern/paper_cut/settings/features/battlex.cpp) has in a place: the effects are settings, and
 * the name is in the file of the page.
 */
Made GetFromPage(size_t slot) {
    short grants[PORT_BADGE_GRANTS] = {};
    int icon = 0;
    const int count = portBadgeMakerGet(static_cast<int>(slot), grants, &icon);
    Made made;
    for (int i = 0; i < count; i++) {
        const std::string id = GetIdOfNumber(grants[i]);
        if (IsUsable(id)) {
            made.grants.push_back(id);
        }
    }
    if (!made.grants.empty()) {
        const std::string look = GetIdOfNumber(icon);
        made.look = IsUsable(look) ? look : made.grants[0];
        made.name = portBadgeMakerName(static_cast<int>(slot));
    }
    return made;
}

/** Reads the names, as the page does when it is opened: the merchant has the badges before that. */
void ReadNames() {
    namespace stdfs = std::filesystem;
    std::error_code error;
    const stdfs::path file = stdfs::u8path(portSettingsUserPath()) / "badges.txt";
    // The file of the badge maker that this game had before Paper Cut's: the same lines, taken over once.
    const stdfs::path old = stdfs::u8path(files::GetSaveDirectory()) / "badges.txt";
    const bool isTakenOver = !stdfs::exists(file, error) && stdfs::exists(old, error) && stdfs::copy_file(old, file, error);
    std::ifstream stream(file);
    for (std::string line; std::getline(stream, line);) {
        const int slot = atoi(line.c_str()) - 1;
        Made made;
        if (slot < 0 || slot >= static_cast<int>(MADE_COUNT) || !ReadCode(line, &made)) {
            continue;
        }
        portBadgeMakerSetName(slot, made.name.c_str());
        short grants[PORT_BADGE_GRANTS] = {};
        int icon = 0;
        if (isTakenOver && portBadgeMakerGet(slot, grants, &icon) == 0) {
            for (size_t i = 0; i < made.grants.size(); i++) {
                grants[i] = static_cast<short>(GetNumber(made.grants[i]));
            }
            portBadgeMakerSet(slot, grants, GetNumber(made.look));
        }
    }
    if (isTakenOver) {
        portSettingsSave();
    }
}

void PutMade(size_t slot) {
    const Made& made = s_Made[slot];
    const s32 bp = GetBp(made.grants);
    PutBadge({GetMadeId(slot), made.look, GetMadeLabel(slot), made.grants, bp, GetPrice(bp), true});
}

/** The texts of the player's badges. The game's own names must be there, so not before a file is played. */
void WriteMadeTexts(size_t slot) {
    const Made& made = s_Made[slot];
    const std::string label = GetMadeLabel(slot);
    features::SetText(label, made.name.empty() ? Format("NEW_ITEMS_MADE_NAME", {Number(static_cast<s32>(slot) + 1)}) : features::ToWide(made.name));
    features::SetText(label + "_ABOUT", made.grants.empty() ? GetText("NEW_ITEMS_MADE_EMPTY") : Format("NEW_ITEMS_MADE_DOES", {GetNames(made.grants, u", ")}));
}

}  // namespace

void AddBadges() {
    for (const auto& entry : BADGE_SET) {
        Badge badge;
        badge.id = std::string("PCE_BADGE_") + entry.id;
        badge.look = entry.look;
        badge.label = std::string("NEW_ITEMS_") + entry.id;
        badge.hasMenuText = true;
        for (const char* grant : entry.grants) {
            if (grant != nullptr) {
                badge.grants.push_back(grant);
            }
        }
        badge.bp = GetBp(badge.grants);
        badge.price = GetPrice(badge.bp);
        PutBadge(badge);
    }
    ReadNames();
    for (size_t i = 0; i < MADE_COUNT; i++) {
        s_Made[i] = GetFromPage(i);
        // An empty place has a row too: Mario may still have the badge that was there.
        PutMade(i);
    }
}

std::vector<std::string> GetStock() {
    std::vector<std::string> stock = directors_cut::GetStock();
    if (pce_GetOption("new_items.badges") != 0) {
        for (const auto& entry : BADGE_SET) {
            stock.push_back(std::string("PCE_BADGE_") + entry.id);
        }
    }
    for (size_t i = 0; i < MADE_COUNT; i++) {
        if (!s_Made[i].grants.empty()) {
            stock.push_back(GetMadeId(i));
        }
    }
    return stock;
}

void TakeMadeBadges() {
    for (size_t i = 0; i < MADE_COUNT; i++) {
        const Made made = GetFromPage(i);
        if (made.name != s_Made[i].name || made.grants != s_Made[i].grants || made.look != s_Made[i].look) {
            s_Made[i] = made;
            PutMade(i);
            WriteMadeTexts(i);
        }
    }
}

/** The list of all new badges with what they are made of and where they come from; nothing can be changed in it. */
void OpenList() {
    Page page;
    page.text = [] { return GetText("NEW_ITEMS_LIST_TEXT"); };
    page.rows = [] {
        std::vector<std::string> ids;
        for (const auto& entry : BADGE_SET) {
            ids.push_back(std::string("PCE_BADGE_") + entry.id);
        }
        for (size_t i = 0; i < MADE_COUNT; i++) {
            if (!s_Made[i].grants.empty()) {
                ids.push_back(GetMadeId(i));
            }
        }
        for (const std::string& id : pouch::g_PouchData->haveBadges) {
            if (IsFolded(id)) {
                ids.push_back(id);
            }
        }
        std::vector<Row> rows;
        for (const std::string& id : ids) {
            rows.push_back({GetName(id), [id] {
                const wld::fld::data::ItemData* row = GetRow(id);
                const bool isMade = id.compare(0, 9, "PCE_MADE_") == 0;
                const char* from = IsFolded(id) ? "NEW_ITEMS_FROM_FOLDING" : isMade ? "NEW_ITEMS_FROM_MAKER" : "NEW_ITEMS_FROM_SET";
                pages::OpenText(Format("NEW_ITEMS_LIST_BADGE", {GetName(id), Number(row->needBp), GetText(row->contentsLabel), GetText(from)}));
            }});
        }
        return rows;
    };
    pages::Open(page);
}

/** In the Start menu the description also says where the badge came from. Written again when the language is another. */
void WriteMenuTexts() {
    static std::u16string s_Written[sizeof(BADGE_SET) / sizeof(BADGE_SET[0]) + MADE_COUNT];
    size_t at = 0;
    const auto write = [&at](const std::string& label, const char* from) {
        const std::u16string text = GetText((label + "_ABOUT").c_str()) + u"\n" + pce::paper_cut::ToGameText(portTr(from));
        if (text != s_Written[at]) {
            s_Written[at] = text;
            features::SetText(label + "_MENU", text);
        }
        at++;
    };
    for (const auto& entry : BADGE_SET) {
        write(std::string("NEW_ITEMS_") + entry.id, "From the badge folder in Rogueport's plaza.");
    }
    for (size_t i = 0; i < MADE_COUNT; i++) {
        write(GetMadeLabel(i), "Your design, folded by the badge folder.");
    }
}

void WriteTexts() {
    for (size_t i = 0; i < MADE_COUNT; i++) {
        WriteMadeTexts(i);
    }
}

}  // namespace new_items
}  // namespace pce

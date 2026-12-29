// Carries the file that is played over into a save of the GameCube version: Paper Cut's own, or one of an emulator's in the
// folder "import". It is convert.cpp read the other way round and carries the same: Mario's and the partners' numbers, items,
// badges, letters, the story's place and the flags whose meaning is known in both. What only this version has (its own items, its
// own rooms) stays behind. The save that it goes into is copied away first, and its other files stay as they are.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../paper_cut/comfort_saves.h"
#include "convert.h"
#include "gamecube_save.h"
#include "mode_kit/kit.h"
#include "nn/os/os_Tick.h"
#include "pcc/file.h"
#include "pcc/saves.h"
#include "pcc/story_events.h"
#include "pce/files.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace import_saves {
namespace {

namespace stdfs = std::filesystem;
using features::GetText;
using features::Page;
using features::ToWide;

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "gamecube_tables.inc"

const uint64_t FILE_MAX = 16 << 20;

int FindNumber(const std::string& item) {
    for (const Pair& pair : ITEMS) {
        if (item == pair.name) {
            return pair.number;
        }
    }
    return 0;
}

template <size_t N>
std::vector<int> GetNumbers(const std::string (&from)[N], size_t room) {
    std::vector<int> numbers;
    for (const std::string& item : from) {
        const int number = FindNumber(item);
        if (number != 0 && numbers.size() < room) {
            numbers.push_back(number);
        }
    }
    return numbers;
}

/** In the letters of the release: a byte for each. Letters that it lacks are left out. */
std::string ToLatin(const std::string& text) {
    std::string out;
    for (const char16_t letter : ToWide(text)) {
        if (letter >= 0x20 && letter < 0x100 && (letter < 0x7f || letter >= 0xa0)) {
            out += static_cast<char>(letter);
        }
    }
    return out;
}

/** The number of the event, or of the last one before it that both versions have. */
int GetStory(const std::string& event) {
    int number = 0;
    for (const pcc::story::StoryEvent& known : pcc::story::STORY_EVENTS) {
        if (event == known.name) {
            return known.number;
        }
        // (their names stand in their order)
        if (event.compare(known.name) > 0) {
            number = known.number;
        }
    }
    return number;
}

void SetFlag(std::vector<uint8_t>* flags, int number) {
    const size_t at = static_cast<size_t>(number / 32 * 4 + 3 - number % 32 / 8);
    if (at < flags->size()) {
        (*flags)[at] |= static_cast<uint8_t>(1 << number % 8);
    }
}

std::string GetFolder(const char* name) { return (stdfs::u8path(files::GetSaveDirectory()) / name).u8string(); }

void Say(const std::u16string& text) {
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<Page::Row>(); };
    features::OpenPage(page);
}

/** The save in the bytes of a .gci file, which has nothing around it. */
bool ReadSave(const std::string& path, GameCubeSave* save) {
    std::vector<uint8_t> bytes;
    if (!pcc::ReadFile(path, &bytes, FILE_MAX)) {
        return false;
    }
    const std::vector<GameCubeSave> saves = FindGameCubeSaves(bytes);
    if (saves.size() != 1 || saves[0].bytes != bytes) {
        return false;
    }
    *save = saves[0];
    return true;
}

std::u16string GetFileName(int index) { return GetText("IMPORT_SAVES_FILE", {ToWide(std::to_string(index + 1))}); }

void PutIn(const std::string& path, int index) {
    // Read again: the other game may have saved since the page was opened.
    GameCubeSave save;
    std::string why = "the save can't be read";
    bool isDone = false;
    if (ReadSave(path, &save) && WriteGameCubeFile(&save, index, MakeGameCubeFile())) {
        const stdfs::path file = stdfs::u8path(path);
        pcc::saves::Store::Options options;
        options.folder = file.parent_path().u8string();
        options.backups = GetFolder("backups_gamecube");
        options.keep = 0;  // each is a save the player had: none is taken away
        options.maxBytes = FILE_MAX;
        options.check = [](const std::string&, const std::vector<uint8_t>& bytes) {
            return FindGameCubeSaves(bytes).empty() ? std::string("the save is damaged") : std::string();
        };
        pcc::saves::Store store(options);
        isDone = store.Replace(file.filename().u8string(), save.bytes, &why);
    }
    fprintf(stderr, "[export] file %d of the GameCube game: %s\n", index + 1, isDone ? "done" : why.c_str());
    features::CloseAllPages();
    Say(isDone ? GetText("IMPORT_SAVES_OUT_DONE", {GetFileName(index)}) : GetText("IMPORT_SAVES_FAILED", {ToWide(why)}));
}

void OpenTargets(const std::string& path) {
    GameCubeSave save;
    if (!ReadSave(path, &save)) {
        Say(GetText("IMPORT_SAVES_NONE"));
        return;
    }
    std::vector<Page::Row> rows;
    for (int i = 0; i < GAMECUBE_FILES; i++) {
        const std::u16string text = DescribeFile(GetFileName(i), ReadGameCubeFile(save, i));
        rows.push_back({text, [path, i, text] {
            Page ask;
            ask.text = [text] { return GetText("IMPORT_SAVES_ASK", {text}); };
            ask.rows = [path, i] { return std::vector<Page::Row>{{GetText("IMPORT_SAVES_YES"), [path, i] { PutIn(path, i); }}}; };
            features::OpenPage(ask);
        }});
    }
    Page page;
    page.text = [] { return GetText("IMPORT_SAVES_OUT_TARGET"); };
    page.rows = [rows] { return rows; };
    features::OpenPage(page);
}

}  // namespace

GameCubeFile MakeGameCubeFile() {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    GameCubeFile file;
    file.state = GameCubeFile::GOOD;
    file.story = GetStory(pouch.gswEvent);
    file.map = pouch.mapName;
    if (const wld::fld::player::Player* const player = features::GetPlayer()) {
        const math::Vec3 at = modes::FromRoom(pouch.mapName, player->m_Position);
        file.x = at.get_x();
        file.y = at.get_y();
        file.z = at.get_z();
    }
    file.partner = pouch.followingParty > 0 && pouch.followingParty < 8 ? pouch.followingParty : 0;
    file.seconds = static_cast<double>(pouch.playTime) / static_cast<double>(nn::os::GetSystemTickFrequency());
    // (the console's clock shows the player's own time and counts from the year 2000)
    const time_t now = time(nullptr);
    if (const tm* const local = localtime(&now)) {
        tm asWorldTime = *local;
#if defined(_WIN32)
        file.saveTime = static_cast<int64_t>(_mkgmtime(&asWorldTime)) - 946684800;
#else
        file.saveTime = static_cast<int64_t>(timegm(&asWorldTime)) - 946684800;
#endif
    }
    for (size_t i = 1; i < 8 && i < static_cast<size_t>(pouch::PARTY_COUNT); i++) {
        const pouch::PouchParty& from = pouch.party[i];
        // The GameCube version's own numbers for each of a partner's levels.
        static const int HP[8][3] = {{0, 0, 0}, {10, 20, 30}, {10, 15, 25}, {20, 30, 40}, {10, 20, 30}, {15, 25, 35}, {15, 20, 30}, {15, 20, 25}};
        GameCubePartner& to = file.party[i];
        to.joined = from.joined;
        to.away = from.away;
        to.color = from.color;
        to.level = std::max(0, std::min(2, static_cast<int>(from.lv)));
        to.baseMaxHp = HP[i][to.level];
        to.maxHp = to.baseMaxHp + std::max(0, from.maxHp - from.maxHpBase);
        to.hp = std::max(0, std::min(to.maxHp, static_cast<int>(from.hp)));
    }
    file.hp = pouch.hp;
    file.maxHp = pouch.maxHp;
    file.fp = pouch.fp;
    file.maxFp = pouch.maxFp;
    file.coins = pouch.coin;
    file.starPower = pouch.ap;
    file.maxStarPower = pouch.maxAp;
    file.audience = pouch.audienceCount;
    file.rank = pouch.starRank;
    file.level = pouch.level;
    file.stars = pouch.starStones;
    file.baseMaxHp = pouch.maxHpBase;
    file.baseMaxFp = pouch.maxFpBase;
    file.freeBp = pouch.unallocatedBp;
    file.maxBp = pouch.maxBp;
    file.starPoints = pouch.starPoint;
    file.starPieces = pouch.starPiece;
    file.shineSprites = pouch.superCoin;
    file.jumpRecord = pouch.renzokuJumpRecord;
    file.shopPoints = pouch.shopPoint;
    file.shopRewards = pouch.shopPointExchanged;
    file.charmCount = pouch.majinaiCount;
    file.charmTurns = pouch.majinaiLeft;
    file.charmKind = pouch.majinaiEffect;
    file.bowserCoins = pouch.koopaWork.coin;
    file.bowserScore = pouch.koopaWork.score;
    file.parlorKept = pouch.yuugijouWork.monteKeep;
    file.parlorTokens = pouch.yuugijouWork.monte;
    file.bootsLevel = pouch.getBootsLv();
    file.hammerLevel = pouch.getHammerLv();
    file.keyItems = GetNumbers(pouch.keyItems, 121);
    file.items = GetNumbers(pouch.haveItems, 20);
    file.storedItems = GetNumbers(pouch.keepItems, 32);
    // A worn badge has the same place in both lists.
    for (int i = 0; i < pouch::BADGE_COUNT; i++) {
        const int number = FindNumber(pouch.haveBadges[i]);
        if (number != 0 && file.badges.size() < 200) {
            file.badges.push_back(number);
            file.wornBadges.push_back(pouch.equipBadges[i] == pouch.haveBadges[i] ? number : 0);
        }
    }
    for (int i = 0; i < pouch::MAIL_COUNT; i++) {
        for (int number = 0; number < 44; number++) {
            if (MAILS[number] != nullptr && pouch.mails[i] == MAILS[number]) {
                file.letters.push_back({number, pouch.mailOpen[i]});
            }
        }
    }
    file.yoshi = ToLatin(pouch.getYoshiName());

    file.flags.resize(0x400);
    file.words.resize(0x800);
    for (const Pair& flag : FLAGS) {
        if (pouch::g_Switch->getGswf(flag.name)) {
            SetFlag(&file.flags, flag.number);
        }
    }
    for (const Pair& word : WORDS) {
        file.words[static_cast<size_t>(word.number)] = static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(pouch::g_Switch->getGsw(word.name)))));
    }
    return file;
}

void OpenExport() {
    if (!HasMap(MakeGameCubeFile())) {
        Say(GetText("IMPORT_SAVES_OUT_NO_MAP"));
        return;
    }
    std::vector<Page::Row> rows;
    const std::string paperCut = GetPaperCutFolder();
    const struct {
        char release;
        const char* folder;
    } CARDS[] = {{'E', "USA"}, {'P', "EUR"}, {'J', "JAP"}};
    for (const auto& card : CARDS) {
        const std::string path = paperCut + "/" + card.folder + "/Card A/01-G8M" + card.release + "-mariost_save_file.gci";
        if (!paperCut.empty() && pcc::GetFileKind(path) == pcc::KIND_FILE) {
            const std::u16string release = GetText(std::string("IMPORT_SAVES_RELEASE_") + card.release);
            rows.push_back({GetText("IMPORT_SAVES_PAPER_CUT", {release}), [path] { OpenTargets(path); }});
        }
    }
    std::vector<stdfs::path> found;
    std::error_code error;
    const std::string folder = GetFolder("import");
    pcc::MakeFolder(folder);
    for (stdfs::directory_iterator it(stdfs::u8path(folder), error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() == ".gci") {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end());
    for (const stdfs::path& path : found) {
        rows.push_back({path.filename().u16string(), [path] { OpenTargets(path.u8string()); }});
    }
    if (rows.empty()) {
        Say(GetText("IMPORT_SAVES_OUT_NONE"));
        return;
    }
    Page page;
    page.text = [] { return GetText("IMPORT_SAVES_OUT_WHERE"); };
    page.rows = [rows] { return rows; };
    features::OpenPage(page);
}

}  // namespace import_saves
}  // namespace pce

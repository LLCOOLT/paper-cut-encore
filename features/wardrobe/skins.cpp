// The player's folder "skins" in the save folder, and the pages to choose from it. A character here is made of pieces of
// paper, each with a picture. A skin has other pictures for some of them; the pieces move as they always do.
//
//   skins/NAME/character.txt        name = Vampire
//                                   author = Somebody
//                                   base = goombella
//   skins/NAME/FILE/TEXTURE.png     one picture: the game's texture TEXTURE of its file FILE, in any size
//
// "Pictures to paint on" makes such a folder with the game's own pictures of a character, for the player to change. It stays
// with the player: those pictures belong to the game.
//
// The partners' skins are in Paper Cut's list (port/costume.h) and chosen in its Wardrobe: its own skins are models of the
// GameCube game, these are pictures, so its folders are left out here. The choice for Mario and those he can be played as is
// in "wardrobe_skins.txt" in the save folder: "mario = NAME".
#include "skins.h"

#include <stdio.h>

#include <algorithm>
#include <exception>
#include <fstream>
#include <mutex>
#include <set>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "pce/files.h"
#include "png.h"
#include "port/costume.h"

namespace pce {
namespace wardrobe {
namespace {

namespace stdfs = std::filesystem;
using features::GetText;
using features::Page;
using features::ToWide;

const char CHOICES_FILE[] = "wardrobe_skins.txt";
const char* const CHARACTERS[] = {"mario",   "goombella", "koops", "flurrie", "yoshi", "vivian",
                                  "bobbery", "mowz",      "luigi", "peach",   "bowser"};
// By Paper Cut's number of the partner; the first is nobody.
const char* const PARTNERS[] = {"", "goombella", "koops", "bobbery", "yoshi", "flurrie", "vivian", "mowz"};
const int PARTNER_COUNT = sizeof(PARTNERS) / sizeof(PARTNERS[0]);

int GetPartner(const std::string& who) {
    for (int i = 1; i < PARTNER_COUNT; i++) {
        if (who == PARTNERS[i]) {
            return i;
        }
    }
    return 0;
}

stdfs::path GetFolder() { return stdfs::u8path(files::GetSaveDirectory()) / "skins"; }

std::string ToSmall(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

/** Splits "KEY = VALUE", with or without spaces. False: it is no such line. */
bool Split(const std::string& line, std::string* key, std::string* value) {
    const size_t equals = line.find('=');
    if (equals == std::string::npos || line[0] == '#') {
        return false;
    }
    const auto trim = [](const std::string& text) {
        const size_t start = text.find_first_not_of(" \t\r"), end = text.find_last_not_of(" \t\r");
        return start == std::string::npos ? std::string() : text.substr(start, end - start + 1);
    };
    *key = trim(line.substr(0, equals));
    *value = trim(line.substr(equals + 1));
    return true;
}

std::shared_ptr<const Skin> ReadSkin(const stdfs::path& folder) {
    std::shared_ptr<Skin> skin(new Skin);
    skin->folder = folder.filename().u8string();
    skin->name = ToName(skin->folder);
    std::ifstream file(folder / "character.txt", std::ios::binary);
    std::string key, value;
    for (std::string line; std::getline(file, line);) {
        if (Split(line, &key, &value) && !value.empty()) {
            if (key == "base") {
                skin->who = value;
            } else if (key == "name" || key == "author") {
                (key == "name" ? skin->name : skin->author) = ToName(value);
            }
        }
    }
    const bool isKnown = std::any_of(std::begin(CHARACTERS), std::end(CHARACTERS), [&](const char* who) { return skin->who == who; });
    if (!isKnown) {
        fprintf(stderr, "[skins] %s: its character.txt names no character as its base\n", skin->folder.c_str());
        return nullptr;
    }
    std::error_code error;
    for (stdfs::recursive_directory_iterator it(folder, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        if (ToSmall(it->path().extension().u8string()) == ".png") {
            skin->pictures[ToSmall(it->path().parent_path().filename().u8string() + "/" + it->path().stem().u8string())] = it->path();
        }
    }
    return skin;
}

/** Never destroyed: threads that load files may ask until the very end. */
struct State {
    std::mutex mutex;
    std::vector<std::shared_ptr<const Skin>> skins;
    std::map<std::string, std::string> choices;  // the skin's folder, by character
    std::map<std::string, int> numbers;          // in Paper Cut's list, by folder; it only ever grows

    State() {
        read();
        std::string key, value;
        for (const std::string& line : features::ReadLines(CHOICES_FILE)) {
            if (Split(line, &key, &value)) {
                choices[key] = value;
            }
        }
    }

    void read() {
        skins.clear();
        std::error_code error;
        for (stdfs::directory_iterator it(GetFolder(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
            std::error_code isUnknown;  // one entry that can't be looked at doesn't end the list
            if (!it->is_directory(isUnknown)) {
                continue;
            }
            try {
                if (std::shared_ptr<const Skin> skin = ReadSkin(it->path())) {
                    skins.push_back(skin);
                }
            } catch (const std::exception& problem) {
                // Windows allows file names that are no text.
                fprintf(stderr, "[skins] a folder is left out: %s\n", problem.what());
            }
        }
        std::sort(skins.begin(), skins.end(), [](const auto& a, const auto& b) { return a->folder < b->folder; });
    }

    /** Puts the partners' new ones into Paper Cut's list. On the game's own thread. */
    void list() {
        for (const auto& skin : skins) {
            const int partner = GetPartner(skin->who), number = portSkinCount();
            if (partner == 0 || numbers.count(skin->folder) != 0) {
                continue;
            }
            // The name decides which one is chosen, so two folders with the same one would be the same choice.
            portSkinAddPack((skin->name + (skin->name == skin->folder ? "" : " (" + skin->folder + ")")).c_str(), "", partner, -1);
            if (portSkinCount() > number) {
                numbers[skin->folder] = number;
            }
        }
    }
};
State& GetState() {
    static State* s_State = new State;
    return *s_State;
}

void Choose(const std::string& who, const std::string& folder) {
    if (const int partner = GetPartner(who)) {
        int wanted = -1;
        {
            std::lock_guard<std::mutex> lock(GetState().mutex);
            const auto number = GetState().numbers.find(folder);
            wanted = number != GetState().numbers.end() ? number->second : -1;
        }
        for (int i = 0; i <= portSkinCountFor(partner) && portSkinOf(partner) != wanted; i++) {
            portSkinStep(partner, 1);
        }
        return;
    }
    std::map<std::string, std::string> choices = GetSkinChoices();
    choices[who] = folder;
    SetSkinChoices(choices);
}

std::u16string GetCharacterName(const std::string& who) { return GetText("WARDROBE_SKINS_WHO_" + features::ToCapitals(who)); }

/** The skins for one character. */
void OpenCharacter(const std::string& who) {
    Page page;
    page.text = [who] {
        const std::shared_ptr<const Skin> skin = GetSkin(who.c_str());
        if (skin == nullptr) {
            return GetText("WARDROBE_SKINS_OWN", {GetCharacterName(who)});
        }
        return skin->author.empty() ? GetText("WARDROBE_SKINS_WORN", {GetCharacterName(who), ToWide(skin->name)})
                                    : GetText("WARDROBE_SKINS_WORN_BY", {GetCharacterName(who), ToWide(skin->name), ToWide(skin->author)});
    };
    page.rows = [who] {
        std::vector<Page::Row> rows = {{GetText("WARDROBE_SKINS_ORIGINAL"), [who] { Choose(who, ""); }}};
        std::lock_guard<std::mutex> lock(GetState().mutex);
        for (const auto& skin : GetState().skins) {
            if (skin->who == who) {
                rows.push_back({ToWide(skin->name), [who, folder = skin->folder] { Choose(who, folder); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

void OpenMessage(const std::u16string& text) {
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<Page::Row>(); };
    features::OpenPage(page);
}

/** Writes the game's own pictures of a character into a new folder. */
void MakeFolder(const std::string& who) {
    std::error_code error;
    std::string name;
    for (int i = 1; name.empty(); i++) {
        name = "my " + who + " " + std::to_string(i);
        if (stdfs::exists(GetFolder() / stdfs::u8path(name), error)) {
            name.clear();
        }
    }
    const stdfs::path folder = GetFolder() / stdfs::u8path(name);
    int count = 0;
    std::set<std::string> written;
    ForEachOwnPicture(who, [&](const Image& image) {
        png::Picture picture;
        // The same file can be loaded more than once.
        if (written.insert(std::string(image.file) + "/" + image.name).second && ReadPicture(image, &picture)) {
            const stdfs::path place = folder / stdfs::u8path(image.file);
            stdfs::create_directories(place, error);
            count += png::Write(place / stdfs::u8path(std::string(image.name) + ".png"), picture);
        }
    });
    if (count != 0) {
        std::ofstream(folder / "character.txt", std::ios::binary) << "name = " << name << "\nauthor =\nbase = " << who << "\n";
        std::lock_guard<std::mutex> lock(GetState().mutex);
        GetState().read();
    }
    OpenMessage(count != 0 ? GetText("WARDROBE_SKINS_MADE", {ToWide(std::to_string(count)), ToWide("skins/" + name)})
                           : GetText("WARDROBE_SKINS_NOT_MADE"));
}

features::OnButton s_Choose("wardrobe_skins.choose", [] {
    Page page;
    page.text = [] {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        return GetText(GetState().skins.empty() ? "WARDROBE_SKINS_NONE" : "WARDROBE_SKINS_LIST");
    };
    page.rows = [] {
        std::vector<Page::Row> rows;
        for (const char* who : CHARACTERS) {
            bool isAny = false;
            {
                std::lock_guard<std::mutex> lock(GetState().mutex);
                for (const auto& skin : GetState().skins) {
                    isAny |= skin->who == who;
                }
            }
            if (isAny) {
                const std::shared_ptr<const Skin> skin = GetSkin(who);
                rows.push_back({GetCharacterName(who) + u": " + (skin != nullptr ? ToWide(skin->name) : GetText("WARDROBE_SKINS_ORIGINAL")),
                                [who] { OpenCharacter(who); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
});

features::OnButton s_Paint("wardrobe_skins.paint", [] {
    std::set<std::string> loaded;
    ForEachOwnPicture("", [&loaded](const Image& image) { loaded.insert(GetWho(*FindLook(image.file))); });
    Page page;
    page.text = [] { return GetText("WARDROBE_SKINS_WHOSE"); };
    page.rows = [loaded] {
        std::vector<Page::Row> rows;
        for (const char* who : CHARACTERS) {
            if (loaded.count(who) != 0) {
                rows.push_back({GetCharacterName(who), [who] { MakeFolder(who); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
});

// The new skins are other objects than the old ones, so live.cpp changes the characters that wear one again.
features::OnButton s_Read("wardrobe_skins.read", [] {
    size_t count;
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        GetState().read();
        count = GetState().skins.size();
    }
    OpenMessage(GetText("WARDROBE_SKINS_READ_DONE", {ToWide(std::to_string(count))}));
});

}  // namespace

std::string ToName(const std::string& text) {
    const int LENGTH_MAX = 32;
    std::string name;
    int length = 0;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f) {
            continue;
        }
        // The further bytes of a letter don't count.
        length += (byte & 0xc0) != 0x80;
        if (length > LENGTH_MAX) {
            break;
        }
        name += c;
    }
    return name;
}

std::shared_ptr<const Skin> GetSkin(const char* who) {
    std::lock_guard<std::mutex> lock(GetState().mutex);
    const auto choice = GetState().choices.find(who);
    if (choice != GetState().choices.end() && !choice->second.empty()) {
        for (const auto& skin : GetState().skins) {
            if (skin->folder == choice->second && skin->who == who) {
                return skin;
            }
        }
    }
    return nullptr;
}

std::map<std::string, std::string> GetSkinChoices() {
    std::lock_guard<std::mutex> lock(GetState().mutex);
    std::map<std::string, std::string> choices = GetState().choices;
    for (auto it = choices.begin(); it != choices.end();) {
        it = it->second.empty() ? choices.erase(it) : std::next(it);
    }
    return choices;
}

void TakeSkinChoices() {
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.list();
    for (int partner = 1; partner < PARTNER_COUNT; partner++) {
        const int chosen = portSkinOf(partner);
        std::string folder;
        for (const auto& number : state.numbers) {
            if (chosen >= 0 && number.second == chosen) {
                folder = number.first;
            }
        }
        state.choices[PARTNERS[partner]] = folder;
    }
}

void SetSkinChoices(const std::map<std::string, std::string>& choices) {
    std::vector<std::string> lines;
    for (const auto& choice : choices) {
        if (!choice.second.empty() && GetPartner(choice.first) == 0) {
            lines.push_back(choice.first + " = " + choice.second);
        }
    }
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        GetState().choices = choices;
    }
    features::WriteLines(CHOICES_FILE, lines);
}

const std::filesystem::path* FindSkinPicture(const Skin* skin, const Image& image) {
    if (skin == nullptr) {
        return nullptr;
    }
    const auto found = skin->pictures.find(ToSmall(std::string(image.file) + "/" + image.name));
    return found != skin->pictures.end() ? &found->second : nullptr;
}

}  // namespace wardrobe
}  // namespace pce

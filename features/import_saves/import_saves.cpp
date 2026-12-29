// Brings a save from elsewhere into one of the four files of the title screen: a file of the GameCube version (convert.cpp
// makes a save of this version of it) or a file of this game from a Switch or an emulator, which has the same form as the
// files here. The checksums of what comes in are looked at first, what is replaced is backed up, and the save it comes
// from is only read.
//
// Saves are looked for where the player points, in the folder "import" of the save folder, and in Paper Cut's own folder.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "../file_records/records.h"
#include "../paper_cut/comfort_saves.h"
#include "../save_backups/keep.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"
#include "../framework/kit.h"
#include "../framework/package.h"
#include "convert.h"
#include "encore/save_code.h"
#include "file_window.h"
#include "gamecube_save.h"
#include "pcc/file.h"
#include "pcc/json.h"
#include "pcc/saves.h"
#include "pce/files.h"
#include "save/data/pouch.h"
#include "shared/save_files.h"
#include "save/manager.h"

namespace pce {
namespace import_saves {
namespace {

namespace stdfs = std::filesystem;
using features::GetText;
using features::Page;
using features::ToWide;

typedef std::vector<u8> Bytes;
const uint64_t FILE_MAX = 16 << 20;  // a whole memory card
const int OWN_FILES = 4;

/** A save that was read, and the bytes it becomes here. Making them can take a moment, so it is done when it is chosen. */
struct Source {
    bool isGameCube = false;
    std::function<Bytes()> make;
    std::vector<std::string> settings;  // that go with it (features/file_settings)
};

std::string GetFolder(const char* name) { return (stdfs::u8path(files::GetSaveDirectory()) / name).u8string(); }
std::string GetOwnName(int index) { return "data00_" + std::to_string(index) + ".bin"; }
std::u16string GetFileName(int index) { return GetText("IMPORT_SAVES_FILE", {ToWide(std::to_string(index + 1))}); }

/** The contents of a save file of this version. The game's settings file has the same code, but no Mario in it. */
bool ReadSave(const Bytes& bytes, pcc::json::Json* save) {
    std::string error;
    // The game reads no more than its buffer holds.
    if (bytes.size() > save::data::Pouch::BUFFER_SIZE) {
        return false;
    }
    const std::string text = save::DecodeFile(bytes);
    return !text.empty() && pcc::json::Parse(text, save, &error) && save->Get("mario") != nullptr &&
           save->Get("sw_event_str") != nullptr && save->Get("map_name") != nullptr;
}

std::string CheckSave(const std::string&, const Bytes& bytes) {
    pcc::json::Json save;
    return ReadSave(bytes, &save) ? "" : "the save is damaged";
}

pcc::saves::Store& GetStore() {
    static pcc::saves::Store s_Store([] {
        pcc::saves::Store::Options options;
        options.folder = GetFolder("data");
        options.backups = GetFolder("backups_import");
        options.keep = 0;  // each is a file the player had: none is taken away
        options.maxBytes = FILE_MAX;
        options.check = CheckSave;
        return options;
    }());
    return s_Store;
}

void OpenText(const std::u16string& text) {
    Page page;
    page.text = [text] { return text; };
    page.rows = [] { return std::vector<Page::Row>(); };
    features::OpenPage(page);
}

/** "File 2: Chapter 3, level 12, 10:33". `event` is the name of the story's event: STG3_... */
std::u16string Describe(const std::u16string& name, const std::string& event, int level, double seconds) {
    const std::string chapter = event.size() > 3 ? event.substr(3, 1) : "0";
    char time[32];
    const int minutes = static_cast<int>(std::max(seconds, 0.0) / 60.0);
    snprintf(time, sizeof(time), "%d:%02d", minutes / 60, minutes % 60);
    return GetText("IMPORT_SAVES_INFO",
                   {name, chapter == "0" ? GetText("IMPORT_SAVES_PROLOGUE") : GetText("IMPORT_SAVES_CHAPTER", {ToWide(chapter)}),
                    ToWide(std::to_string(level)), ToWide(time)});
}

/** The same for a save of this version. */
std::u16string Describe(const std::u16string& name, const Bytes& bytes) {
    pcc::json::Json save;
    if (!ReadSave(bytes, &save)) {
        return GetText("IMPORT_SAVES_BAD", {name});
    }
    std::string event;  // kept as a list of characters
    if (const pcc::json::Json* letters = save.Get("sw_event_str")) {
        for (const pcc::json::Json& letter : letters->items) {
            if (letter.n < 1.0) {
                break;
            }
            event += static_cast<char>(letter.n);
        }
    }
    const pcc::json::Json* mario = save.Get("mario");
    const pcc::json::Json* level = mario != nullptr ? mario->Get("lv") : nullptr;
    const pcc::json::Json* time = save.Get("playTime");
    return Describe(name, event, level != nullptr ? static_cast<int>(level->n) : 0,
                    time != nullptr ? time->n / static_cast<double>(nn::os::GetSystemTickFrequency()) : 0.0);
}

std::u16string DescribeOwn(int index) {
    Bytes bytes;
    if (GetStore().Read(GetOwnName(index), &bytes) == pcc::saves::READ_MISSING) {
        return GetText("IMPORT_SAVES_EMPTY", {GetFileName(index)});
    }
    return Describe(GetFileName(index), bytes);
}

/** The save takes this place. Empty: it is there; else why not. */
std::u16string PutInPlace(const Source& source, int index) {
    // A folder "commit" is a finished save that could not be put in its place yet. It would come over the imported one.
    std::error_code error;
    if (!save::g_Manager->m_Storage->m_Tasks->isIdle() || stdfs::exists(stdfs::u8path(GetFolder("commit")), error)) {
        return GetText("IMPORT_SAVES_BUSY");
    }
    const Bytes bytes = source.make();
    std::string why = "the save can't be made";
    if (!bytes.empty()) {
        // What was there: among the file's older saves, to be put back from there, and its records kept for it.
        save_backups::KeepNow(index);
        file_records::Keep(index);
    }
    const bool isDone = !bytes.empty() && GetStore().Replace(GetOwnName(index), bytes, &why);
    if (isDone) {
        file_records::SetAside(index, "");
        if (!source.settings.empty()) {
            shared::WriteLines(shared::GetSaveFolder() / "file_settings" / (shared::GetSaveMark(index) + ".txt"), source.settings);
        }
        if (features::IsInGame() && index == save::g_Manager->m_Pouch->m_Slot) {
            shared::GoToTitle();  // (the file being played: its next save would write over what came in)
        }
    }
    fprintf(stderr, "[import] file %d: %s\n", index + 1, isDone ? "done" : why.c_str());
    return isDone ? u"" : GetText("IMPORT_SAVES_FAILED", {ToWide(why)});
}

void PutIn(const Source& source, int index) {
    const std::u16string why = PutInPlace(source, index);
    features::CloseAllPages();
    OpenText(why.empty() ? GetText("IMPORT_SAVES_DONE", {GetFileName(index)}) : why);
}

/** The files of one save, each into the place of its number. */
void PutInAll(const std::vector<std::pair<int, Source>>& sources) {
    std::u16string why;
    for (const auto& one : sources) {
        why = why.empty() ? PutInPlace(one.second, one.first) : why;
    }
    features::CloseAllPages();
    OpenText(why.empty() ? GetText("IMPORT_SAVES_ALL_DONE") : why);
}

void OpenTargets(const Source& source) {
    std::vector<Page::Row> rows;
    for (int i = 0; i < OWN_FILES; i++) {
        const std::u16string text = DescribeOwn(i);
        rows.push_back({text, [source, i, text] {
            Page ask;
            ask.text = [text] { return GetText("IMPORT_SAVES_ASK", {text}); };
            ask.rows = [source, i] {
                return std::vector<Page::Row>{{GetText("IMPORT_SAVES_YES"), [source, i] { PutIn(source, i); }}};
            };
            features::OpenPage(ask);
        }});
    }
    Page page;
    page.text = [source] { return GetText(source.isGameCube ? "IMPORT_SAVES_TARGET_GAMECUBE" : "IMPORT_SAVES_TARGET"); };
    page.rows = [rows] { return rows; };
    features::OpenPage(page);
}

Source MakeSource(const GameCubeFile& file) {
    Source source;
    source.isGameCube = true;
    source.settings = file.settings;
    source.make = [file] {
        const std::string text = ConvertFile(file);
        return text.empty() ? Bytes() : save::EncodeFile(text);
    };
    return source;
}

void ChooseGameCubeFile(const GameCubeFile& file) {
    if (file.state == GameCubeFile::DAMAGED) {
        OpenText(GetText("IMPORT_SAVES_DAMAGED"));
    } else if (file.state == GameCubeFile::RANDOMIZED) {
        OpenText(GetText("IMPORT_SAVES_RANDOMIZED"));
    } else if (!HasMap(file)) {
        OpenText(GetText("IMPORT_SAVES_NO_MAP"));
    } else {
        OpenTargets(MakeSource(file));
    }
}

/** The rows for the files of one memory card's save. */
void AddFiles(const GameCubeSave& save, const std::u16string& before, std::vector<Page::Row>* rows) {
    std::vector<std::pair<int, Source>> all;
    for (int i = 0; i < GAMECUBE_FILES; i++) {
        const GameCubeFile file = ReadGameCubeFile(save, i);
        const std::u16string name = before + GetFileName(i);
        if (file.state == GameCubeFile::EMPTY) {
            continue;
        }
        rows->push_back({DescribeFile(name, file), [file] { ChooseGameCubeFile(file); }});
        if (file.state == GameCubeFile::GOOD && HasMap(file) && i < OWN_FILES) {
            all.emplace_back(i, MakeSource(file));
        }
    }
    if (all.size() > 1) {
        rows->push_back({before + GetText("IMPORT_SAVES_ALL"), [all] {
            Page ask;
            ask.text = [] { return GetText("IMPORT_SAVES_ALL_ASK"); };
            ask.rows = [all] { return std::vector<Page::Row>{{GetText("IMPORT_SAVES_YES"), [all] { PutInAll(all); }}}; };
            features::OpenPage(ask);
        }});
    }
}

}  // namespace

void OpenFile(const std::string& path) {
    Bytes bytes;
    if (!pcc::ReadFile(path, &bytes, FILE_MAX)) {
        OpenText(GetText("IMPORT_SAVES_NONE"));
        return;
    }
    std::vector<Page::Row> rows;
    const std::vector<GameCubeSave> saves = FindGameCubeSaves(bytes);
    for (const GameCubeSave& save : saves) {
        // A whole memory card can hold the save of more than one release.
        const std::u16string release = GetText(std::string("IMPORT_SAVES_RELEASE_") + save.release);
        AddFiles(save, saves.size() > 1 ? release + u", " : std::u16string(), &rows);
    }
    if (saves.empty() && CheckSave("", bytes).empty()) {
        Source source;
        source.make = [bytes] { return bytes; };
        rows.push_back({Describe(GetText("IMPORT_SAVES_WHOLE"), bytes), [source] { OpenTargets(source); }});
    }
    if (rows.empty()) {
        OpenText(GetText("IMPORT_SAVES_NONE"));
        return;
    }
    Page page;
    page.text = [] { return GetText("IMPORT_SAVES_WHICH"); };
    page.rows = [rows] { return rows; };
    features::OpenPage(page);
}

std::string GetPaperCutFolder() {
    // A test run (its save folder is given to it) must never read or write the player's real saves.
    if (getenv("PCE_SAVE") != nullptr) {
        const char* const given = getenv("PCE_PAPER_CUT_SAVES");
        return given != nullptr ? given : "";
    }
#if defined(_WIN32)
    const wchar_t* data = _wgetenv(L"APPDATA");
    return data != nullptr ? (stdfs::path(data) / "ttyd").u8string() : "";
#elif defined(__APPLE__)
    const char* home = getenv("HOME");
    return home != nullptr ? std::string(home) + "/Library/Application Support/ttyd" : "";
#else
    if (const char* data = getenv("XDG_DATA_HOME")) {
        return std::string(data) + "/ttyd";
    }
    const char* home = getenv("HOME");
    return home != nullptr ? std::string(home) + "/.local/share/ttyd" : "";
#endif
}

std::u16string DescribeFile(const std::u16string& name, const GameCubeFile& file) {
    switch (file.state) {
        case GameCubeFile::EMPTY:
            return GetText("IMPORT_SAVES_EMPTY", {name});
        case GameCubeFile::DAMAGED:
            return GetText("IMPORT_SAVES_BAD", {name});
        case GameCubeFile::RANDOMIZED:
            return name;
        default:
            return Describe(name, FindEvent(file.story), file.level, file.seconds);
    }
}

void OpenStart() {
    std::vector<Page::Row> rows;
    if (CanChooseFile()) {
        rows.push_back({GetText("IMPORT_SAVES_CHOOSE"), [] {
            // The pages would stay on the screen behind the window.
            features::CloseAllPages();
            StartFileChoice(stdfs::path(GetText("IMPORT_SAVES_WINDOW")).u8string());
        }});
    }
    const struct {
        char release;
        const char* folder;
    } cards[] = {{'E', "USA"}, {'P', "EUR"}, {'J', "JAP"}};
    const std::string paperCut = GetPaperCutFolder();
    for (const auto& card : cards) {
        const std::string path = paperCut + "/" + card.folder + "/Card A/01-G8M" + card.release + "-mariost_save_file.gci";
        if (!paperCut.empty() && pcc::GetFileKind(path) == pcc::KIND_FILE) {
            const std::u16string release = GetText(std::string("IMPORT_SAVES_RELEASE_") + card.release);
            rows.push_back({GetText("IMPORT_SAVES_PAPER_CUT", {release}), [path] { OpenFile(path); }});
        }
    }
    const std::string folder = GetFolder("import");
    pcc::MakeFolder(folder);
    std::vector<stdfs::path> found;
    std::error_code error;
    for (stdfs::directory_iterator it(stdfs::u8path(folder), error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end());
    for (const stdfs::path& path : found) {
        rows.push_back({path.filename().u16string(), [path] { OpenFile(path.u8string()); }});
    }
    Page page;
    page.text = [] { return GetText("IMPORT_SAVES_WHERE"); };
    page.rows = [rows] { return rows; };
    features::OpenPage(page);
}

namespace {

void Update() {
    std::string path;
    if ((features::IsFieldFree() || shared::IsTitleUp()) && TakeFileChoice(&path) && !path.empty()) {
        shared::Run([path] { OpenFile(path); });
    }
}

features::EachFrame s_Update(Update);

}  // namespace
}  // namespace import_saves
}  // namespace pce

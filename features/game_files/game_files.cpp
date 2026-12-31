// Looks through a folder of the player's for copies of games, and says of each what it is and what can be done with it.
#include "dumps.h"

#include <algorithm>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"

namespace pce {
namespace game_files {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

const size_t FOUND_MAX = 60;
const size_t NAME_LENGTH = 24;  // what a row has room for beside the kind

// The labels of the kinds; LABEL_ABOUT says more. In the order of Kind.
const char* const LABELS[] = {"", "GAME_FILES_THIS_GAME", "GAME_FILES_OLD_VERSION", "GAME_FILES_OTHER_VERSION", "GAME_FILES_UPDATE",
                              "GAME_FILES_CONSOLE_PACKAGE", "GAME_FILES_PM64", "GAME_FILES_CARTRIDGE", "GAME_FILES_SPM", "GAME_FILES_SPM_PLAIN", "GAME_FILES_TTYD",
                              "GAME_FILES_DISC", "GAME_FILES_DAMAGED"};

struct Found {
    std::string name;
    Dump dump;
};

enum State { STATE_IDLE, STATE_CHOOSING, STATE_LOOKING, STATE_DONE };
std::atomic<int> s_State(STATE_IDLE);
// The looking thread's until it sets STATE_DONE.
std::vector<Found> s_Found;
stdfs::path s_Folder;

/** The folder itself, and what is right inside it. */
void Look() {
    const Dump whole = Identify(s_Folder);
    if (whole.kind != KIND_NONE) {
        s_Found.push_back({s_Folder.filename().u8string(), whole});
        return;
    }
    std::error_code error;
    for (stdfs::directory_iterator it(s_Folder, error); !error && it != stdfs::directory_iterator() && s_Found.size() < FOUND_MAX; it.increment(error)) {
        const Dump dump = Identify(it->path());
        if (dump.kind != KIND_NONE) {
            s_Found.push_back({it->path().filename().u8string(), dump});
        }
    }
    std::sort(s_Found.begin(), s_Found.end(), [](const Found& a, const Found& b) { return a.name < b.name; });
}

std::u16string ToRow(const std::string& name) {
    std::u16string text = features::ToWide(name);
    if (text.size() > NAME_LENGTH) {
        text = text.substr(0, NAME_LENGTH - 3) + u"...";
    }
    return text;
}

/** The kind's explanation. Paper Mario's says which release it is, by the last letter of its number. */
std::u16string GetAbout(const Dump& dump) {
    const char region = dump.id.empty() ? '\0' : dump.id.back();
    const char* release = region == 'E' ? "US" : region == 'J' ? "Japan" : "Europe";
    return GetText(std::string(LABELS[dump.kind]) + "_ABOUT", {features::ToWide(dump.kind == KIND_PM64 ? release : dump.id)});
}

void OpenFound() {
    if (s_Found.empty()) {
        shared::OpenMessage(GetText("GAME_FILES_NONE"));
        return;
    }
    const std::vector<Found> list = s_Found;
    const std::u16string folder = ToRow(s_Folder.filename().u8string());
    features::Page page;
    page.text = [folder] { return GetText("GAME_FILES_FOUND", {folder}); };
    page.rows = [list] {
        std::vector<features::Page::Row> rows;
        for (const Found& found : list) {
            rows.push_back({GetText("GAME_FILES_ROW", {ToRow(found.name), GetText(LABELS[found.dump.kind])}),
                            [found] { shared::OpenMessage(GetAbout(found.dump)); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

void Start() {
    if (!shared::CanChooseFolder()) {
        shared::OpenMessage(GetText("GAME_FILES_NO_WINDOW"));
    } else if (s_State == STATE_IDLE && shared::StartFolderChoice(shared::ToUtf8(GetText("GAME_FILES_WINDOW")))) {
        s_State = STATE_CHOOSING;
    }
}

void Update() {
    std::string folder;
    if (s_State == STATE_CHOOSING && shared::TakeFolderChoice(&folder)) {
        if (folder.empty()) {
            s_State = STATE_IDLE;
            return;
        }
        s_Folder = stdfs::u8path(folder);
        s_Found.clear();
        s_State = STATE_LOOKING;
        shared::ShowNotice(GetText("GAME_FILES_LOOKING"));
        // A drive that sleeps or is on the network may take long.
        std::thread([] {
            Look();
            s_State = STATE_DONE;
        }).detach();
    } else if (s_State == STATE_DONE && features::IsInGame() && !features::IsPageOpen()) {
        // Not over a page that the player is reading: the row chosen from that one would count for this.
        s_State = STATE_IDLE;
        OpenFound();
    }
}

features::EachFrame s_EachFrame(Update);
features::OnButton s_Check("game_files.check", Start);

}  // namespace
}  // namespace game_files
}  // namespace pce

// Co-op copies (Settings > Saves > Co-op copies): a guest's copies of the adventures he played in, "coop/HOST_ROOM.sav" in the
// save folder. The host's story is gone with the room otherwise. The launcher offers the newest one until it is settled ("NAME.sav.taken"
// lies beside it then). It can't write a save of the game: "coop/take.txt" says which copy goes into which file, and the title does it.
#include <imgui.h>
#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "online/file_fields.h"
#include "online/online.h"
#include "online/own_files.h"
#include "paper_cut/text_tags.h"
#include "port/achievements.h"
#include "port/online_social.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "port/together.h"
#include "settings_ui.h"
#include "shared/save_files.h"
#include "tool_kit/tools.h"
#include "ui/hud/win_root.h"

bool pce_IsGuestFile();  // online/world.cpp

namespace {

namespace stdfs = std::filesystem;
using pce::online::Bytes;

struct Copy {
    stdfs::path file;
    std::string host, room, when;
};

std::string s_Name;  // of the one being kept
std::string s_Pending;  // of the one that becomes a file now
std::mutex s_Mutex;
stdfs::path s_Asked;  // to go on with
std::string s_Said;
bool s_IsRead = false;
std::vector<Copy> s_Copies;  // the newest first

stdfs::path GetFolder() { return stdfs::u8path(pce::tools::GetUserPath("coop")); }

stdfs::path GetMark(const stdfs::path& copy) { return stdfs::path(copy).concat(".taken"); }
void Settle(const stdfs::path& copy) { std::ofstream(GetMark(copy), std::ios::binary) << "1\n"; }

Bytes ReadAll(const stdfs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

/** What the launcher says of a copy (online/world.cpp, PackFile). It has no game to ask, so the game looks closer. */
bool ReadCopyInfo(const stdfs::path& file, PortSaveInfo* info) {
    const Bytes bytes = ReadAll(file);
    pce::online::Reader reader(bytes);
    const std::string build = reader.text();
    reader.text();
    for (int i = 0; i < 3; i++) {
        reader.get<float>();
    }
    const Bytes packed = reader.block();
    pce::online::Reader inner(packed);
    pce::online::Fields fields;
    if (!reader.isGood || build.compare(0, 7, "encore-") != 0 || !pce::online::UnpackFields(&inner, &fields)) {
        return false;
    }
    const std::string event = fields["sw_event_str"], level = fields[std::string("mario") + pce::online::FIELD_SEPARATOR + "lv"];
    info->chapter = event.size() > 3 && event[3] >= '0' && event[3] <= '9' ? event[3] - '0' : 0;
    info->level = atoi(level.c_str());
    info->seconds = 0;
    info->valid = 1;
    return true;
}

stdfs::path s_Offered;       // the one that the launcher asks about
bool s_IsLater = false;      // "Not now": until the next start

stdfs::path GetRequest() { return GetFolder() / "take.txt"; }
/** The copy that the launcher promised to a file; false: none. */
bool ReadRequest(int* slot, stdfs::path* copy) {
    std::ifstream stream(GetRequest());
    std::string number, name;
    if (!std::getline(stream, number) || !std::getline(stream, name) || name.empty() || name.find_first_of("/\\:") != std::string::npos) {
        return false;
    }
    *slot = atoi(number.c_str());
    *copy = GetFolder() / stdfs::u8path(name);
    return number.size() == 1 && *slot >= 0 && *slot < 4;
}

/** Letters, digits and "-" only: a name is another player's word. */
std::string ToFileName(const std::string& text) {
    std::string name;
    for (const char c : text.substr(0, 32)) {
        const bool isPlain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        name += isPlain ? c : '-';
    }
    return name.empty() ? "-" : name;
}

void ReadCopies() {
    s_IsRead = true;
    s_Copies.clear();
    std::vector<std::pair<stdfs::file_time_type, Copy>> found;
    std::error_code error;
    for (stdfs::directory_iterator it(GetFolder(), error), end; !error && it != end; it.increment(error)) {
        const std::string name = it->path().stem().u8string();
        const size_t at = name.rfind('_');
        if (it->path().extension() != ".sav" || at == std::string::npos) {
            continue;
        }
        std::error_code ignored;
        const stdfs::file_time_type time = it->last_write_time(ignored);
        const auto age = std::chrono::duration_cast<std::chrono::seconds>(stdfs::file_time_type::clock::now() - time).count();
        const time_t when = ::time(nullptr) - static_cast<time_t>(age);
        char text[40] = "";
        if (const tm* const local = localtime(&when)) {
            strftime(text, sizeof(text), "%Y-%m-%d %H:%M", local);
        }
        found.push_back({time, {it->path(), name.substr(0, at), name.substr(at + 1), text}});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& one : found) {
        s_Copies.push_back(one.second);
    }
}

/** The player's own file as it was, put aside when a room began in which each plays their own game (features/online/own_share.cpp). */
bool IsOwnFile(const Copy& copy) { return copy.host == ToFileName(portTr("Each in their own game")); }

/** What a list calls the copy: whom it was played with, and in which room. */
std::string GetTitle(const Copy& copy) {
    const char* const room = portStreamerMode() ? "****" : copy.room.c_str();
    if (IsOwnFile(copy)) {
        return std::string(portTr("Each in their own game")) + ", " + room;
    }
    char text[200];
    snprintf(text, sizeof(text), portTr("With %s, room %s"), portStreamerMode() ? portTr("A player") : copy.host.c_str(), room);
    return text;
}

pce::features::EachFrame s_Frame([] {
    stdfs::path file;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (s_Asked.empty() || !pce::tools::IsFieldFree()) {
            return;  // as soon as Mario can walk
        }
        file.swap(s_Asked);
    }
    std::ifstream stream(file, std::ios::binary);
    const Bytes bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const bool isTaken = !pce::online::GetRoom().isInRoom() && pce::online::PlayFile(bytes);
    if (isTaken) {
        Settle(file);
    }
    pce::tools::Notify(pce::hud::GetText(isTaken ? "ONLINE_FILE_TAKEN" : "ONLINE_FILE_BROKEN"));
});

void Draw(int) {
    static std::string s_Sure;  // the button pressed once
    if (!s_IsRead || ImGui::IsWindowAppearing()) {
        ReadCopies();
    }
    if (s_Copies.empty()) {
        portui::hint("None yet: playing together online as a guest keeps a copy of the host's adventure here.");
        return;
    }
    bool isChanged = false;
    for (const Copy& copy : s_Copies) {
        const std::string id = copy.file.u8string();
        ImGui::PushID(id.c_str());
        ImGui::TextUnformatted(GetTitle(copy).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", copy.when.c_str());
        const bool isPlaySure = s_Sure == id + "+", isDeleteSure = s_Sure == id + "-";
        ImGui::BeginDisabled(!pce::tools::IsInGame() || pce::online::GetRoom().isInRoom());
        if (portui::button(portTrLabel(isPlaySure ? "Sure?##play" : "Go on with it##play"))) {
            s_Sure = isPlaySure ? "" : id + "+";
            s_Said = "It takes the place of the file you are playing as soon as you save.";
            if (isPlaySure) {
                std::lock_guard<std::mutex> lock(s_Mutex);
                s_Asked = copy.file;
                s_Said = "Close the menu: it begins as soon as Mario can walk.";
            }
        }
        ImGui::EndDisabled();
        const char* const label = isDeleteSure ? "Delete it for good##delete" : "Delete##delete";
        portui::sameLineOrButton(portTrLabel(label));
        if (portui::button(portTrLabel(label))) {
            s_Sure = isDeleteSure ? "" : id + "-";
            if (isDeleteSure) {
                std::error_code error;
                stdfs::remove(copy.file, error);
                std::error_code ignored;
                stdfs::remove(GetMark(copy.file), ignored);
                s_Said = error ? "It couldn't be deleted: is the folder open elsewhere?" : "Deleted.";
                isChanged = true;
            }
        }
        ImGui::PopID();
    }
    if (!s_Said.empty()) {
        portui::hint(s_Said.c_str());
    }
    s_IsRead = s_IsRead && !isChanged;
}

const bool s_IsAdded = [] {
    portSettingsAddSection("Saves", "Co-op copies", nullptr, 0, Draw,
                           "co-op copies online together host guest adventure copy keep delete");
    return true;
}();

}  // namespace

namespace pce {
namespace online {

/** On an empty file of the file select: a copy may take its place. The same answers as pce_RunOlderSaves (features/save_backups). */
int RunCopiesOnFileSelect(int slot) {
    static struct {
        int slot = -1;
        int asked = -1;  // the copy chosen once: the second time takes it
        bool isOpen = false, isDone = false;
        std::vector<Copy> list;
    } s_Offer;
    if (s_Offer.isOpen) {
        if (pce::game_ui::IsListOpen() || (s_Offer.isDone && pce::shared::IsSaving())) {
            return 1;
        }
        const bool isDone = s_Offer.isDone;
        s_Offer = {};
        return isDone ? 2 : 0;
    }
    if (s_Offer.slot != slot) {
        ReadCopies();
        s_Offer.slot = slot;
        s_Offer.list = s_Copies;
    }
    if (s_Offer.list.empty()) {
        return 0;
    }
    static pce::game_ui::Plate* const s_Hint = new pce::game_ui::Plate(pce::game_ui::PLATE_KEYS);  // (as long as the program runs)
    s_Hint->set(pce::paper_cut::ToGameText((std::string("{L} ") + portTr("Co-op copies")).c_str()), 0.0f, 60.0f);
    if ((pouch::g_PouchData->buttonTrigger & ui::hud::WIN_KEY_L) == 0) {
        return 0;
    }
    s_Offer.isOpen = true;
    pce::game_ui::ListPage page;
    page.title = [] { return pce::features::ToWide(portTr("Co-op copies")); };
    page.rows = [slot] {
        std::vector<pce::game_ui::ListRow> rows;
        for (size_t i = 0; i < s_Offer.list.size(); i++) {
            const Copy& copy = s_Offer.list[i];
            const bool isAsked = s_Offer.asked == static_cast<int>(i);
            rows.push_back({pce::features::ToWide(GetTitle(copy)), pce::features::ToWide(isAsked ? portTr("Sure?") : copy.when.c_str()),
                            pce::hud::GetText(IsOwnFile(copy) ? "ONLINE_COPY_OWN" : "ONLINE_COPY_ABOUT"), [slot, i] {
                                if (s_Offer.asked != static_cast<int>(i)) {
                                    s_Offer.asked = static_cast<int>(i);
                                    return;
                                }
                                std::ifstream stream(s_Offer.list[i].file, std::ios::binary);
                                const Bytes bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
                                s_Offer.isDone = SaveFileAs(bytes, slot);
                                pce::game_ui::CloseList();
                                if (s_Offer.isDone) {
                                    s_Pending = s_Offer.list[i].file.stem().u8string();
                                    portAchievementsCoopCopyKept(slot);  // (its record goes with it)
                                    s_Pending.clear();
                                    Settle(s_Offer.list[i].file);
                                    portAchievementCounterAdd("coop_copy", 1);
                                } else {
                                    pce::game_ui::Notice(pce::hud::GetText("ONLINE_FILE_BROKEN"));
                                }
                            }});
        }
        rows.push_back({pce::features::ToWide(portTr("Back")), u"", u"", pce::game_ui::CloseList});
        return rows;
    };
    pce::game_ui::OpenList(page);
    return 1;
}

std::string GetWorldCopyName() { return s_Name; }
std::string GetPendingCopyName() { return s_Pending; }

void BeginWorldCopy(const std::string& host, const std::string& room) { s_Name = ToFileName(host) + "_" + ToFileName(room); }

void KeepWorldCopy(const Bytes& file) {
    if (s_Name.empty() || file.empty()) {
        return;
    }
    std::error_code error;
    stdfs::create_directories(GetFolder(), error);
    // Written beside it first: what is there stays whole if the game ends now.
    const stdfs::path to = GetFolder() / stdfs::u8path(s_Name + ".sav"), part = GetFolder() / "part.tmp";
    {
        std::ofstream stream(part, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        if (!stream.flush()) {
            return;
        }
    }
    stdfs::rename(part, to, error);
    std::error_code ignored;
    stdfs::remove(GetMark(to), ignored);  // (the adventure went on: it is a new one)
    s_IsRead = false;
}

bool KeepOwnFile(const std::string& title, const std::string& room, const Bytes& file) {
    const int MOST = 1000;
    std::error_code error;
    stdfs::create_directories(GetFolder(), error);
    const std::string name = ToFileName(title) + "_" + ToFileName(room);
    // One from before stays: it may be the file as it was before anything came into it.
    stdfs::path to = GetFolder() / stdfs::u8path(name + ".sav");
    for (int i = 2; i < MOST && stdfs::exists(to, error); i++) {
        to = GetFolder() / stdfs::u8path(name + "-" + std::to_string(i) + ".sav");
    }
    const stdfs::path part = GetFolder() / "own.tmp";
    {
        std::ofstream stream(part, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        if (file.empty() || !stream.flush()) {
            return false;
        }
    }
    stdfs::rename(part, to, error);
    s_IsRead = false;
    if (error) {
        return false;
    }
    Settle(to);  // (nothing for the launcher to ask about: it is the player's own)
    std::ifstream stream(to, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>()) == file;
}

}  // namespace online
}  // namespace pce

/** The launcher's list of the files: what a copy that waits for its place will be. */
bool pce_GetWaitingCopy(int slot, PortSaveInfo* info) {
    int taken;
    stdfs::path copy;
    return ReadRequest(&taken, &copy) && taken == slot && ReadCopyInfo(copy, info);
}

/** The title, before anything reads the files and while none is written: the copy that the launcher promised. True: it is being saved. */
bool pce_TakeWaitingCopy() {
    int slot;
    stdfs::path copy;
    if (!ReadRequest(&slot, &copy)) {
        return false;
    }
    std::error_code error;
    stdfs::remove(GetRequest(), error);  // (first: a copy that ends the game is tried once)
    const bool isTaken = !error && pce::online::SaveFileAs(ReadAll(copy), slot);
    fprintf(stderr, "[co-op copies] into file %d: %s\n", slot + 1, isTaken ? "saved" : "it couldn't be read");
    if (!isTaken) {
        stdfs::remove(GetMark(copy), error);
    }
    return isTaken;
}

extern "C" {

int portCoopCopyPending(char* hostName, size_t cap, unsigned char*) {
    ReadCopies();
    for (const Copy& copy : s_Copies) {
        std::error_code error;
        PortSaveInfo info = {};
        if (!stdfs::exists(GetMark(copy.file), error) && ReadCopyInfo(copy.file, &info)) {
            s_Offered = copy.file;
            snprintf(hostName, cap, "%s", portStreamerMode() ? portTr("A player") : copy.host.c_str());
            return 1;
        }
    }
    return 0;
}

void portCoopCopyDone(void) {
    if (!s_Offered.empty()) {
        Settle(s_Offered);
    }
    s_Offered.clear();
    s_Pending.clear();
}
void portCoopCopyKept(void) { portCoopCopyDone(); }
void portCoopCopyLater(void) { s_IsLater = true; }
int portCoopCopyLaterAsked(void) { return s_IsLater ? 1 : 0; }

/** (the picture of a memory card is the GameCube game's: the copy offered last is meant) */
int portSaveFilesPutImage(const unsigned char*, int slot, char* why, int cap) {
    const stdfs::path request = GetRequest(), part = GetFolder() / "take.tmp";
    std::error_code error;
    {
        std::ofstream stream(part, std::ios::binary | std::ios::trunc);
        stream << slot << "\n" << s_Offered.filename().u8string() << "\n";
        stream.flush();
        if (!stream) {
            error = std::make_error_code(std::errc::io_error);
        }
    }
    if (!error) {
        stdfs::rename(part, request, error);
    }
    if (error || s_Offered.empty()) {
        snprintf(why, static_cast<size_t>(cap), "The save file can't be written from here.");
        return 0;
    }
    s_Pending = s_Offered.stem().u8string();  // (its record goes with it, next)
    return 1;
}

}  // extern "C"

// A guest's game holds the host's world, or did just now: nothing of it is a file of the player's own.
extern "C" int portStateSyncCopyHeld(void) { return pce_IsGuestFile() ? 1 : 0; }

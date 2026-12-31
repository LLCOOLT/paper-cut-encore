// Paper Cut's "Game text packs" (port/message_dump.h), the start of a translation or of a mod with other texts: the game's
// texts in the player's language as text files that the mods can read (features/mods/texts.cpp). They are read from the
// player's own copy of the game and stay in the player's folder.
#include "text_packs.h"

#include <string.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../mods/mods.h"
#include "../shared/shared.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message_file.h"
#include "nn/fs/fs_Directory.h"
#include "nn/settings/settings_Language.h"
#include "port/message_dump.h"
#include "script/game.h"

namespace pce {
namespace text_packs {

std::string GetMessageFolder() {
    const nn::settings::Language language = sys::g_Language;
    const struct {
        nn::settings::Language language;
        const char* folder;
    } FOLDERS[] = {
        {nn::settings::Language_Japanese, "JPja"},
        {nn::settings::Language_AmericanEnglish, "US_English_Final"},
        {nn::settings::Language_French, "EU_French"},
        {nn::settings::Language_German, "EU_German"},
        {nn::settings::Language_Italian, "EU_Italian"},
        {nn::settings::Language_Spanish, "EU_Spanish"},
        {nn::settings::Language_Chinese, "CNzh"},
        {nn::settings::Language_Korean, "KRko"},
        {nn::settings::Language_Dutch, "EU_Dutch"},
        {nn::settings::Language_Taiwanese, "TWzh"},
        {nn::settings::Language_CanadianFrench, "US_French"},
        {nn::settings::Language_LatinAmericanSpanish, "US_Spanish"},
        {nn::settings::Language_SimplifiedChinese, "CNzh"},
        {nn::settings::Language_TraditionalChinese, "TWzh"},
    };
    for (const auto& entry : FOLDERS) {
        if (entry.language == language) {
            return std::string("contents:/msg/") + entry.folder;
        }
    }
    return "contents:/msg/EU_English";
}

namespace {

namespace stdfs = std::filesystem;

const char PACK[] = "game-text-pack";

/** The names of the message files, without what is behind the '.'. */
std::vector<std::string> ListMessageFiles(const std::string& folder) {
    std::vector<std::string> names;
    nn::fs::DirectoryHandle directory;
    if (nn::fs::OpenDirectory(&directory, folder.c_str(), nn::fs::OpenDirectoryMode_File).IsFailure()) {
        return names;
    }
    std::vector<nn::fs::DirectoryEntry> entries(64);
    int64_t count = 0;
    while (nn::fs::ReadDirectory(&count, entries.data(), directory, static_cast<int64_t>(entries.size())).IsSuccess() && count > 0) {
        for (int64_t i = 0; i < count; i++) {
            const char* end = strstr(entries[i].name, ".msbt");
            if (end != nullptr) {
                names.push_back(std::string(entries[i].name, end - entries[i].name));
            }
        }
    }
    nn::fs::CloseDirectory(directory);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

/** Every "LABEL = text" of a message file, in the order of the texts. */
std::vector<std::string> MakeLines(const LMS_MessageBinary* binary) {
    std::vector<std::pair<u32, std::string>> found;
    if (binary->lbl1 == -1 || binary->common.encoding != LMS_ENCODING_UTF16) {
        return {};
    }
    // The labels are in a table by their hash: the number of places, then for each how many labels and where. A label is
    // its length, its letters and the number of its text.
    const u8* bytes = static_cast<const u8*>(binary->common.blocks[binary->lbl1].data);
    const u32* table = reinterpret_cast<const u32*>(bytes);
    for (u32 place = 0; place < table[0]; place++) {
        const u8* at = bytes + table[2 + 2 * place];
        for (u32 i = 0; i < table[1 + 2 * place]; i++) {
            const u8 length = at[0];
            u32 index;
            memcpy(&index, at + 1 + length, sizeof(index));
            found.emplace_back(index, std::string(reinterpret_cast<const char*>(at + 1), length));
            at += 1 + length + sizeof(index);
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> lines;
    for (const auto& entry : found) {
        const s32 size = LMS_GetTextSize(binary, static_cast<s32>(entry.first));
        if (size > 0) {
            const u16* text = static_cast<const u16*>(LMS_GetTextByLabel(binary, entry.second.c_str()));
            lines.push_back(entry.second + " = " + mods::WriteText(text, size / sizeof(u16)));
        }
    }
    return lines;
}

/** The pack is off until the player turns it on. */
void TurnOff() {
    std::vector<mods::Entry> list = mods::GetNextList();
    for (mods::Entry& entry : list) {
        entry.isOn = entry.isOn && entry.name != PACK;
    }
    mods::SetNextList(list);
}

features::EachFrame s_EachFrame(portMessageDumpFrame);

}  // namespace
}  // namespace text_packs
}  // namespace pce

extern "C" {

// Paper Cut's pages are drawn and worked on the game's own thread here.
__attribute__((weak)) int portThreadIsMain(void) { return 1; }

const char* portMessageDumpFolder(void) { return pce::text_packs::PACK; }

int portMessageDumpThere(void) {
    std::error_code error;
    return std::filesystem::exists(pce::mods::GetModsFolder() / pce::text_packs::PACK / "texts", error);
}

void portMessageDumpWrite(PortMessageDump* out) {
    using namespace pce;
    using namespace pce::text_packs;
    *out = {};
    const std::string from = GetMessageFolder();
    const std::string language = nn::settings::LanguageCode::Make(sys::g_Language).string;
    const stdfs::path folder = mods::GetModsFolder() / PACK / "texts" / language;
    std::error_code error;
    stdfs::create_directories(folder, error);
    for (const std::string& name : ListMessageFiles(from)) {
        msg::MessageFile* file = fs::g_Manager->openNow<msg::MessageFile>((from + "/" + name + ".msbt").c_str(), &fs::g_Memory);
        if (file == nullptr) {
            continue;
        }
        const std::vector<std::string> lines = file->m_Binary != nullptr ? MakeLines(file->m_Binary) : std::vector<std::string>();
        if (!lines.empty()) {
            const bool isWritten = shared::WriteLines(folder / (name + ".txt"), lines);
            out->files += isWritten ? 1 : 0;
            out->failed += isWritten ? 0 : 1;
            out->messages += isWritten ? static_cast<int>(lines.size()) : 0;
        }
        file->m_Manager->release(file);
    }
    // What makes a translation of it, for who wants to: nothing counts while the lines are notes.
    if (const stdfs::path about = mods::GetModsFolder() / PACK / "translation.txt"; !stdfs::exists(about, error)) {
        shared::WriteLines(about, {"# For a translation into a language of its own: take the # away, fill in, and it stands in the list \"Text language\".",
                                   "# name = Português (Brasil)", "# code = pt-br", "# over = " + language, "# credits = "});
    }
    TurnOff();
}

}  // extern "C"

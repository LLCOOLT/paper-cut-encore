#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../sdk_files/check.h"
#include "graphics_problem.h"
#include "known_games.h"
#include "launch.h"
#include "whole_copy.h"

namespace stdfs = std::filesystem;
using namespace pce;
using namespace pce::host;

extern "C" const char* portTr(const char* english) { return english; }
void pce_LinuxStartSay(const std::string&) {}

static std::string s_Root, s_Data;

static std::string At(const char* place) { return (stdfs::u8path(s_Root) / stdfs::u8path(place)).u8string(); }

static bool IsSame(const std::string& a, const std::string& b) {
    std::error_code error;
    return a.empty() || b.empty() ? a == b : stdfs::equivalent(stdfs::u8path(a), stdfs::u8path(b), error);
}

/** Whether `chosen` is taken as `game` with `update`. */
static bool Finds(const char* chosen, const char* game, const char* update = "") {
    files::RomSource found;
    std::string reason;
    if (!FindGame(At(chosen), s_Data, &found, &reason)) {
        printf("  %s: %s\n", chosen, reason.c_str());
        return false;
    }
    return IsSame(found.game, At(game)) && IsSame(found.update, *update != '\0' ? At(update) : "");
}

static bool Refuses(const char* chosen, const char* words) {
    files::RomSource found;
    std::string reason;
    const bool isFound = FindGame(At(chosen), s_Data, &found, &reason);
    if (!isFound && reason.find(words) == std::string::npos) {
        printf("  %s: %s\n", chosen, reason.c_str());
    }
    return !isFound && reason.find(words) != std::string::npos;
}

static std::string ReadText(const char* name) {
    std::ifstream file(stdfs::u8path(s_Data) / name);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void TestFind() {
    CHECK(Finds("old", "old/romfs") && Finds("old/romfs", "old/romfs") && Finds("new", "new"));
    CHECK(Finds("both", "both/The Game é 紙/romfs", "both/The Update/romfs"));
    CHECK(Finds("images/old/romfs.bin", "images/old/romfs.bin") && Finds("images/old", "images/old/romfs.bin"));
    CHECK(Finds("images/new/Romfs of the game", "images/new/Romfs of the game") && Finds("images/new", "images/new/Romfs of the game"));
    CHECK(Finds("images", "images/new/Romfs of the game") || Finds("images", "images/old/romfs.bin", "images/update.bin"));
    CHECK(Finds("nup/both.nup", "nup/both.nup") && Finds("nup/apart", "nup/apart/a.nup", "nup/apart/b.NUP"));
    CHECK(Refuses("nup/other.nup", "isn't the game") && Refuses("nup/apart/b.NUP", "only the update"));
    CHECK(Refuses("update alone", "only the update") && Refuses("images/update.bin", "only the update"));
    CHECK(Refuses("half", "missing") && Refuses("old half", "missing") && Refuses("other", "isn't supported"));
    CHECK(Refuses("empty", "isn't in that folder") && Refuses("gone", "isn't there any more"));
    CHECK(Refuses("cut/romfs.bin", "damaged"));
    CHECK(Refuses("packages/game.NSP", "is a game package") && Refuses("packages", "is a game package") && Refuses("packages without a name/file", "is a game package"));
    CHECK(Refuses("text/notes.txt", "isn't the game") && Refuses("text", "isn't in that folder"));
    files::RomSource found;
    std::string reason, update;
    CHECK(!FindGame("content://com.android/document/1", s_Data, &found, &reason) && reason.find("Android") == 0);
    CHECK(FindUpdate(At("update alone"), &update) && IsSame(update, At("update alone/romfs")));
    CHECK(FindUpdate(At("images/update.bin"), &update) && IsSame(update, At("images/update.bin")));
    CHECK(!FindUpdate(At("new"), &update) && !FindUpdate(At("gone"), &update) && !FindUpdate(At("text/notes.txt"), &update) && !FindUpdate(At("empty"), &update));
    CHECK(IsSame(FindUpdateBeside(At("both/The Game é 紙/romfs")), At("both/The Update/romfs")));
    CHECK(FindUpdateBeside(At("images/new/Romfs of the game")).empty());
}

static void TestKnown() {
    const std::string game = At("old/romfs"), image = At("images/old/romfs.bin"), update = At("update alone/romfs");
    CHECK(GetLastGame(s_Data).empty() && GetUpdateOf(s_Data, game).empty() && GetUpdateOf(s_Data, "").empty());
    SetUpdateOf(s_Data, game, "");
    CHECK(!stdfs::exists(stdfs::u8path(s_Data) / "updates.txt"));
    // As 0.1.0 reads and writes it: a folder in the first line.
    SetLastGame(s_Data, game);
    CHECK(ReadText("games.txt") == game + "\n" && GetLastGame(s_Data) == game);
    std::ofstream(stdfs::u8path(s_Data) / "games.txt", std::ios::binary) << "C:/one\r\nC:/two\r\n";
    CHECK(GetLastGame(s_Data) == "C:/one");
    // An image is nothing for it: the first line is empty, which it takes as no choice.
    SetLastGame(s_Data, image);
    CHECK(ReadText("games.txt") == "\n" + image + "\n" && GetLastGame(s_Data) == image);

    SetUpdateOf(s_Data, "", update);
    CHECK(GetUpdateOf(s_Data, "") == update && GetUpdateOf(s_Data, game).empty() && Finds("old", "old/romfs"));
    SetUpdateOf(s_Data, game, update);
    SetUpdateOf(s_Data, "", "");
    CHECK(GetUpdateOf(s_Data, "").empty() && GetUpdateOf(s_Data, game) == update);
    CHECK(Finds("old", "old/romfs", "update alone/romfs") && Finds("images/old", "images/old/romfs.bin"));
    SetUpdateOf(s_Data, image, At("images/update.bin"));
    CHECK(Finds("images/old", "images/old/romfs.bin", "images/update.bin") && Finds("old", "old/romfs", "update alone/romfs"));
    SetUpdateOf(s_Data, game, At("gone"));  // moved since: the game goes on without
    CHECK(Finds("old", "old/romfs"));
    SetUpdateOf(s_Data, game, At("text"));  // or something else by now
    CHECK(Finds("old", "old/romfs"));
    SetUpdateOf(s_Data, game, "");
    CHECK(GetUpdateOf(s_Data, game).empty() && !GetUpdateOf(s_Data, image).empty());
}

static void TestCut() {
    const std::atomic<bool> isCancelled{false};
    const auto find = [&](const char* game, const char* update) {
        const auto opened = files::RomFiles::Open({At(game), *update != '\0' ? At(update) : ""});
        return opened != nullptr ? FindCutFile(*opened, [](double) {}, isCancelled) : "nothing";
    };
    CHECK(find("damaged", "") == "ui/a.msbt");
    CHECK(find("damaged", "healing").empty());
    CHECK(find("images/old/romfs.bin", "images/update.bin").empty());
}

static void TestCards() {
    const auto judge = [](uint32_t vendor, uint32_t device) {
        gfx::Card card;
        card.vendor = vendor;
        card.device = device;
        return JudgeCard(card);
    };
    CHECK(judge(0x10de, 0x1180) == GRAPHICS_TOO_OLD);     // GeForce GTX 680
    CHECK(judge(0x10de, 0x0dc4) == GRAPHICS_TOO_OLD);     // GTS 450
    CHECK(judge(0x10de, 0x1380) == GRAPHICS_OLD_DRIVER);  // GTX 750 Ti
    CHECK(judge(0x10de, 0x1c03) == GRAPHICS_OLD_DRIVER);  // GTX 1060
    CHECK(judge(0x10de, 0x2684) == GRAPHICS_OLD_DRIVER);  // RTX 4090
    CHECK(judge(0x8086, 0x0166) == GRAPHICS_TOO_OLD);     // HD 4000
    CHECK(judge(0x8086, 0x0412) == GRAPHICS_TOO_OLD);     // HD 4600
    CHECK(judge(0x8086, 0x1616) == GRAPHICS_TOO_OLD);     // HD 5500
    CHECK(judge(0x8086, 0x1912) == GRAPHICS_OLD_DRIVER);  // HD 530
    CHECK(judge(0x8086, 0x9a49) == GRAPHICS_OLD_DRIVER);  // Iris Xe
    CHECK(judge(0x8086, 0x56a0) == GRAPHICS_OLD_DRIVER);  // Arc A770
    CHECK(judge(0x8086, 0x2a42) == GRAPHICS_UNKNOWN);     // GMA 4500
    CHECK(judge(0x1002, 0x6779) == GRAPHICS_TOO_OLD);     // HD 6450
    CHECK(judge(0x1002, 0x6798) == GRAPHICS_UNKNOWN);     // HD 7970
    CHECK(judge(0x1002, 0x7300) == GRAPHICS_UNKNOWN);     // R9 Fury
    CHECK(judge(0x1002, 0x67df) == GRAPHICS_OLD_DRIVER);  // RX 580
    CHECK(judge(0x1002, 0x73bf) == GRAPHICS_OLD_DRIVER);  // RX 6800
    CHECK(judge(0x5143, 0x6030001) == GRAPHICS_UNKNOWN);  // Adreno
    gfx::Card card;
    card.name = "NVIDIA GeForce GTX 680 %s";
    card.vendor = 0x10de;
    card.device = 0x1180;
    card.version = 1u << 22 | 2u << 12 | 175;
    const std::string text = DescribeProblem(card);
    CHECK(text.find("Found: NVIDIA GeForce GTX 680 %s, with Vulkan 1.2.") != std::string::npos && text.find("too old: no driver") != std::string::npos);
    printf("---\n%s\n---\n", text.c_str());
    card.version = 0;
    card.device = 0x1c03;
    CHECK(DescribeProblem(card).find("without Vulkan") != std::string::npos && DescribeProblem(card).find("new enough") != std::string::npos);
    card.missing = "synchronization2";
    CHECK(DescribeProblem(card).find("lacks: synchronization2.") != std::string::npos);
    card.missing.clear();
    card.refused = "vkCreateDevice -3";
    CHECK(DescribeProblem(card).find("this time (vkCreateDevice -3)") != std::string::npos && DescribeProblem(card).find("1.3") == std::string::npos);
    CHECK(DescribeProblem({}).find("No graphics card with Vulkan") != std::string::npos);
    const gfx::Card own = GetSystemCard();
    printf("this computer's: %s %04x:%04x\n", own.name.c_str(), own.vendor, own.device);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("give the folder that make_games.py filled (run.sh does)\n");
        return 1;
    }
    s_Root = stdfs::absolute(stdfs::u8path(argv[1])).u8string();
    s_Data = At("data");
    stdfs::create_directories(stdfs::u8path(s_Data));
    TestFind();
    TestKnown();
    TestCut();
    TestCards();
    return Report("find_game");
}

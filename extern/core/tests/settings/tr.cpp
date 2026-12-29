#include "pcc/tr.h"

#include <filesystem>
#include <fstream>

#include "check.h"

using namespace pcc::tr;
namespace fs = std::filesystem;

namespace {

void WriteText(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

}  // namespace

int main() {
    Table table;
    CHECK(table.Size() == 0);
    CHECK(std::string(table.Get(nullptr)).empty());
    CHECK(std::string(table.Get("Missing")) == "Missing");
    CHECK(table.GetString("Missing") == "Missing");

    // Alternating-line parsing with BOM, comments, blank lines, CRLF, escapes, and odd trailing line.
    const std::string sample =
        "\xEF\xBB\xBF# header comment\r\n"
        "Play\r\n"
        "Spielen\r\n"
        "\r\n"
        "# comment between pairs\n"
        "Line\\nTwo\\t\\\\End\n"
        "Zeile\\nZwei\\t\\\\Ende\n"
        "OrphanKey\n";
    CHECK(table.LoadPairText(sample) == 2);
    CHECK(table.Size() == 2);
    CHECK(std::string(table.Get("Play")) == "Spielen");
    CHECK(table.GetString("Line\nTwo\t\\End") == "Zeile\nZwei\t\\Ende");
    CHECK(std::string(table.Get("OrphanKey")) == "OrphanKey");

    // Missing file and missing directory return 0.
    CHECK(table.LoadPairFile("tr_missing_file_xyz.txt") == 0);
    CHECK(table.LoadDirectory("tr_missing_dir_xyz") == 0);

    // Directory loading ignores non-.txt files and loads .txt files in sorted order.
    const fs::path dir = "tr_test_tmp";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    WriteText(dir / "01_first.txt", "Greeting\nFirst\nOnlyFirst\nOne\n");
    WriteText(dir / "02_second.txt", "Greeting\nSecond\nOnlySecond\nTwo\n");
    WriteText(dir / "ignored.md", "Ignored\nNope\n");

    table.Clear();
    CHECK(table.Size() == 0);
    CHECK(table.LoadDirectory(dir.generic_u8string()) == 4);
    CHECK(table.Size() == 3);
    CHECK(table.GetString("Greeting") == "Second");  // 02_second.txt sorted after 01_first.txt
    CHECK(table.GetString("OnlyFirst") == "One");
    CHECK(table.GetString("OnlySecond") == "Two");
    CHECK(table.GetString("Ignored") == "Ignored");

    fs::remove_all(dir, ec);
    return Finish();
}

#include "pcc/path.h"

#include "check.h"

using namespace pcc;

int main() {
    for (const char* good : {"a.bin", "files/text/US/global.txt", "a b/c.d.e", "...a/b", ".hidden", "console/x", "com/x", "com10",
                             "nullify.txt", "\xE3\x81\x82/\xC3\xA9.txt", "lpt", "icon.bin"}) {
        if (!IsPathInside(good) || !IsPathPlain(good)) {
            fprintf(stderr, "refused: %s\n", good);
            CHECK(false);
        }
    }
    for (const char* out : {"", "/etc/x", "\\x", "\\\\host\\share", "..", "../x", "..\\x", "a/../../x", "a\\..\\..\\x", "a/..",
                            "C:x", "C:/x", "c:\\x", "a/C:/x", "a.txt:s", ".. /x", "a/.. ./x", "a/...", "NUL", "nul.txt", "a/Con",
                            "aux .b", "COM1.txt", "lpt9", "com\xC2\xB9", "CONIN$", "a\nb", "a/\x01"}) {
        if (IsPathInside(out) || IsPathPlain(out)) {
            fprintf(stderr, "let through: %s\n", out);
            CHECK(false);
        }
    }
    for (const char* odd : {"a\\b", "a//b", "a/", "./a", "a/.", "a./b", "a /b", "a?", "a*", "a|b", "<a>", "a\""}) {
        if (IsPathPlain(odd)) {
            fprintf(stderr, "written as it is: %s\n", odd);
            CHECK(false);
        }
    }
    CHECK(IsPathInside("./a") && IsPathInside("a\\b"));       // (read from a pack's folder: a Windows author's)
    CHECK(!IsPathInside(std::string("a\0/../b", 7)));         // a zero would hide the rest from the system

    CHECK(JoinPath("a", "b") == "a/b");
    CHECK(JoinPath("a/", "/b") == "a/b");
    CHECK(JoinPath("a\\\\", "\\b") == "a/b");
    CHECK(JoinPath("", "/b") == "b");
    CHECK(JoinPath("/", "b") == "/b");
    CHECK(JoinPath("C:/", "b") == "C:/b");
    return Finish();
}

#pragma once
// What the tests of the saves share: a whole folder as a map, and a disk that fails from its Nth change on.

#include <map>
#include <string>

#include "../../src/saves/disk.h"
#include "check.h"

using namespace pcc::saves;

using Tree = std::map<std::string, std::string>;  // the files' contents by their paths

inline std::string ReadAll(const std::string& path) {
    std::string text;
    return ReadText(path, &text) ? text : "(none)";
}

inline void Put(const std::string& path, const std::string& text) {
    CHECK(MakeFolders(GetFolder(path)) && WriteWhole(path, text, nullptr));
}

inline Tree ReadTree(const std::string& folder) {
    std::vector<std::string> files;
    Tree tree;
    CHECK(ListFiles(folder, ListOptions(), &files, nullptr));
    for (const std::string& file : files) {
        tree[file] = ReadAll(folder + "/" + file);
    }
    return tree;
}

inline void PutTree(const std::string& folder, const Tree& tree) {
    for (const auto& file : tree) {
        Put(folder + "/" + file.first, file.second);
    }
}

enum Ending {
    ENDING_PROCESS,  // from the Nth change on, none is made: the program was ended there
    ENDING_DISK,     // from the Nth change on, nothing can be written, but files can be renamed and removed: it is full
};
const Ending ENDINGS[] = {ENDING_PROCESS, ENDING_DISK};

/** Makes the disk fail from its `n`th change on (0 is the first) while it exists. */
class FailingDisk {
public:
    FailingDisk(Ending ending, int n) {
        SetFault([this, ending, n](Action action, const std::string&) {
            const bool isAllowed = count_++ < n || (ending == ENDING_DISK && (action == ACTION_RENAME || action == ACTION_REMOVE));
            hasFailed = hasFailed || !isAllowed;
            return isAllowed;
        });
    }
    ~FailingDisk() { SetFault(nullptr); }

    bool hasFailed = false;

private:
    int count_ = 0;
};

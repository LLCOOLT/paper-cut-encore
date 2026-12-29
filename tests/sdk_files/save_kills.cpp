// Saves over and over ("write FOLDER"), or reads what is there ("read FOLDER"): save_kills.py ends the first at any moment and
// looks with the second whether a whole save is there.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "nn/fs/fs_File.h"
#include "nn/fs/fs_Mount.h"
#include "nn/fs/fs_SaveData.h"
#include "pce/files.h"

namespace fs = nn::fs;

static const size_t SIZE = 900000;  // about the size of the game's file

static std::string Make(int number, int file) {
    std::string data(SIZE, static_cast<char>('a' + (number + file) % 26));
    snprintf(&data[0], 32, "%d", number);
    return data;
}

static bool Write(const char* path, const std::string& data) {
    fs::DeleteFile(path);
    fs::FileHandle file;
    if (fs::CreateFile(path, static_cast<int64_t>(data.size())).IsFailure() || fs::OpenFile(&file, path, fs::OpenMode_Write).IsFailure()) {
        return false;
    }
    const bool isGood = fs::WriteFile(file, 0, data.data(), data.size(), fs::WriteOption::MakeValue(1)).IsSuccess();
    fs::CloseFile(file);
    return isGood;
}

static std::string Read(const char* path) {
    fs::FileHandle file;
    if (fs::OpenFile(&file, path, fs::OpenMode_Read).IsFailure()) {
        return "";
    }
    std::string data(SIZE, '\0');
    const bool isGood = fs::ReadFile(file, 0, &data[0], data.size()).IsSuccess();
    fs::CloseFile(file);
    return isGood ? data : "";
}

int main(int argc, char** argv) {
    if (argc < 3) {
        return 2;
    }
    pce::files::SetSaveDirectory(argv[2]);
    const nn::account::Uid user = {};
    if (fs::MountSaveData("save", user).IsFailure()) {
        printf("NO MOUNT\n");
        return 1;
    }
    const std::string first = Read("save:/one"), second = Read("save:/two");
    const int number = atoi(first.c_str());
    if (strcmp(argv[1], "read") == 0) {
        // Both files are of the same save, and whole.
        printf("%d\n", first == Make(number, 0) && second == Make(number, 1) ? number : -1);
        return 0;
    }
    for (int next = number + 1;; next++) {
        if (!Write("save:/one", Make(next, 0)) || !Write("save:/two", Make(next, 1)) || fs::Commit("save").IsFailure()) {
            printf("FAILED\n");
            return 1;
        }
        printf("%d\n", next);
        fflush(stdout);
    }
}

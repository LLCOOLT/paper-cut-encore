#include "shortcuts.h"

#include <string.h>

namespace pce {
namespace steam {
namespace {

enum Kind : uint8_t { KIND_MAP = 0, KIND_TEXT = 1, KIND_NUMBER = 2, KIND_LONG = 7, KIND_END = 8 };
const int DEPTH_MAX = 32;

struct Node {
    uint8_t kind = KIND_MAP;
    std::string name, text;
    uint64_t number = 0;
    std::vector<Node> children;
};

struct Reader {
    const std::vector<uint8_t>& bytes;
    size_t at;

    bool readText(std::string* text) {
        for (; at < bytes.size(); at++) {
            if (bytes[at] == 0) {
                at++;
                return true;
            }
            text->push_back(static_cast<char>(bytes[at]));
        }
        return false;
    }
    bool readNumber(int size, uint64_t* number) {
        if (bytes.size() - at < static_cast<size_t>(size)) {
            return false;
        }
        for (int i = 0; i < size; i++) {
            *number |= static_cast<uint64_t>(bytes[at++]) << (8 * i);
        }
        return true;
    }
    bool readMap(Node* map, int depth) {
        while (depth <= DEPTH_MAX && at < bytes.size()) {
            Node node;
            node.kind = bytes[at++];
            if (node.kind == KIND_END) {
                return true;
            }
            bool isGood = readText(&node.name);
            switch (node.kind) {
            case KIND_MAP: isGood = isGood && readMap(&node, depth + 1); break;
            case KIND_TEXT: isGood = isGood && readText(&node.text); break;
            case KIND_NUMBER: isGood = isGood && readNumber(4, &node.number); break;
            case KIND_LONG: isGood = isGood && readNumber(8, &node.number); break;
            default: isGood = false;
            }
            if (!isGood) {
                return false;
            }
            map->children.push_back(node);
        }
        return false;
    }
};

void Write(const Node& node, std::vector<uint8_t>* bytes) {
    const auto writeText = [bytes](const std::string& text) {
        bytes->insert(bytes->end(), text.begin(), text.end());
        bytes->push_back(0);
    };
    bytes->push_back(node.kind);
    writeText(node.name);
    if (node.kind == KIND_MAP) {
        for (const Node& child : node.children) {
            Write(child, bytes);
        }
        bytes->push_back(KIND_END);
    } else if (node.kind == KIND_TEXT) {
        writeText(node.text);
    } else {
        for (int i = 0; i < (node.kind == KIND_LONG ? 8 : 4); i++) {
            bytes->push_back(static_cast<uint8_t>(node.number >> (8 * i)));
        }
    }
}

/** Steam writes the names now with one case, now with the other. */
bool IsSameName(const std::string& a, const std::string& b) {
    const auto toSmall = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    bool isSame = a.size() == b.size();
    for (size_t i = 0; isSame && i < a.size(); i++) {
        isSame = toSmall(a[i]) == toSmall(b[i]);
    }
    return isSame;
}

Node* Find(Node* map, const char* name) {
    for (Node& child : map->children) {
        if (IsSameName(child.name, name)) {
            return &child;
        }
    }
    return nullptr;
}

Node* FindOrAdd(Node* map, const char* name, uint8_t kind) {
    Node* node = Find(map, name);
    if (node == nullptr) {
        map->children.emplace_back();
        node = &map->children.back();
        node->name = name;
    }
    node->kind = kind;
    return node;
}
void SetText(Node* map, const char* name, const std::string& text) { FindOrAdd(map, name, KIND_TEXT)->text = text; }
void SetNumber(Node* map, const char* name, uint32_t number) { FindOrAdd(map, name, KIND_NUMBER)->number = number; }

/** The number that Steam knows an entry by, made as its own window for adding a game has long made it. */
uint32_t MakeId(const std::string& text) {
    uint32_t sum = 0xffffffff;
    for (const unsigned char c : text) {
        sum ^= c;
        for (int i = 0; i < 8; i++) {
            sum = (sum >> 1) ^ ((sum & 1) != 0 ? 0xedb88320 : 0);
        }
    }
    return ~sum | 0x80000000;
}

std::string Quote(const std::string& text) { return "\"" + text + "\""; }

}  // namespace

bool AddGame(std::vector<uint8_t>* bytes, const Game& game) {
    Node file;
    if (bytes->empty()) {
        FindOrAdd(&file, "shortcuts", KIND_MAP);
    } else {
        Reader reader = {*bytes, 0};
        if (!reader.readMap(&file, 0)) {
            return false;
        }
    }
    Node* list = Find(&file, "shortcuts");
    if (list == nullptr || list->kind != KIND_MAP) {
        return false;
    }
    Node* entry = nullptr;
    for (Node& other : list->children) {
        const Node* program = Find(&other, "Exe");
        const Node* name = Find(&other, "AppName");
        if ((program != nullptr && program->text == Quote(game.program)) || (name != nullptr && name->text == game.name)) {
            entry = &other;
            break;
        }
    }
    if (entry == nullptr) {
        const std::string number = std::to_string(list->children.size());
        list->children.emplace_back();
        entry = &list->children.back();
        entry->name = number;
        // What Steam writes for a new entry.
        for (const char* text : {"icon", "ShortcutPath", "DevkitGameID", "FlatpakAppID"}) {
            SetText(entry, text, "");
        }
        for (const char* number : {"IsHidden", "OpenVR", "Devkit", "DevkitOverrideAppID", "LastPlayTime"}) {
            SetNumber(entry, number, 0);
        }
        SetNumber(entry, "AllowDesktopConfig", 1);
        SetNumber(entry, "AllowOverlay", 1);
        FindOrAdd(entry, "tags", KIND_MAP);
    }
    // An entry's number stays: Steam keeps pictures and the controller's set-up by it.
    if (Find(entry, "appid") == nullptr) {
        SetNumber(entry, "appid", MakeId(Quote(game.program) + game.name));
    }
    SetText(entry, "AppName", game.name);
    SetText(entry, "Exe", Quote(game.program));
    SetText(entry, "StartDir", Quote(game.folder));
    SetText(entry, "LaunchOptions", game.arguments);
    bytes->clear();
    for (const Node& child : file.children) {
        Write(child, bytes);
    }
    bytes->push_back(KIND_END);
    return true;
}

}  // namespace steam
}  // namespace pce

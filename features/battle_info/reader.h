#pragma once
// The entries that Paper Cut adds to Tactics, each with a page that opens over the list, while the game waits for a command.
// Its "Tactics extras" takes them all away.

namespace battle_info {

struct Page {
    bool (*isThere)();          // Paper Cut's setting for it is on
    int order;                  // its place among them in Tactics
    const char* head;           // the label of its entry
    const char* (*getHelp)();   // the label of what Tactics says of it
    const char* (*getIcon)();
    void (*open)();
};

/** To be made once, as the program starts. */
class PageEntry {
public:
    explicit PageEntry(const Page& page);
};

}  // namespace battle_info

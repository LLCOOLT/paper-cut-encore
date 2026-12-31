// What this version brings (port/whats_new.h): Paper Cut's page and section of it, and the page after an update
// (features/whats_new) all show these lines. A release changes them (docs/RELEASING.md).
#include "port/whats_new.h"

#include <stdio.h>

#include <iterator>

#include "encore/version.h"
#include "port/pause_forms.h"
#include "port/tr.h"

namespace {

#define LINE(kind, text) {kind, text, text, text}

int GetLines(char (*out)[PORT_PAUSE_LINE], int max) {
    int count = 0;
    for (int i = 0; i < portWhatsNewHighlightCount && count < max; i++) {
        snprintf(out[count++], PORT_PAUSE_LINE, "- %s", portTrGame(portWhatsNewHighlights[i].utf8));
    }
    for (int i = 0; i < portWhatsNewCount && count < max; i++) {
        const PortWhatsNewLine& line = portWhatsNewLines[i];
        snprintf(out[count++], PORT_PAUSE_LINE, line.kind == PORT_WHATS_NEW_ITEM ? "- %s" : "%s", portTrGame(line.utf8));
    }
    return count;
}

const PortPauseInfo PAGE = {"What's new", GetLines, nullptr, nullptr, nullptr, nullptr, 0};

}  // namespace

extern "C" {

const char portWhatsNewVersion[] = PCE_VERSION;
const char portWhatsNewBuild[] = PCE_VERSION;

const PortWhatsNewLine portWhatsNewHighlights[] = {
    LINE(PORT_WHATS_NEW_ITEM, "Menus in Traditional Chinese, and fan translations of the game under Text language."),
    LINE(PORT_WHATS_NEW_ITEM, "The game and its update can stay in two folders, and a RomFS image or a .nup works too."),
    LINE(PORT_WHATS_NEW_ITEM, "The game no longer closes in rooms where no partner is with Mario."),
};
const int portWhatsNewHighlightCount = std::size(portWhatsNewHighlights);

const PortWhatsNewLine portWhatsNewLines[] = {
    LINE(PORT_WHATS_NEW_SECTION, "Picture and controls"),
    LINE(PORT_WHATS_NEW_ITEM, "Any shape of picture, larger pictures and up to 240 of them a second."),
    LINE(PORT_WHATS_NEW_ITEM, "Keyboard, mouse, touch and controllers, with every key and button yours to choose."),
    LINE(PORT_WHATS_NEW_SECTION, "Modes"),
    LINE(PORT_WHATS_NEW_ITEM, "Boss Rush and others are under Modes in the Start menu's Settings tab."),
    LINE(PORT_WHATS_NEW_ITEM, "Your game goes on afterwards as it was."),
    LINE(PORT_WHATS_NEW_SECTION, "Multiplayer"),
    LINE(PORT_WHATS_NEW_ITEM, "Co-op and versus, at home and online."),
    LINE(PORT_WHATS_NEW_SECTION, "Mods"),
    LINE(PORT_WHATS_NEW_ITEM, "Mods made for the Switch game work: put them into the folder \"mods\"."),
    LINE(PORT_WHATS_NEW_SECTION, "Saves"),
    LINE(PORT_WHATS_NEW_ITEM, "Bring saves from a Switch or an emulator, and take them back. Backups are in Settings, Saves."),
};
const int portWhatsNewCount = std::size(portWhatsNewLines);

// The page opens over the menu as one of lines. (Weak while an empty one is still in device_program.cpp.)
extern __attribute__((weak)) const PortPausePage gPortWhatsNewPage;
__attribute__((weak)) const PortPausePage gPortWhatsNewPage = {[](int) { portPauseInfoOpen(&PAGE); }, nullptr, nullptr, nullptr};

}  // extern "C"

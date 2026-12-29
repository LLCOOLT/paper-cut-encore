// Language > Game text packs (docs/DELOCALIZATION.md): the row that writes the game's own messages into the player's mods
// folder as a text pack's starting point. Reading and writing them are the game's own (port/message_dump.h).
#include "port/message_dump.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "../settings_ui.h"
#include <imgui.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>

extern "C" int portThreadIsMain(void); // os_thread_pc.c (port/platform.h, C only; BOOL is an int)

namespace {

std::string sResult;
// the last result in English, for the Start menu's row (its help box; sResult is the full page's)
std::atomic<const char*> sResultEn{nullptr};

// the dump; what it did, for the page
std::string dump() {
  PortMessageDump did{};
  portMessageDumpWrite(&did);
  if (did.files == 0) {
    sResultEn = "No message files could be read from the disc.";
    return portTr("No message files could be read from the disc.");
  }
  sResultEn = did.failed > 0 ? "Written, but some files could not be written."
                             : "Written to the mods folder. Turn it on in the mod manager.";
  char line[600];
  std::snprintf(line, sizeof(line),
                portTr("Written: mods/%s, %d messages in %d files. It is off in the mod manager until you turn it on."),
                portMessageDumpFolder(), did.messages, did.files);
  std::string out = line;
  if (did.failed > 0) {
    out += " ";
    out += portTr("Some files could not be written.");
  }
  return out;
}

// asked from the page's or the Start menu's thread, done on the game's frame (the disc is the game's)
std::atomic<bool> sAsked;
std::mutex sLock;

std::string result() {
  std::lock_guard lock(sLock);
  return sResult;
}

void ask() {
  {
    std::lock_guard lock(sLock);
    sResult = portTr("Writing the template...");
  }
  sAsked = true;
}

void section(int inGame) {
  portui::hint("A text pack changes the game's own messages (dialogue, names, items, menus) in any "
               "language: a mod with a messages folder. This writes every message of your disc into "
               "the mods folder as a pack's starting point; see docs/DELOCALIZATION.md.");
  if (!inGame) {
    portui::hint("Start the game to write the template: it reads the messages from your disc.");
    return;
  }
  // written again over a template there, a translation made in it would be lost: pressed twice then
  static bool sConfirm;
  const bool there = portMessageDumpThere() != 0;
  if (ImGui::Button(portTrLabel(sConfirm ? "Write it again over the template (changes made in it are lost)"
                                         : "Write the game's messages as a text pack template"))) {
    if (there && !sConfirm) {
      sConfirm = true;
    } else {
      sConfirm = false;
      ask();
    }
  }
  if (sConfirm) {
    portui::sameLineOrSmallButton(portTrLabel("Cancel##msgdump"));
    if (ImGui::SmallButton(portTrLabel("Cancel##msgdump"))) {
      sConfirm = false;
    }
  }
  const std::string now = result();
  if (!now.empty()) {
    portui::hintText(now.c_str());
  }
}

int formRows(PortPauseRow* out, int max) {
  if (max < 1) {
    return 0;
  }
  // (a template there already: A twice writes over it, so the note says what is lost, as the full page's button)
  const bool there = portMessageDumpThere() != 0;
  out[0] = portPauseRow("Write the game's messages as a text pack template",
                        there ? "A template is there already: writing it again loses the changes made in it."
                              : "Every message of your disc, into the mods folder (text-pack-template), off until "
                                "you turn it on.",
                        nullptr, 0, PORT_PAUSE_ROW_CONFIRM);
  return 1;
}

const char* formAct(int id, int dir) {
  if (dir != 0 || id != 0) {
    return nullptr;
  }
  if (!portThreadIsMain()) {
    ask(); // (written on the game's frame: the disc is the game's)
    return "Writing the template...";
  }
  // the Start menu runs on the game's frame: written now, and how it went said in the help box
  sAsked = false;
  const std::string done = dump();
  {
    std::lock_guard lock(sLock);
    sResult = done;
  }
  return sResultEn.load();
}

const PortPauseForm kForm = {"Language", "Game text packs", formRows, formAct};

struct Register {
  Register() {
    portPauseAddForm(&kForm);
    portSettingsAddSection("Language", "Game text packs", nullptr, 0, section,
                           "text pack messages dump template dialogue delocalization delocalisation translation mod");
  }
} sRegister;

} // namespace

// the game's frame: a template asked for is written
extern "C" void portMessageDumpFrame(void) {
  if (!sAsked.exchange(false)) {
    return;
  }
  const std::string done = dump();
  std::lock_guard lock(sLock);
  sResult = done;
}

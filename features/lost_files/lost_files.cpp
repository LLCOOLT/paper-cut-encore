// Asks what to do when a file of the game can't be read while it runs, as Paper Cut does: once it is there again, the game
// goes on as if nothing had been. The game itself takes no notice of such an error, and would go on with what isn't there.
#include "pce/lost_files.h"

#include <stdio.h>
#include <stdlib.h>

#include "../../host/src/window.h"
#include "port/tr.h"

namespace {

bool Ask(const std::string& file) {
    if (getenv("PCE_HEADLESS") != nullptr || getenv("PCE_FAST") != nullptr) {
        fprintf(stderr, "[lost file] tried again without a question: %s\n", file.c_str());
        return true;  // (nobody is there to answer)
    }
    const std::string text = std::string(portTr("The game's files can't be read any more:")) + "\n\n" + file + "\n\n" +
                             portTr("Put the card or the drive back, then try again with OK. Cancel quits; what wasn't saved is lost.");
    if (pce::host::Confirm(text)) {
        return true;
    }
    fflush(nullptr);
    _Exit(0);
}

const bool s_IsSet = (pce::files::SetLostFileQuestion(Ask), true);

}  // namespace

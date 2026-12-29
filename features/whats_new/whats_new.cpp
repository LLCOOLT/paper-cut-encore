// What is new in this version, once after an update: the highlights of Paper Cut's page of it (paper_cut/whats_new.cpp).
#include <stdio.h>

#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "encore/version.h"
#include "pcc/update.h"
#include "port/tr.h"
#include "port/whats_new.h"

namespace pce {
namespace whats_new {
namespace {

using shared::GetText;

const char FILE_NAME[] = "whats_new.txt";  // the version that was played last
const char RELEASES[] = "https://github.com/LLCOOLT/paper-cut-encore/releases/tag/v";
// Mario has to be free for so long: between two parts of a scene he may be for a moment.
const int FREE_FRAMES = 90;

void Open() {
    features::Page page;
    page.text = [] {
        std::u16string text = GetText("WHATS_NEW_HEAD", {features::ToWide(PCE_VERSION)});
        for (int i = 0; i < portWhatsNewHighlightCount; i++) {
            text += u"\n" + features::ToWide(portTrGame(portWhatsNewHighlights[i].utf8));
        }
        return text;
    };
    page.rows = [] {
        return std::vector<features::Page::Row>{
            {GetText("WHATS_NEW_ALL"), [] { shared::OpenAddress(std::string(RELEASES) + PCE_VERSION); }}};
    };
    features::OpenPage(page);
}

void Update() {
    static bool s_IsDone = false;
    static int s_FreeFrames = 0;
    if (s_IsDone) {
        return;
    }
    const bool isQuiet = features::IsFieldFree() && !features::IsModeOn() && !features::IsPageOpen() && !shared::IsPageOpen();
    s_FreeFrames = isQuiet ? s_FreeFrames + 1 : 0;
    if (s_FreeFrames < FREE_FRAMES) {
        return;
    }
    s_IsDone = true;
    const std::vector<std::string> lines = features::ReadLines(FILE_NAME);
    if (!lines.empty() && lines[0] == PCE_VERSION) {
        return;
    }
    // Somebody who plays for the first time has no older version to compare with, and going back to an older one is no news
    // either.
    features::WriteLines(FILE_NAME, {PCE_VERSION});
    if (!lines.empty() && pcc::update::IsNewer(PCE_VERSION, lines[0]) && portWhatsNewHighlightCount > 0) {
        fprintf(stderr, "[what's new] %s after %s\n", PCE_VERSION, lines[0].c_str());
        Open();
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace whats_new
}  // namespace pce

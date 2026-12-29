// Paper Cut's one question over the field (port/ask_card.h), asked with this game's own message window and its list of
// answers (features/framework/kit.h). When it may come up, how long it waits for that and what it says when it is dropped
// are Paper Cut's rules; the choosing by controller, keyboard, mouse and touch is that of every other list here.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "port/ask_card.h"
#include "port/bg_write.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "text_tags.h"

namespace {

using namespace pce;

enum State { STATE_NONE, STATE_UP, STATE_WAITING };

const int QUIET_FRAMES = 60;             // the field has to be free for this long
const int LONGEST_WAIT = 5 * 60 * 60;    // frames, where the card doesn't say

PortAskCard s_Card;
std::string s_Id, s_Title, s_Text;
std::vector<std::string> s_Answers;
State s_State = STATE_NONE;
int s_Number = 0;  // of the card that is asked; a window that is still open for an earlier one closes at the next answer
int s_Waited = 0, s_Quiet = 0, s_Age = 0;
int s_TestAnswer = -1, s_TestAt = 0;

void Finish(int answer, const char* how) {
    void (*const done)(int) = s_Card.done;
    s_State = STATE_NONE;
    s_Number++;
    printf("[ask] %s: %s %d (%s)\n", s_Id.c_str(), answer >= 0 ? "answered" : "dropped", answer,
           answer >= 0 ? s_Answers[static_cast<size_t>(answer)].c_str() : how);
    portLogFlushSoon();
    if (done != nullptr) {
        done(answer);  // (may ask the next card)
    }
}

void Show() {
    features::Page page;
    page.text = [] { return paper_cut::ToGameText((std::string(portTrGame(s_Title.c_str())) + "\n" + s_Text).c_str()); };
    page.rows = [number = s_Number] {
        std::vector<features::Page::Row> rows;
        for (size_t i = 0; i < s_Answers.size(); i++) {
            rows.push_back({paper_cut::ToGameText(portTrGame(s_Answers[i].c_str())), [number, i] {
                                features::ClosePage();
                                if (s_State == STATE_UP && number == s_Number) {
                                    Finish(static_cast<int>(i), "A");
                                }
                            }});
        }
        return rows;
    };
    page.cursor = static_cast<size_t>(s_Card.first);
    features::OpenPage(page);
}

void Run() {
    if (s_State == STATE_NONE) {
        return;
    }
    if (!features::IsInGame() || portStateSyncOn() || portReplayActive()) {
        Finish(-1, "left the game");
        return;
    }
    if (s_State == STATE_WAITING) {
        if (++s_Waited > (s_Card.waitFrames > 0 ? s_Card.waitFrames : LONGEST_WAIT)) {
            Finish(-1, "no quiet moment");
            return;
        }
        s_Quiet = features::IsFieldFree() && !features::IsPageOpen() && !features::IsModeOn() ? s_Quiet + 1 : 0;
        if (s_Quiet < QUIET_FRAMES) {
            return;
        }
        s_State = STATE_UP;
        s_Age = 0;
        Show();
        printf("[ask] %s: shown\n", s_Id.c_str());
        portLogFlushSoon();
        return;
    }
    s_Age++;
    if (s_TestAnswer >= 0 && s_Age >= s_TestAt) {
        const int answer = std::min(s_TestAnswer, s_Card.count - 1);
        s_TestAnswer = -1;
        Finish(answer, "test");
        return;
    }
    if (!features::IsPageOpen()) {
        // The list's own "Back", which every list here has.
        if (s_Card.back >= 0) {
            Finish(s_Card.back, "B");
        } else {
            Show();  // this card waits for a choice
        }
    }
}

features::EachFrame s_Frame(Run);

}  // namespace

extern "C" {

int portAskCardOpen(const PortAskCard* card, const char* text) {
    if (s_State != STATE_NONE || card == nullptr || card->count <= 0 || card->count > PORT_ASK_MAX_ANSWERS) {
        return 0;
    }
    s_Card = *card;
    s_Id = card->id != nullptr ? card->id : "";
    s_Title = card->title != nullptr ? card->title : "";
    s_Text = text != nullptr ? text : "";
    s_Answers.clear();
    for (int i = 0; i < card->count; i++) {
        s_Answers.push_back(card->answers[i] != nullptr ? card->answers[i] : "");
    }
    s_Card.first = card->first >= 0 && card->first < card->count ? card->first : 0;
    s_Card.back = card->back < card->count ? card->back : -1;
    s_State = STATE_WAITING;
    s_Number++;
    s_Waited = s_Quiet = s_Age = 0;
    s_TestAnswer = -1;
    if (const char* const test = getenv("TTYD_ASK_TEST")) {
        const char* const at = strchr(test, '@');
        s_TestAnswer = atoi(test);
        s_TestAt = at != nullptr ? atoi(at + 1) : 60;
    }
    printf("[ask] %s: waiting for a quiet moment\n", s_Id.c_str());
    portLogFlushSoon();
    return 1;
}

int portAskCardState(void) { return s_State; }

void portAskCardClose(const char* id) {
    if (s_State != STATE_NONE && id != nullptr && s_Id == id) {
        Finish(-1, "answered elsewhere");
    }
}

}  // extern "C"

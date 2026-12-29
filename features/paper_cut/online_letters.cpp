// A letter from a friend has come: said once in the field, and not only by the number on the Mailbox SP's page. The letters
// themselves are asked for where Paper Cut does it (portLettersCheck).

#include "hud/hud.h"
#include "port/labs.h"
#include "port/letters.h"
#include "tool_kit/tools.h"

namespace {

using namespace pce;

tools::Task s_Task([] {
    static int s_Known = -1;
    if (!tools::IsFieldFree() || !portLabOn("friends")) {
        return;
    }
    const int count = portLettersUnread();
    if (count > s_Known && count > 0) {
        tools::Notify(hud::GetText("ONLINE_LETTER_CAME", {hud::ToText(count)}));
    }
    s_Known = count;
});

}  // namespace

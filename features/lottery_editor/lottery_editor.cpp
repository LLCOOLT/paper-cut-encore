// The lottery's state in the player's file: a ticket, today's number, a prize and the mark of a changed clock.
#include <stdio.h>
#include <stdlib.h>

#include "encore/steady.h"
#include "framework/package.h"
#include "lottery/lottery.h"
#include "nn/time/time_Api.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"

namespace pce {
namespace lottery_editor {
namespace {

using namespace ::lottery;

const char TICKET[] = "ITEM_KEY_EVT_LOTTERY_NUMBER";
const u64 SECONDS_IN_DAY = 24 * 60 * 60;
const s32 NUMBERS = 10000;
const s32 FLAGS_ANY_WIN = LOTTERY_FLAG_ATARI_1 | LOTTERY_FLAG_ATARI_2 | LOTTERY_FLAG_ATARI_3 | LOTTERY_FLAG_ATARI_4;

Lottery& Get() { return pouch::g_PouchData->lottery; }

/** The time as the lottery's script counts it: the days of the calendar in seconds, and the seconds of today. */
u64 GetNow() {
    nn::time::PosixTime now;
    nn::time::StandardUserSystemClock::GetCurrentTime(&now);
    nn::time::CalendarTime date;
    nn::time::CalendarAdditionalInfo info;
    nn::time::ToCalendarTime(&date, &info, now);
    return static_cast<u64>(nn::time::DateToDays(date.year, date.month, date.day)) * SECONDS_IN_DAY + date.hour * 3600 +
           date.minute * 60 + date.second;
}

bool HasTicket() { return (Get().flag & LOTTERY_FLAG_Buy) != 0; }

/** Sets the ticket's number, and gives the ticket first when there is none. */
bool SetTicket(s32 number) {
    if (pouch::g_PouchData->checkItem(TICKET) == 0 && !pouch::g_PouchData->getItem(TICKET)) {
        tools::Notify(tools::GetText("LOTTERY_EDITOR_FULL"));
        return false;
    }
    if (!HasTicket()) {
        Get().flag |= LOTTERY_FLAG_Buy;
        Get().buytime = GetNow();
    }
    Get().buynum = static_cast<s16>(number);
    return true;
}

/** Makes the next visit the first one of a day, as if the last one had been yesterday. */
void MakeNewDay() {
    const u64 yesterday = GetNow() - SECONDS_IN_DAY;
    Lottery& lottery = Get();
    lottery.flag &= ~(LOTTERY_FLAG_Error | FLAGS_ANY_WIN);
    lottery.todaytime = yesterday;
    // A purchase that lies ahead would count as a changed clock.
    if (lottery.buytime > yesterday) {
        lottery.buytime = yesterday;
    }
    for (u64& time : lottery.accesstime) {
        time = yesterday;
    }
}

/**
 * The next number drawn wins prize `prize` (0: all four digits). The game's script draws a winning number when as many
 * days have gone by since the ticket was bought as `first` to `forth` say, and it draws at the first look at the shop's
 * board on a new day. Set for today, so it has to be today's look.
 */
void Win(s32 prize) {
    if ((!HasTicket() || pouch::g_PouchData->checkItem(TICKET) == 0) && !SetTicket(HasTicket() ? Get().buynum : static_cast<int>(pce_GetSeed(static_cast<u32>(rand())) % NUMBERS))) {
        return;
    }
    MakeNewDay();
    Lottery& lottery = Get();
    lottery.flag |= LOTTERY_FLAG_Init;  // else the draw is the first one ever, which never wins
    const s16 days = static_cast<s16>(GetNow() / SECONDS_IN_DAY - lottery.buytime / SECONDS_IN_DAY);
    s16* const winDays[] = {&lottery.first, &lottery.second, &lottery.third, &lottery.forth};
    for (s32 i = 0; i < 4; i++) {
        if (i == prize) {
            *winDays[i] = days;
        } else if (*winDays[i] == days) {
            *winDays[i] = days + 1;  // the better prize would come first
        }
    }
    fprintf(stderr, "[lottery] ticket %04d wins prize %d on day %d\n", lottery.buynum, prize + 1, days);
}

void AskTicket() {
    std::string text;
    if (!tools::AskText(tools::GetText("LOTTERY_EDITOR_NUMBER"), 4, &text)) {
        return;
    }
    if (text.empty() || text.size() > 4 || text.find_first_not_of("0123456789") != std::string::npos) {
        tools::Notify(tools::GetText("LOTTERY_EDITOR_NO_NUMBER"));
        return;
    }
    SetTicket(atoi(text.c_str()));
}

std::u16string FormatNumber(bool is, s32 number) {
    char text[16];
    snprintf(text, sizeof(text), "%04d", number);
    return is ? features::ToWide(text) : tools::GetText("LOTTERY_EDITOR_NONE");
}

void Open() {
    tools::List list;
    list.text = [] {
        const Lottery& lottery = Get();
        const bool isMarked = (lottery.flag & LOTTERY_FLAG_Error) != 0;
        return tools::Format(tools::GetText("LOTTERY_EDITOR_LIST"),
                             {FormatNumber(HasTicket(), lottery.buynum),
                              FormatNumber((lottery.flag & LOTTERY_FLAG_Init) != 0 && !isMarked && lottery.todaynum >= 0, lottery.todaynum),
                              tools::GetText(isMarked ? "LOTTERY_EDITOR_ON" : "LOTTERY_EDITOR_OFF")});
    };
    list.rows = [] {
        std::vector<tools::List::Row> rows;
        rows.push_back({tools::GetText("LOTTERY_EDITOR_TICKET"), AskTicket});
        const char* const LABELS[] = {"LOTTERY_EDITOR_WIN_1", "LOTTERY_EDITOR_WIN_2", "LOTTERY_EDITOR_WIN_3", "LOTTERY_EDITOR_WIN_4"};
        for (s32 i = 0; i < 4; i++) {
            rows.push_back({tools::GetText(LABELS[i]), [i] { Win(i); }});
        }
        rows.push_back({tools::GetText("LOTTERY_EDITOR_NEW"), MakeNewDay});
        const bool isMarked = (Get().flag & LOTTERY_FLAG_Error) != 0;
        rows.push_back({tools::GetText(isMarked ? "LOTTERY_EDITOR_UNMARK" : "LOTTERY_EDITOR_MARK"), [isMarked] {
            if (isMarked) {
                MakeNewDay();
            } else {
                Get().flag |= LOTTERY_FLAG_Error;
            }
        }});
        return rows;
    };
    tools::OpenList(list);
}

void Update() {
    if (tools::TakeAction("lottery_editor.open")) {
        Open();
    }
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace lottery_editor
}  // namespace pce

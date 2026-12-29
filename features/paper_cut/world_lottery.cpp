// The lottery of Rogueport for Paper Cut's practice page (port/lottery_practice.h). The game's script counts the days of
// the calendar here, not every 24 hours as the GameCube game does, so the times set are those of days.
#include <stdio.h>

#include <algorithm>

#include "framework/kit.h"
#include "lottery/lottery.h"
#include "nn/time/time_Api.h"
#include "port/discover.h"
#include "port/lottery_practice.h"
#include "port/practice_tools.h"
#include "pouch/pouch.h"

namespace {

using namespace ::lottery;

const char TICKET[] = "ITEM_KEY_EVT_LOTTERY_NUMBER";
const u64 DAY = 24 * 60 * 60;
const int NUMBERS = 10000;
const u16 ANY_WIN = LOTTERY_FLAG_ATARI_1 | LOTTERY_FLAG_ATARI_2 | LOTTERY_FLAG_ATARI_3 | LOTTERY_FLAG_ATARI_4;
// The days from the purchase on which each prize is drawn: Paper Cut's, in the middle of what the game may draw.
const s16 PRIZE_DAYS[PORT_LOTTERY_PRIZES] = {365, 100, 30, 7};

/** The file's lottery, or null when none is being played. */
Lottery* Get() { return pce::features::IsInGame() && pouch::g_PouchData != nullptr ? &pouch::g_PouchData->lottery : nullptr; }

/** The same, for a change: null too where none is allowed, as online and in a replay. */
Lottery* GetToChange() { return portPracticeEditRefusal() == nullptr ? Get() : nullptr; }

/** The time as the lottery's script counts it: the days of the calendar in seconds, and the seconds of today. */
u64 GetNow() {
    nn::time::PosixTime now;
    nn::time::StandardUserSystemClock::GetCurrentTime(&now);
    nn::time::CalendarTime date;
    nn::time::CalendarAdditionalInfo info;
    nn::time::ToCalendarTime(&date, &info, now);
    return static_cast<u64>(nn::time::DateToDays(date.year, date.month, date.day)) * DAY + date.hour * 3600 + date.minute * 60 +
           date.second;
}

s16* GetPrizeDay(Lottery* lottery, int prize) {
    s16* const days[PORT_LOTTERY_PRIZES] = {&lottery->first, &lottery->second, &lottery->third, &lottery->forth};
    return days[prize];
}

void SetPrizeDays(Lottery* lottery) {
    for (int i = 0; i < PORT_LOTTERY_PRIZES; i++) {
        *GetPrizeDay(lottery, i) = PRIZE_DAYS[i];
    }
}

/** The ticket is a thing in the bag as well, which the shop asks for. False: no room for it. */
bool GiveThing() { return pouch::g_PouchData->checkItem(TICKET) != 0 || pouch::g_PouchData->getItem(TICKET); }

bool GiveTicket(Lottery* lottery, int number) {
    if (!GiveThing()) {
        return false;
    }
    const u64 now = GetNow();
    lottery->buynum = static_cast<s16>(number);
    lottery->buytime = now;
    lottery->accesstime[0] = lottery->accesstime[1] = now;
    lottery->flag |= LOTTERY_FLAG_Buy;
    SetPrizeDays(lottery);
    return true;
}

}  // namespace

extern "C" {

long long portLotteryNow(void) { return static_cast<long long>(GetNow()); }

int portLotteryHeld(void) {
    const Lottery* const lottery = Get();
    return lottery != nullptr && (lottery->flag & LOTTERY_FLAG_Buy) != 0 ? 1 : 0;
}

int portLotteryTicket(void) { return portLotteryHeld() ? Get()->buynum : -1; }

int portLotteryToday(void) {
    const Lottery* const lottery = Get();
    if (lottery == nullptr || (lottery->flag & LOTTERY_FLAG_Init) == 0 || (lottery->flag & LOTTERY_FLAG_Error) != 0 ||
        lottery->todaynum < 0) {
        return -1;
    }
    return lottery->todaynum;
}

int portLotteryDaysTo(int prize) {
    const u64 now = GetNow();
    if (!portLotteryHeld() || prize < 0 || prize >= PORT_LOTTERY_PRIZES || now < Get()->buytime) {
        return -1;
    }
    const int day = static_cast<int>(now / DAY - Get()->buytime / DAY);
    // (a day that has passed comes round again at a later visit, which the game's script works out)
    return std::max(*GetPrizeDay(Get(), prize) - day, 0);
}

int portLotteryClockMarked(void) {
    const Lottery* const lottery = Get();
    return lottery != nullptr && (lottery->flag & LOTTERY_FLAG_Error) != 0 ? 1 : 0;
}

int portLotterySetTicket(int number) {
    Lottery* const lottery = GetToChange();
    if (lottery == nullptr || number < 0 || number >= NUMBERS) {
        return 0;
    }
    if (!portLotteryHeld()) {
        if (!GiveTicket(lottery, number)) {
            return 0;
        }
    } else if (!GiveThing()) {
        return 0;
    }
    lottery->buynum = static_cast<s16>(number);
    portDiscoverUsed("lottery");
    fprintf(stderr, "[lottery] practice: ticket %04d\n", number);
    return 1;
}

int portLotteryNextVisit(int prize) {
    Lottery* const lottery = GetToChange();
    if (lottery == nullptr || prize < 0 || prize > PORT_LOTTERY_PRIZES) {
        return 0;
    }
    const u64 now = GetNow(), yesterday = now - DAY;
    if (prize < PORT_LOTTERY_PRIZES && !(portLotteryHeld() ? GiveThing() : GiveTicket(lottery, static_cast<int>(now % NUMBERS)))) {
        return 0;
    }
    // The next visit is the first of a day, for the draw and for each who sells, with no mark of a changed clock. Without
    // the flag of a first draw the next would be the very first, which never wins.
    lottery->flag |= LOTTERY_FLAG_Init;
    lottery->flag &= static_cast<u16>(~(LOTTERY_FLAG_Error | LOTTERY_FLAG_ReBuy | ANY_WIN));
    lottery->todaytime = yesterday;
    for (u64& time : lottery->accesstime) {
        time = yesterday;
    }
    if (prize < PORT_LOTTERY_PRIZES) {
        // Bought yesterday: today is the first day since, and this prize's.
        lottery->buytime = yesterday;
        SetPrizeDays(lottery);
        *GetPrizeDay(lottery, prize) = 1;
    } else if (portLotteryHeld() && lottery->buytime > yesterday) {
        lottery->buytime = yesterday;  // a purchase that lies ahead would count as a changed clock
    }
    portDiscoverUsed("lottery");
    fprintf(stderr, "[lottery] practice: the next visit draws prize %d (%d: any number), ticket %04d\n", prize, PORT_LOTTERY_PRIZES,
            portLotteryTicket());
    return 1;
}

int portLotterySetClockMark(int on) {
    Lottery* const lottery = GetToChange();
    if (lottery == nullptr) {
        return 0;
    }
    if (on) {
        lottery->flag |= LOTTERY_FLAG_Error;  // as the game's script marks it
        lottery->todaynum = -1;
    } else {
        const u64 now = GetNow();
        lottery->flag &= static_cast<u16>(~(LOTTERY_FLAG_Error | LOTTERY_FLAG_ReBuy));
        // No time may lie ahead, or the script would mark the clock again; and a new number at the next visit.
        lottery->buytime = std::min(lottery->buytime, now);
        for (u64& time : lottery->accesstime) {
            time = std::min(time, now);
        }
        lottery->todaytime = now - DAY;
    }
    portDiscoverUsed("lottery");
    return 1;
}

}  // extern "C"

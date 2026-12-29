#include "nn/time/time_Api.h"

#include <time.h>

// Declared only by the game's main_loop.cpp.
namespace nn {
namespace time {

Result Initialize();

}  // namespace time
}  // namespace nn

namespace {

const int64_t SECONDS_PER_DAY = 86400;
// From 0001-01-01 to 1970-01-01.
const int64_t EPOCH_DAYS = 719162;

// Days since 1970-01-01 of a date in the Gregorian calendar, counting years from March.
int64_t DaysFromCivil(int64_t year, int month, int day) {
    year -= month <= 2;
    int64_t era = (year >= 0 ? year : year - 399) / 400;
    int64_t yearOfEra = year - era * 400;
    int64_t dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    int64_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

void CivilFromDays(int64_t days, int* year, int* month, int* day) {
    days += 719468;
    int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    int64_t dayOfEra = days - era * 146097;
    int64_t yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    int64_t fromMarch = (5 * dayOfYear + 2) / 153;
    *day = static_cast<int>(dayOfYear - (153 * fromMarch + 2) / 5 + 1);
    *month = static_cast<int>(fromMarch < 10 ? fromMarch + 3 : fromMarch - 9);
    *year = static_cast<int>(yearOfEra + era * 400 + (*month <= 2));
}

// The PC's time zone at that moment, in seconds east of UTC.
int64_t UtcOffset(int64_t posix, bool* daylightSaving) {
    time_t time = static_cast<time_t>(posix);
    tm local = {};
#ifdef _WIN32
    bool known = localtime_s(&local, &time) == 0;
#else
    bool known = localtime_r(&time, &local) != nullptr;
#endif
    *daylightSaving = known && local.tm_isdst > 0;
    if (!known) {
        return 0;
    }
    int64_t seconds = DaysFromCivil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) * SECONDS_PER_DAY +
                      local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    return seconds - posix;
}

}  // namespace

nn::Result nn::time::Initialize() { return nn::Result(); }

nn::Result nn::time::StandardUserSystemClock::GetCurrentTime(PosixTime* outPosixTime) {
    outPosixTime->value = static_cast<int64_t>(::time(nullptr));
    return nn::Result();
}

// Local time, as the console's user time zone would give.
nn::Result nn::time::ToCalendarTime(CalendarTime* outCalendar, CalendarAdditionalInfo* outAdditionalInfo,
                                    const PosixTime& posixTime) {
    bool daylightSaving;
    int64_t offset = UtcOffset(posixTime.value, &daylightSaving);
    int64_t local = posixTime.value + offset;
    int64_t days = local / SECONDS_PER_DAY;
    int64_t seconds = local % SECONDS_PER_DAY;
    if (seconds < 0) {
        seconds += SECONDS_PER_DAY;
        days--;
    }
    int year, month, day;
    CivilFromDays(days, &year, &month, &day);
    outCalendar->year = static_cast<int16_t>(year);
    outCalendar->month = static_cast<int8_t>(month);
    outCalendar->day = static_cast<int8_t>(day);
    outCalendar->hour = static_cast<int8_t>(seconds / 3600);
    outCalendar->minute = static_cast<int8_t>(seconds / 60 % 60);
    outCalendar->second = static_cast<int8_t>(seconds % 60);
    if (outAdditionalInfo != nullptr) {
        *outAdditionalInfo = CalendarAdditionalInfo();
        // 1970-01-01 was a Thursday.
        outAdditionalInfo->dayOfWeek = static_cast<DayOfWeek>(((days + 4) % 7 + 7) % 7);
        outAdditionalInfo->yearDay = static_cast<int32_t>(days - DaysFromCivil(year, 1, 1));
        outAdditionalInfo->timeZone.isDaylightSavingTime = daylightSaving;
        outAdditionalInfo->timeZone.utcOffsetSeconds = static_cast<int32_t>(offset);
    }
    return nn::Result();
}

int32_t nn::time::DateToDays(int year, int month, int day) {
    return static_cast<int32_t>(DaysFromCivil(year, month, day) + EPOCH_DAYS);
}

void nn::time::DaysToDate(int* outYear, int* outMonth, int* outDay, int32_t days) {
    CivilFromDays(days - EPOCH_DAYS, outYear, outMonth, outDay);
}

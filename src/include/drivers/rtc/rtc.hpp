#pragma once

#include "utils/types.hpp"

/**
 * @file rtc.hpp
 * @brief CMOS/RTC clock driver
 *
 * The old `date` command just printed a hardcoded string. Now we actually read
 * the CMOS chip (ports 0x70/0x71) so the shell shows the real time, and uptime
 * can be reported as wall-clock seconds too.
 */

struct DateTime {
    uint16_t year;   // full year, 2026
    uint8_t month;   // 1-12
    uint8_t day;     // 1-31
    uint8_t hour;    // 0-23
    uint8_t minute;
    uint8_t second;
    uint8_t weekday; // 0 = Sunday
    bool valid;
};

namespace RTC {

void initialize();
bool read(DateTime* out);
const char* month_name(uint8_t month);
const char* weekday_name(uint8_t weekday);

/// "Mon Dec 07 17:20:31 UTC 2026" style (25 chars + NUL)
void format(const DateTime& dt, char* out);

}

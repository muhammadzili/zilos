#include "drivers/rtc/rtc.hpp"
#include "utils/ports.hpp"

static const uint16_t CMOS_ADDR = 0x70;
static const uint16_t CMOS_DATA = 0x71;

static uint8_t cmos_read(uint8_t reg) {
    outb(CMOS_ADDR, reg);
    return inb(CMOS_DATA);
}

static bool update_in_progress() {
    return (cmos_read(0x0A) & 0x80) != 0;
}

// bcd_to_bin: some RTCs report binary, most report BCD
static uint8_t bcd_to_bin(uint8_t value, bool bcd) {
    if (!bcd) return value;
    return (uint8_t)((value & 0x0F) + ((value >> 4) * 10));
}

void RTC::initialize() {
    // nothing to program: CMOS is already running, just make sure NMI stays on
    outb(CMOS_ADDR, 0x0B);
}

bool RTC::read(DateTime* out) {
    if (!out) return false;

    uint8_t second, minute, hour, day, month, year, weekday;
    uint8_t last_second = 0xFF, last_minute = 0xFF, last_hour = 0xFF;

    // read twice so we never grab a value mid-update
    for (int attempt = 0; attempt < 4; attempt++) {
        while (update_in_progress()) { }

        second  = cmos_read(0x00);
        minute  = cmos_read(0x02);
        hour    = cmos_read(0x04);
        weekday = cmos_read(0x06);
        day     = cmos_read(0x07);
        month   = cmos_read(0x08);
        year    = cmos_read(0x09);

        if (second == last_second && minute == last_minute && hour == last_hour) break;
        last_second = second;
        last_minute = minute;
        last_hour = hour;
    }

    uint8_t status_b = cmos_read(0x0B);
    bool bcd = (status_b & 0x04) == 0;
    bool twelve_hour = (status_b & 0x02) != 0;
    bool was_pm = (hour & 0x80) != 0;

    second  = bcd_to_bin(second, bcd);
    minute  = bcd_to_bin(minute, bcd);
    hour    = bcd_to_bin((uint8_t)(hour & 0x7F), bcd);
    day     = bcd_to_bin(day, bcd);
    month   = bcd_to_bin(month, bcd);
    year    = bcd_to_bin(year, bcd);
    weekday = bcd_to_bin(weekday, bcd);

    if (twelve_hour && hour <= 12) {
        hour = (uint8_t)(hour % 12);
        if (was_pm) hour = (uint8_t)(hour + 12);
    }

    // years are 2 digit in the RTC, assume 2000+ (good until 2100 ig)
    out->year    = (uint16_t)(2000 + year);
    out->month   = month;
    out->day     = day;
    out->hour    = hour;
    out->minute  = minute;
    out->second  = second;
    // CMOS weekday is 1..7 with 1 = Sunday, our table is 0 based
    out->weekday = (weekday >= 1 && weekday <= 7) ? (uint8_t)(weekday - 1) : 0;
    out->valid   = (month >= 1 && month <= 12) && (day >= 1 && day <= 31) &&
                   (hour <= 23) && (minute <= 59) && (second <= 59);
    return out->valid;
}

const char* RTC::month_name(uint8_t month) {
    static const char* names[] = {
        "???", "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    if (month < 1 || month > 12) return names[0];
    return names[month];
}

const char* RTC::weekday_name(uint8_t weekday) {
    static const char* names[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    if (weekday > 6) return "???";
    return names[weekday];
}

static void push2(char*& p, uint8_t value) {
    *p++ = (char)('0' + (value / 10));
    *p++ = (char)('0' + (value % 10));
}

void RTC::format(const DateTime& dt, char* out) {
    char* p = out;
    const char* day = weekday_name(dt.weekday);
    for (int i = 0; day[i]; i++) *p++ = day[i];
    *p++ = ' ';

    const char* mon = month_name(dt.month);
    for (int i = 0; mon[i]; i++) *p++ = mon[i];
    *p++ = ' ';

    push2(p, dt.day);
    *p++ = ' ';
    push2(p, dt.hour);
    *p++ = ':';
    push2(p, dt.minute);
    *p++ = ':';
    push2(p, dt.second);
    *p++ = ' ';

    const char* tz = "UTC ";
    for (int i = 0; tz[i]; i++) *p++ = tz[i];

    // year
    char y[8];
    int yi = 0;
    uint16_t yr = dt.year;
    if (yr == 0) { y[yi++] = '0'; }
    while (yr > 0) { y[yi++] = (char)('0' + (yr % 10)); yr /= 10; }
    while (yi-- > 0) *p++ = y[yi];

    *p = '\0';
}

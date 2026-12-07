#include "kernel/log.hpp"
#include "drivers/video/vga.hpp"
#include "arch/i386/timer.hpp"

namespace Log {

static Line lines[MAX_LINES];
static uint32_t line_count = 0;
static uint32_t next_slot = 0;

void initialize() {
    line_count = 0;
    next_slot = 0;
    for (uint32_t i = 0; i < MAX_LINES; i++) {
        lines[i].ms = 0;
        lines[i].text[0] = '\0';
    }
}

void add(const char* msg) {
    if (!msg) return;

    Line* slot = &lines[next_slot];
    slot->ms = Timer::uptime_ms();

    uint32_t i = 0;
    while (msg[i] && i < MAX_LEN - 1) {
        slot->text[i] = msg[i];
        i++;
    }
    slot->text[i] = '\0';

    next_slot = (next_slot + 1) % MAX_LINES;
    if (line_count < MAX_LINES) line_count++;
}

uint32_t count() { return line_count; }

static void print_ts(uint32_t ms) {
    char buf[12];
    uint32_t seconds = ms / 1000;
    uint32_t millis = ms % 1000;

    VGA::print("[");
    VGA::itoa(seconds, buf, 10);
    // right align seconds in 5 columns
    uint32_t len = 0;
    while (buf[len]) len++;
    for (uint32_t p = len; p < 5; p++) VGA::print(" ");
    VGA::print(buf);
    VGA::print(".");
    if (millis < 100) VGA::print("0");
    if (millis < 10) VGA::print("0");
    VGA::itoa(millis, buf, 10);
    VGA::print(buf);
    VGA::print("] ");
}

void dump() {
    if (line_count == 0) {
        VGA::println("dmesg: kernel log is empty (Log::initialize not called?)");
        return;
    }

    uint32_t start = (line_count == MAX_LINES) ? next_slot : 0;
    for (uint32_t i = 0; i < line_count; i++) {
        Line* line = &lines[(start + i) % MAX_LINES];
        print_ts(line->ms);
        VGA::println(line->text);
    }
}

}

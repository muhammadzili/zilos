#include "kernel/boot.hpp"
#include "utils/ports.hpp"

// CMOS scratch bytes (0x38..0x3F are not used by the RTC itself)
static const uint8_t CM_ATTEMPT   = 0x38;
static const uint8_t CM_ATTEMPT_N = 0x39;
static const uint8_t CM_PANIC     = 0x3A;
static const uint8_t CM_PANIC_N   = 0x3B;
static const uint8_t CM_REASON    = 0x3C; // 2 bytes: packed 2 chars / byte

static char reason_buf[5] = {0, 0, 0, 0, 0};

static uint8_t cmos_read(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static void cmos_write(uint8_t reg, uint8_t value) {
    outb(0x70, reg);
    outb(0x71, value);
}

static bool read_pair(uint8_t reg, uint8_t inv_reg, uint8_t* out) {
    uint8_t v = cmos_read(reg);
    uint8_t n = cmos_read(inv_reg);
    if ((uint8_t)(~v) != n) return false;
    *out = v;
    return true;
}

static void write_pair(uint8_t reg, uint8_t inv_reg, uint8_t value) {
    cmos_write(reg, value);
    cmos_write(inv_reg, (uint8_t)~value);
}

namespace Boot {

static uint32_t g_attempts = 0;
static bool g_safe = false;
static bool g_crashed = false;

void initialize() {
    uint8_t attempts = 0;
    uint8_t panic = 0;

    if (!read_pair(CM_ATTEMPT, CM_ATTEMPT_N, &attempts)) {
        attempts = 0;
        write_pair(CM_ATTEMPT, CM_ATTEMPT_N, 0);
    }
    if (!read_pair(CM_PANIC, CM_PANIC_N, &panic)) {
        panic = 0;
        write_pair(CM_PANIC, CM_PANIC_N, 0);
    }

    g_crashed = (panic == 0x5A);
    g_attempts = attempts + 1;
    if (g_attempts > 0xFF) g_attempts = 0xFF;
    write_pair(CM_ATTEMPT, CM_ATTEMPT_N, (uint8_t)g_attempts);

    // three consecutive failures (panic or no shell) before we give up and
    // boot minimal. A single panic only raises the attempt counter and shows a
    // warning, it does not force safe mode.
    g_safe = (g_attempts > 2);

    // decode the panic reason (2 bytes, 2 chars each)
    uint8_t r0 = cmos_read(CM_REASON);
    uint8_t r1 = cmos_read(CM_REASON + 1);
    uint8_t r2 = cmos_read(CM_REASON + 2);
    uint8_t r3 = cmos_read(CM_REASON + 3);
    reason_buf[0] = (char)r0;
    reason_buf[1] = (char)r1;
    reason_buf[2] = (char)r2;
    reason_buf[3] = (char)r3;
    reason_buf[4] = '\0';
}

uint32_t attempts() { return g_attempts; }
bool safe_mode() { return g_safe; }
bool crashed_last_boot() { return g_crashed; }
const char* last_panic_reason() { return reason_buf; }

void mark_ok() {
    write_pair(CM_ATTEMPT, CM_ATTEMPT_N, 0);
    write_pair(CM_PANIC, CM_PANIC_N, 0);
    g_attempts = 0;
    g_safe = false;
    g_crashed = false;
}

void mark_panic() {
    uint8_t attempts = 0;
    read_pair(CM_ATTEMPT, CM_ATTEMPT_N, &attempts);
    if (attempts < 0xFE) attempts++;
    write_pair(CM_ATTEMPT, CM_ATTEMPT_N, attempts);
    write_pair(CM_PANIC, CM_PANIC_N, 0x5A);
    g_attempts = attempts;   // so the panic screen shows the real number
    g_crashed = true;
}

void set_panic_reason(const char* reason) {
    uint8_t v[4] = {'p', 'a', 'n', 'i'};
    for (int i = 0; i < 4; i++) {
        if (reason && reason[i]) v[i] = (uint8_t)reason[i];
    }
    for (int i = 0; i < 4; i++) cmos_write(CM_REASON + i, v[i]);
}

void reboot() {
    // pulse the reset line on the keyboard controller; if that is missing,
    // fall through to a triple fault by loading a null IDT
    for (int i = 0; i < 100; i++) {
        if ((inb(0x64) & 0x02) == 0) break;
    }
    outb(0x64, 0xFE);

    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) null_idt = {0, 0};
    asm volatile("lidt %0" :: "m"(null_idt));
    asm volatile("int $0x03");

    while (true) {
        asm volatile("hlt");
    }
}

}
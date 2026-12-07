#include "kernel/panic.hpp"
#include "kernel/boot.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/serial/serial.hpp"
#include "fs/vfs.hpp"
#include "utils/ports.hpp"
#include "utils/version.hpp"

namespace Panic {

static PanicHandler custom_handler = 0;

void set_handler(PanicHandler handler) {
    custom_handler = handler;
}

static const char* const EXCEPTIONS[] = {
    "divide error", "debug", "nmi", "breakpoint",
    "overflow", "bound range", "invalid opcode", "device not available",
    "double fault", "coprocessor segment", "invalid tss", "segment not present",
    "stack fault", "general protection", "page fault", "reserved",
    "x87 fpu", "alignment check", "machine check", "simd fpu", "virtualization"
};

const char* exception_name(uint32_t int_no) {
    if (int_no < sizeof(EXCEPTIONS) / sizeof(EXCEPTIONS[0])) return EXCEPTIONS[int_no];
    return "unknown";
}

// --- small helpers ---------------------------------------------------------

static void put_hex_buf(char* buf, int* p, int limit, uint32_t v) {
    const char* hex = "0123456789abcdef";
    for (int i = 7; i >= 0 && *p < limit - 1; i--) {
        buf[(*p)++] = hex[(v >> (i * 4)) & 0xF];
    }
    buf[*p] = '\0';
}

static void put_str_buf(char* buf, int* p, int limit, const char* s) {
    for (int i = 0; s[i] && *p < limit - 1; i++) buf[(*p)++] = s[i];
    buf[*p] = '\0';
}

static void put_dec_buf(char* buf, int* p, int limit, uint32_t v) {
    char tmp[12];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < 11) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n-- > 0 && *p < limit - 1) buf[(*p)++] = tmp[n];
    buf[*p] = '\0';
}

static void row2(const char* l1, uint32_t v1, const char* l2, uint32_t v2) {
    VGA::print("  ");
    VGA::print(l1);
    VGA::print(" 0x");
    VGA::print_hex(v1);
    if (l2) {
        VGA::print("   ");
        VGA::print(l2);
        VGA::print(" 0x");
        VGA::print_hex(v2);
    }
    VGA::println("");
}

static void write_log(const char* msg, registers* r) {
    char buf[1024];
    int p = 0;
    buf[0] = '\0';

    put_str_buf(buf, &p, sizeof(buf), "zilOS panic\nmsg: ");
    put_str_buf(buf, &p, sizeof(buf), msg);
    put_str_buf(buf, &p, sizeof(buf), "\nreason: ");
    put_str_buf(buf, &p, sizeof(buf), exception_name(r ? r->int_no : 0));
    put_str_buf(buf, &p, sizeof(buf), "\neip: 0x");
    put_hex_buf(buf, &p, sizeof(buf), r ? r->eip : 0);
    put_str_buf(buf, &p, sizeof(buf), "\nerr: 0x");
    put_hex_buf(buf, &p, sizeof(buf), r ? r->err_code : 0);
    put_str_buf(buf, &p, sizeof(buf), "\nboot attempt: ");
    put_dec_buf(buf, &p, sizeof(buf), Boot::attempts());
    put_str_buf(buf, &p, sizeof(buf), "\n");

    if (!VFS::get_file("/var/log/panic.log")) {
        VFS::create_file("/var/log/panic.log", false);
    }
    VFS::write_file("/var/log/panic.log", buf);
    VFS::save_to_disk();
}

// interrupts are off in a panic, so poll the 8042 and COM1 directly. The
// timeout is counted in RTC seconds (CMOS keeps ticking with interrupts off).
static uint8_t rtc_seconds() {
    outb(0x70, 0x00);
    uint8_t v = inb(0x71);
    return (uint8_t)((v & 0x0F) + ((v >> 4) * 10));
}

static char wait_key(uint32_t seconds) {
    uint8_t prev = rtc_seconds();
    uint32_t elapsed = 0;

    while (elapsed < seconds) {
        if (Serial::rx_ready()) {
            char c = Serial::read_char();
            if (c == 'r' || c == 'R') return 'r';
            if (c == 'h' || c == 'H') return 'h';
            if (c == '\r' || c == '\n') return 'x';
        }

        if (inb(0x64) & 0x01) {
            uint8_t sc = inb(0x60);
            if (!(sc & 0x80)) {
                if (sc == 0x13) return 'r';
                if (sc == 0x23) return 'h';
                return 'x';
            }
        }

        uint8_t now = rtc_seconds();
        if (now != prev) {
            prev = now;
            elapsed++;
        }
    }
    return 0;
}

static void log_serial(const char* msg, registers* r) {
    Serial::println("");
    Serial::println("=== panic ===");
    Serial::println(msg);
    if (r) {
        Serial::print("int=0x");
        Serial::print_hex(r->int_no);
        Serial::print(" err=0x");
        Serial::print_hex(r->err_code);
        Serial::print(" eip=0x");
        Serial::print_hex(r->eip); Serial::println("");
    }
}

// --- the screen ------------------------------------------------------------

static void screen(const char* msg, registers* r) {
    VGA::clear();

    VGA::set_color(VGA::entry_color(15, 4));
    for (int i = 0; i < 80; i++) VGA::putchar(' ');
    VGA::set_cursor(0, 0);
    VGA::print(" zilOS " ZILOS_VERSION " - kernel stopped");

    VGA::set_color(VGA::entry_color(7, 0));
    VGA::println("");
    VGA::println("");
    VGA::set_color(VGA::entry_color(12, 0));
    VGA::print("  ");
    VGA::println(msg);
    VGA::set_color(VGA::entry_color(7, 0));
    VGA::println("");

    if (!r) {
        VGA::print("  raised at: 0x");
        VGA::print_hex((uint32_t)__builtin_return_address(0));
        VGA::println(" (caller, no trap frame)");
        VGA::println("");
    }

    if (r) {
        VGA::print("  reason   : ");
        VGA::print(exception_name(r->int_no));
        VGA::print("  (vector ");
        char n[8];
        VGA::itoa(r->int_no, n, 10);
        VGA::print(n);
        VGA::println(")");
        VGA::print("  err      : 0x");
        VGA::print_hex(r->err_code);
        VGA::print("   eip 0x");
        VGA::println_hex(r->eip);
        VGA::println("");

        row2("eax", r->eax, "ebx", r->ebx);
        row2("ecx", r->ecx, "edx", r->edx);
        row2("esi", r->esi, "edi", r->edi);
        row2("ebp", r->ebp, "esp", r->esp);
        row2("cs", r->cs, "ds", r->ds);
        row2("eflags", r->eflags, 0, 0);
        VGA::println("");
    }

    uint32_t cr0, cr2, cr3;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    asm volatile("mov %%cr2, %0" : "=r"(cr2));
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    VGA::print("  cr0      : 0x");
    VGA::print_hex(cr0);
    VGA::print("   cr2 0x");
    VGA::print_hex(cr2);
    VGA::print("   cr3 0x");
    VGA::println_hex(cr3);

    VGA::println("");
    VGA::print("  boot     : attempt ");
    char a[8];
    VGA::itoa(Boot::attempts(), a, 10);
    VGA::print(a);
    VGA::println(" of 3 (next failure boots safe mode)");

    VGA::println("  log      : /var/log/panic.log");
    VGA::println("");
    VGA::set_color(VGA::entry_color(14, 0));
    VGA::println("  R reboot    H halt");
    VGA::set_color(VGA::entry_color(7, 0));
    VGA::sync_cursor();
}

[[noreturn]] static void finish(const char* msg, registers* r) {
    asm volatile("cli");

    if (custom_handler) {
        custom_handler(msg, (RegisterState*)r);
    }

    Boot::set_panic_reason(msg);
    Boot::mark_panic();

    log_serial(msg, r);
    write_log(msg, r);
    screen(msg, r);

    if (wait_key(30) == 'r') {
        Boot::reboot();
    }

    while (true) {
        asm volatile("hlt");
    }
}

void halt(const char* msg) {
    finish(msg, 0);
}

void halt(const char* msg, registers* regs) {
    finish(msg, regs);
}

void raise(const char* msg, const char* where) {
    char buf[110];
    int p = 0;
    for (int i = 0; msg && msg[i] && p < 70; i++) buf[p++] = msg[i];
    if (where) {
        buf[p++] = ' ';
        buf[p++] = '@';
        buf[p++] = ' ';
        for (int i = 0; where[i] && p < 108; i++) buf[p++] = where[i];
    }
    buf[p] = '\0';
    finish(buf, 0);
}

void debug(const char* msg) {
    VGA::set_color(VGA::entry_color(14, 0));
    VGA::print("[debug] ");
    VGA::set_color(VGA::entry_color(7, 0));
    VGA::println(msg);
}

}

// called from the Rust panic handler
extern "C" void zilos_kernel_panic(const char* msg, size_t len) {
    char buf[128];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    for (size_t i = 0; i < n; i++) buf[i] = msg[i];
    buf[n] = '\0';
    Panic::halt(buf);
}
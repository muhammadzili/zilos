#include "drivers/serial/serial.hpp"
#include "utils/ports.hpp"

uint16_t Serial::io_port = Serial::COM1;
bool Serial::ready = false;
bool Serial::loopback_passed = false;

// tx_ready: wait for the transmit holding register to drain.
//
// This used to spin 100000 times per character, which showed up as the console
// "hanging" whenever the far end was slow. Now it is a short bounded wait: if
// the FIFO is still full we drop the character instead of stalling the whole
// kernel (a missing glyph in a log beats a frozen OS).
bool Serial::tx_ready() {
    if (inb(io_port + 5) & 0x20) return true;
    for (int i = 0; i < 2000; i++) {
        if (inb(io_port + 5) & 0x20) return true;
    }
    return false;
}

void Serial::initialize(uint16_t port, bool force) {
    io_port = port;

    outb(io_port + 1, 0x00); // no interrupts, we poll fr
    outb(io_port + 3, 0x80); // DLAB on
    outb(io_port + 0, 0x01); // 115200 baud (divisor 1) - snappier web console
    outb(io_port + 1, 0x00);
    outb(io_port + 3, 0x03); // 8N1
    outb(io_port + 2, 0xC7); // FIFO on, clear, 14 byte threshold
    outb(io_port + 4, 0x0B); // IRQs enabled bits off, RTS/DSR set

    // loopback test: send 0xAE and read it back
    outb(io_port + 4, 0x1E);
    outb(io_port + 0, 0xAE);
    loopback_passed = (inb(io_port + 0) == 0xAE);
    outb(io_port + 4, 0x0B);

    ready = true;
    flush_rx();
    (void)force;
}

bool Serial::is_ready() { return ready; }
bool Serial::loopback_ok() { return loopback_passed; }

void Serial::write_char(char c) {
    if (!ready) return;
    if (!tx_ready()) return;
    outb(io_port + 0, (uint8_t)c);
}

void Serial::print(const char* str) {
    if (!ready || !str) return;
    while (*str) write_char(*str++);
}

void Serial::println(const char* str) {
    print(str);
    write_char('\n');
}

void Serial::print_hex(uint32_t val) {
    const char* hex = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        write_char(hex[(val >> (i * 4)) & 0xF]);
    }
}

void Serial::print_dec(uint32_t val) {
    char buf[12];
    int i = 0;
    if (val == 0) { write_char('0'); return; }
    while (val > 0 && i < 11) {
        buf[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i-- > 0) write_char(buf[i]);
}

bool Serial::rx_ready() {
    if (!ready) return false;
    return (inb(io_port + 5) & 0x01) != 0;
}

char Serial::read_char() {
    return (char)inb(io_port + 0);
}

void Serial::flush_rx() {
    int guard = 0;
    while (rx_ready() && guard++ < 512) {
        (void)inb(io_port + 0);
    }
}
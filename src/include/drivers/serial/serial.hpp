#pragma once

#include "utils/types.hpp"

/**
 * @file serial.hpp
 * @brief 16550 UART (COM1) driver
 *
 * Everything VGA prints is mirrored to COM1, so ZilOS can be debugged and
 * smoke tested headless:  qemu-system-i386 -serial stdio ...
 * The shell also exposes it as a real device for the CI boot test.
 */

class Serial {
public:
    static const uint16_t COM1 = 0x3F8;
    static const uint16_t COM2 = 0x2F8;

    static void initialize(uint16_t port = COM1, bool force = false);
    static bool is_ready();

    static void write_char(char c);
    static void print(const char* str);
    static void println(const char* str);
    static void print_hex(uint32_t val);
    static void print_dec(uint32_t val);

    /// loopback self test result (some emulators fail it, we don't gate on it)
    static bool loopback_ok();

private:
    static uint16_t io_port;
    static bool ready;
    static bool loopback_passed;
    static bool tx_ready();
};

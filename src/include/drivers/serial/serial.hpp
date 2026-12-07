#pragma once

#include "utils/types.hpp"

/**
 * @file serial.hpp
 * @brief 16550 UART (COM1) driver
 *
 * TX: everything VGA prints is mirrored here, so the kernel can be debugged or
 * driven headless (qemu -serial stdio, or the web terminal on zilos.lubu.biz.id).
 * RX: characters typed into the serial console are decoded by
 * SerialConsole::poll() and pushed into the keyboard queue.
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

    /// true when a byte is waiting in the receive buffer
    static bool rx_ready();
    /// read one byte (only call when rx_ready())
    static char read_char();
    /// throw away anything pending in the receive buffer
    static void flush_rx();

    /// loopback self test result (some emulators fail it, we don't gate on it)
    static bool loopback_ok();

private:
    static uint16_t io_port;
    static bool ready;
    static bool loopback_passed;
    static bool tx_ready();
};
#pragma once

#include "utils/types.hpp"

/**
 * @file serial_console.hpp
 * @brief turns COM1 input into keyboard events
 *
 * A web terminal (or `qemu -serial stdio`) sends plain bytes and ANSI escape
 * sequences; this decodes them into the same KEY_CODE_* the PS/2 driver
 * produces, so the shell cannot tell the difference between a real keyboard and
 * a browser tab.
 */

namespace SerialConsole {

/// drain the UART receive buffer and push decoded keys into the input queue
void poll();

/// forget any half-received escape sequence (called on attach/reset)
void reset();

/// true when at least one character was injected since boot
bool saw_input();

}
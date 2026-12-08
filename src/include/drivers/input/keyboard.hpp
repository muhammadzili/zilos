#pragma once
#include "utils/types.hpp"

#include "arch/i386/interrupts.hpp"

/**
 * @file keyboard.hpp
 * @brief PS/2 keyboard driver + unified input queue
 *
 * Input from the PS/2 controller and from the serial console both land in the
 * same 64 byte ring buffer, so typing in QEMU's window and typing into the web
 * terminal behave identically. The old driver kept a single `last_char` and
 * simply overwrote it, which dropped keys whenever you typed faster than the
 * shell loop ran.
 */

#define KEY_CODE_UP        ((char)0x80)
#define KEY_CODE_DOWN      ((char)0x81)
#define KEY_CODE_LEFT      ((char)0x82)
#define KEY_CODE_RIGHT     ((char)0x83)
#define KEY_CODE_PAGE_UP   ((char)0x84)
#define KEY_CODE_PAGE_DOWN ((char)0x85)
#define KEY_CODE_TAB       ((char)0x09) // plain tab, the shell uses it for completion
#define KEY_CODE_CTRL_L    ((char)0x86)
#define KEY_CODE_CTRL_C    ((char)0x87)
#define KEY_CODE_ESC       ((char)0x88)
#define KEY_CODE_HOME      ((char)0x89)
#define KEY_CODE_END       ((char)0x8A)
#define KEY_CODE_DELETE    ((char)0x8B)
#define KEY_CODE_CTRL_S    ((char)0x8C)
#define KEY_CODE_CTRL_Q    ((char)0x8D)

class Keyboard {
public:
    static void initialize();
    static void handler(registers* r);

    /// non-blocking fetch, 0 when the queue is empty
    static char get_char();
    /// blocking fetch (hlt until something arrives)
    static char wait_get_char();
    static void wait_for_key();

    /// push a decoded character (used by the serial console)
    static void push_char(char c);
    /// number of characters waiting
    static uint32_t pending();

    /// detected PS/2 scancode set (1 = translated, 2 = native AT)
    static uint8_t set();

    static bool is_shift_pressed;
    static bool is_ctrl_pressed;

private:
    static const uint32_t QUEUE_SIZE = 256;
    static char queue[QUEUE_SIZE];
    static uint32_t q_head;
    static uint32_t q_tail;
    static uint32_t q_count;

    static char scancode_to_ascii(uint8_t scancode);
};
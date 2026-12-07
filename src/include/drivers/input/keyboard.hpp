#pragma once
#include "utils/types.hpp"

#include "arch/i386/interrupts.hpp"

/**
 * @file keyboard.hpp
 * @brief PS/2 keyboard driver
 *
 * Special keys reach the shell as codes >= 0x80 (printable ASCII never gets
 * there), declared here so the shell and the driver cannot drift apart.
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

class Keyboard {
public:
    static void initialize();
    static void handler(registers* r);
    static char get_char();
    static char wait_get_char();
    static void wait_for_key();
    static bool is_shift_pressed;
    static bool is_ctrl_pressed;
private:
    static char scancode_to_ascii(uint8_t scancode);
    static char last_char;
};

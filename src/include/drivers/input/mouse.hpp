#pragma once

#include "utils/types.hpp"
#include "arch/i386/interrupts.hpp"

/**
 * @file mouse.hpp
 * @brief PS/2 aux-port mouse
 *
 * Text mode has no hardware pointer, so the cursor is drawn as one inverse
 * cell and the character underneath is saved/restored. It is off by default
 * (`mouse on` enables it) because it can smear text that is redrawn under it.
 */

class Mouse {
public:
    static bool initialize();
    static void handler(registers* r);

    /// drain the aux port (in case an IRQ was missed) and redraw the pointer
    static void poll();

    static bool present();
    static int x();
    static int y();
    static bool left();
    static bool right();

    /// true once per movement, clears the flag
    static bool consume_moved();

    static void set_pointer(bool on);
    static bool pointer_enabled();

private:
    static const uint32_t MAX_PACKET = 3;

    static bool present_flag;
    static uint8_t packet[MAX_PACKET];
    static uint8_t index;

    static int px;
    static int py;
    static bool btn_left;
    static bool btn_right;
    static bool moved_flag;

    static bool pointer_on;
    static uint16_t saved_cell;
    static int saved_x;
    static int saved_y;

    static void handle_byte(uint8_t byte);
    static void redraw();
};
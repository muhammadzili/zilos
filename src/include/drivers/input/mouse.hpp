#pragma once

#include "utils/types.hpp"
#include "arch/i386/interrupts.hpp"

/**
 * @file mouse.hpp
 * @brief PS/2 aux-port mouse (IntelliMouse aware, survives a lost device)
 *
 * Text mode has no hardware pointer, so the cursor is drawn as one inverse
 * cell and whatever it covers is saved/restored. VGA::putchar tells the driver
 * when a cell changed, otherwise any output would erase the pointer and it
 * would only come back on the next mouse movement.
 */

class Mouse {
public:
    static bool initialize();

    /// full re-init of the controller and the device (`mouse reset`)
    static bool reset();

    static void handler(registers* r);

    /// drain the aux port (in case an IRQ was missed) and redraw the pointer
    static void poll();

    /// called from the timer: revives a device that stopped reporting
    static void tick();

    static bool present();
    static int x();
    static int y();
    static bool left();
    static bool right();

    /// true once per movement, clears the flag
    static bool consume_moved();

    /// true once per left button press (edge, not level), clears the flag
    static bool consume_click();

    /// true once per right button press
    static bool consume_right_click();

    /// drain queued packets and return the freshest position/buttons. the gui
    /// uses this instead of waiting for an interrupt.
    static void refresh();

    static void set_pointer(bool on);
    static bool pointer_enabled();

    /// called by the vga driver after a cell changed at (x, y)
    static void cell_written(int x, int y);

    /// put back the cell under the pointer and stop drawing it (no repaint)
    static void hide();

    /// drop the saved cell (screen cleared / scrolled underneath the pointer)
    static void invalidate();

    /// packets per text cell at speed 1..10 (default 5, ~8 counts)
    static uint32_t speed();
    static void set_speed(uint32_t value);

    /// extended info for `mouse info`
    static uint8_t device_id();      // 0 = plain, 3 = wheel, 4 = 5 button
    static bool silent();            // stopped reporting, `mouse reset` fixes it
    static bool wheel_seen();
    static uint32_t packets();
    static uint32_t resyncs();

private:
    static const uint32_t MAX_PACKET = 4;

    static bool present_flag;
    static uint8_t packet[MAX_PACKET];
    static uint8_t packet_size;
    static uint8_t index;

    static int px;
    static int py;
    // sub-cell remainders: without them a slow mouse never moves at all
    static int rem_x;
    static int rem_y;

    static bool btn_left;
    static bool btn_right;
    static bool click_flag;
    static bool right_click_flag;
    static bool moved_flag;
    static bool wheel_flag;
    static int8_t wheel_delta;

    static bool pointer_on;
    static uint16_t saved_cell;
    static int saved_x;
    static int saved_y;

    static uint8_t dev_id;
    static uint32_t packet_count;
    static uint32_t resync_count;
    static uint32_t idle_ticks;
    static uint32_t revive_attempts;
    static uint32_t cell_div;      // counts per cell, from `speed`
    static bool silent_flag;

    static bool bringup(bool full);
    static void handle_byte(uint8_t byte);
    static void apply_packet();
    static void redraw();
    static bool device_init();
    static bool reporting_on();
};

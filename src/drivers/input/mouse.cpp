#include "drivers/input/mouse.hpp"
#include "drivers/video/vga.hpp"
#include "utils/ports.hpp"
#include "drivers/serial/serial.hpp"

#define MOUSE_TRACE 0

static void trace(const char* what, uint32_t value) {
    (void)what;
    (void)value;
#if MOUSE_TRACE
    if (!Serial::is_ready()) return;
    Serial::print("[mouse] ");
    Serial::print(what);
    const char* hex = "0123456789abcdef";
    Serial::print(" 0x");
    char b[3];
    b[0] = hex[(value >> 4) & 0xF];
    b[1] = hex[value & 0xF];
    b[2] = 0;
    Serial::print(b);
    Serial::print("\n");
#endif
}

// The 8042 sequence below follows the order the i8042 datasheet and the
// linux/SeaBIOS ps2 code use: check the controller, enable the aux port, make
// sure the aux clock is on, set defaults, then probe for the IntelliMouse
// extension. The old driver skipped the probe and the resync, which is why a
// device that lost a byte (or was reset by the hypervisor) stayed dead.

// Simple, but this is what broke every re-init: while we talk to the device
// the irq handler was eating the ack bytes out of port 0x60 before the command
// code could read them, so every revive looked like a dead device.
static volatile bool cmd_phase = false;

static const uint16_t PS2_DATA = 0x60;
static const uint16_t PS2_STATUS = 0x64;
static const uint16_t PS2_CMD = 0x64;

bool Mouse::present_flag = false;
uint8_t Mouse::packet[Mouse::MAX_PACKET] = {0, 0, 0, 0};
uint8_t Mouse::packet_size = 3;
uint8_t Mouse::index = 0;

int Mouse::px = 40;
int Mouse::py = 12;
int Mouse::rem_x = 0;
int Mouse::rem_y = 0;

bool Mouse::btn_left = false;
bool Mouse::btn_right = false;
bool Mouse::click_flag = false;
bool Mouse::right_click_flag = false;
bool Mouse::moved_flag = false;
bool Mouse::wheel_flag = false;
int8_t Mouse::wheel_delta = 0;

bool Mouse::pointer_on = false;
uint16_t Mouse::saved_cell = 0;
int Mouse::saved_x = -1;
int Mouse::saved_y = -1;

uint8_t Mouse::dev_id = 0;
uint32_t Mouse::packet_count = 0;
uint32_t Mouse::resync_count = 0;
uint32_t Mouse::idle_ticks = 0;
uint32_t Mouse::revive_attempts = 0;
uint32_t Mouse::cell_div = 8;   // counts per text cell (speed 5)
bool Mouse::silent_flag = false;

// --- 8042 plumbing ---------------------------------------------------------

static bool wait_input_clear() {
    for (int i = 0; i < 100000; i++) {
        if ((inb(PS2_STATUS) & 0x02) == 0) return true;
    }
    return false;
}

static bool wait_output_full() {
    for (int i = 0; i < 100000; i++) {
        if (inb(PS2_STATUS) & 0x01) return true;
    }
    return false;
}

static void ctrl_cmd(uint8_t cmd) {
    wait_input_clear();
    outb(PS2_CMD, cmd);
}

static void aux_write(uint8_t value) {
    ctrl_cmd(0xD4);          // next byte goes to the aux device
    wait_input_clear();
    outb(PS2_DATA, value);
}

static uint8_t read_byte() {
    if (!wait_output_full()) return 0;
    return inb(PS2_DATA);
}

// returns true when the device ACKed (0xFA). Movement packets can be sitting
// in the queue while we talk to the device, so skip anything that is not an
// ACK/resend instead of treating it as a failure (that is why `mouse reset`
// used to fail on a device that was already streaming).
static bool aux_cmd(uint8_t value) {
    for (int attempt = 0; attempt < 2; attempt++) {
        aux_write(value);

        for (int tries = 0; tries < 8; tries++) {
            uint8_t ack = read_byte();
            if (ack == 0xFA) return true;
            if (ack == 0xFE) break;            // resend requested
            if (ack & 0x08) continue;          // movement packet, drop it
            return false;
        }
    }
    return false;
}

static void flush_input() {
    for (int i = 0; i < 64 && (inb(PS2_STATUS) & 0x01); i++) {
        (void)inb(PS2_DATA);
    }
}

// wait for the 0xFA ack, skipping movement packets that are still queued.
// returns the number of bytes it had to skip, or -1 when no ack showed up.
static int wait_ack() {
    for (int tries = 0; tries < 32; tries++) {
        if (!wait_output_full()) return -1;
        uint8_t b = inb(PS2_DATA);
        if (b == 0xFA) return tries;
        if ((b & 0x08) == 0 && b != 0xFE) return -1;   // not an ack, not a packet
    }
    return -1;
}

// --- device bring-up ------------------------------------------------------

bool Mouse::reporting_on() {
    // re-arming data reporting is the cheapest way to revive a silent device
    bool was = cmd_phase;
    cmd_phase = true;
    flush_input();
    bool ok = aux_cmd(0xF4);
    cmd_phase = was;
    return ok;
}

bool Mouse::device_init() {
    flush_input();
    aux_write(0xF5);       // make sure no stream is running while we configure
    flush_input();
    bool a1 = aux_cmd(0xF6);
    trace("ack f6", a1 ? 0xFA : 0x00);
    if (!a1) return false;   // set defaults: 100 Hz, 8/mm, streaming

    if (!aux_cmd(0xF3)) return false;   // set sample rate
    if (!aux_cmd(100)) return false;

    if (!aux_cmd(0xE8)) return false;   // set resolution
    if (!aux_cmd(2)) return false;      // 4 counts/mm

    // magic knock for the IntelliMouse extension: rates 200, 100, 80 then
    // read the device id. 0x03 = wheel, 0x04 = 5 buttons, otherwise plain.
    dev_id = 0;
    bool probe = aux_cmd(0xF3) && aux_cmd(200) && aux_cmd(0xF3) && aux_cmd(100) &&
                 aux_cmd(0xF3) && aux_cmd(80) && aux_cmd(0xF2);
    trace("probe", probe ? 1 : 0);
    if (probe) {
        uint8_t id = read_byte();
        trace("devid", id);
        if (id == 0x03 || id == 0x04) dev_id = id;
    }

    // a failed probe can leave the device waiting for more commands
    if (dev_id == 0) {
        aux_cmd(0xF6);
        aux_cmd(0xF3);
        aux_cmd(100);
        aux_cmd(0xE8);
        aux_cmd(2);
    }

    packet_size = (dev_id == 0x03 || dev_id == 0x04) ? 4 : 3;
    index = 0;
    bool rep = reporting_on();
    trace("reporting", rep ? 0xFA : 0x00);
    return rep;
}

// tiny settle delay: the 8042 needs a moment after its ports change state
static void settle() {
    for (volatile int i = 0; i < 50000; i++) { }
}

bool Mouse::bringup(bool full) {
    cmd_phase = true;

    present_flag = false;
    silent_flag = false;
    index = 0;
    packet_size = 3;
    if (full) dev_id = 0;      // the revive path keeps the id we already probed
    pointer_on = false;
    saved_x = -1;
    saved_y = -1;
    idle_ticks = 0;
    revive_attempts = 0;

    if (!full) {
        // revive path. Step 1: the device is usually still alive and only
        // stopped reporting (a hypervisor pauses it when it takes the mouse),
        // so re-arming reporting is enough. Step 2: full bring-up.
        for (int attempt = 0; attempt < 3; attempt++) {
            flush_input();
            aux_write(0xF4);
            if (wait_ack() >= 0) {
                packet_size = (dev_id == 0x03 || dev_id == 0x04) ? 4 : 3;
                index = 0;
                present_flag = true;
                cmd_phase = false;
                return true;
            }
            settle();
        }

        for (int attempt = 0; attempt < 2; attempt++) {
            if (device_init()) {
                present_flag = true;
                cmd_phase = false;
                return true;
            }
            flush_input();
            settle();
        }
        cmd_phase = false;
        return false;
    }

    // standard 8042 sequence (same order linux/seabios use): take both ports
    // offline, drain, read the config byte, then put back only the bits we
    // care about. reading the config with keyboard bytes still queued is how
    // you end up writing a scancode back as the config and killing the kbd.
    ctrl_cmd(0xAD);               // disable the keyboard port
    ctrl_cmd(0xA7);               // disable the aux port
    flush_input();

    uint8_t cfg = 0x45;   // sane default: translation on, aux irq on, aux clock on
    for (int attempt = 0; attempt < 4; attempt++) {
        flush_input();
        ctrl_cmd(0x20);
        uint8_t candidate = read_byte();
        trace("config", candidate);
        // a real config byte never has bit 3 set (that bit marks a mouse
        // packet), always has the system flag (bit 2), and never has the
        // keyboard/aux clock-disable bits (4 and 5) set while we are running.
        // Writing 0x77 back (which has bit 5 set) is what killed the aux port.
        if ((candidate & 0x08) == 0 && (candidate & 0x04) != 0 &&
            (candidate & 0x30) == 0) {
            cfg = candidate;
            break;
        }
    }
    cfg |= 0x02;                  // aux interrupt (irq12)
    cfg &= (uint8_t)~0x20;        // aux clock enabled
    // bit 6 (scancode translation) is left as the firmware set it: clearing it
    // makes the keyboard send set 2 codes to a set 1 driver
    ctrl_cmd(0x60);
    wait_input_clear();
    outb(PS2_DATA, cfg);

    ctrl_cmd(0xAE);               // keyboard back on
    ctrl_cmd(0xA8);               // aux back on
    flush_input();

    // stop a stream that may still be running from a previous init
    aux_write(0xF5);
    flush_input();

    settle();

    for (int attempt = 0; attempt < 2; attempt++) {
        if (device_init()) {
            register_interrupt_handler(44, Mouse::handler); // IRQ12
            present_flag = true;
            cmd_phase = false;
            index = 0;
            flush_input();
            return true;
        }
        flush_input();
        settle();
    }
    cmd_phase = false;
    return false;
}

bool Mouse::initialize() { return bringup(true); }

bool Mouse::reset() {
    uint32_t keep_speed = cell_div;
    bool was_pointer = pointer_on;
    bool was_present = present_flag;
    uint8_t keep_id = dev_id;

    bool ok = bringup(false);
    if (!ok) ok = bringup(true);   // last resort: redo the controller too
    if (!ok) {
        // keep what we had: a failed revive must not turn a working device into
        // "mouse: none"
        present_flag = was_present;
        dev_id = keep_id;
        packet_size = (dev_id == 0x03 || dev_id == 0x04) ? 4 : 3;
        silent_flag = true;
        cell_div = keep_speed;
        return false;
    }

    cell_div = keep_speed;
    if (ok) {
        // initialize() cleared the pointer state; put it back
        set_pointer(was_pointer);
        if (was_pointer) redraw();
    }
    return ok;
}

// --- accessors ------------------------------------------------------------

bool Mouse::present() { return present_flag; }
int Mouse::x() { return px; }
int Mouse::y() { return py; }
bool Mouse::left() { return btn_left; }
bool Mouse::right() { return btn_right; }
bool Mouse::pointer_enabled() { return pointer_on; }
uint8_t Mouse::device_id() { return dev_id; }
bool Mouse::wheel_seen() { return dev_id == 0x03 || dev_id == 0x04; }
bool Mouse::silent() { return silent_flag; }
uint32_t Mouse::packets() { return packet_count; }
uint32_t Mouse::resyncs() { return resync_count; }

uint32_t Mouse::speed() {
    return cell_div == 0 ? 10 : (uint32_t)(80 / cell_div);
}

void Mouse::set_speed(uint32_t value) {
    if (value < 1) value = 1;
    if (value > 10) value = 10;
    // speed 10 (default) = 8 counts per cell, speed 1 = 80 counts per cell
    cell_div = 80 / value;
    if (cell_div < 2) cell_div = 2;
}

bool Mouse::consume_moved() {
    bool m = moved_flag;
    moved_flag = false;
    return m;
}

bool Mouse::consume_click() {
    bool c = click_flag;
    click_flag = false;
    return c;
}

bool Mouse::consume_right_click() {
    bool c = right_click_flag;
    right_click_flag = false;
    return c;
}

// the gui polls in its own loop, so drain whatever the controller has queued
// (an interrupt may have been missed while the screen was being redrawn)
void Mouse::refresh() {
    if (present_flag) poll();
}

void Mouse::tick() {
    // only meaningful while the pointer is in use: nobody moving the mouse for
    // ten seconds is normal, and a full re-init from the timer would fail while
    // the keyboard is busy (it used to wipe a working device right at boot)
    if (!present_flag || !pointer_on) {
        idle_ticks = 0;
        revive_attempts = 0;
        return;
    }

    if (idle_ticks < 1000) {   // ~10 s at 100 Hz
        idle_ticks++;
        return;
    }
    idle_ticks = 0;

    if (revive_attempts >= 2) return;   // leave it, `mouse reset` is manual
    revive_attempts++;

    // re-arming data reporting is enough for a device the hypervisor paused
    if (reporting_on()) {
        silent_flag = false;
        resync_count++;
        return;
    }
    silent_flag = true;
}

// --- packet handling ------------------------------------------------------

void Mouse::handle_byte(uint8_t byte) {
    silent_flag = false;
    revive_attempts = 0;

    // byte 0 always has bit 3 set
    if (index == 0 && (byte & 0x08) == 0) {
        resync_count++;
        return;
    }

    packet[index++] = byte;
    idle_ticks = 0;

    if (index < packet_size) return;
    index = 0;

    uint8_t flags = packet[0];
    if (flags & 0xC0) {
        // x/y overflow: the packet is unusable, but the counter rolled
        resync_count++;
        return;
    }

    apply_packet();
}

void Mouse::apply_packet() {
    uint8_t flags = packet[0];

    int dx = (int)packet[1];
    int dy = (int)packet[2];
    if (flags & 0x10) dx -= 256;
    if (flags & 0x20) dy -= 256;

    // edge detect the buttons so the gui can ask "was it just clicked?"
    bool new_left = (flags & 0x01) != 0;
    bool new_right = (flags & 0x02) != 0;
    if (new_left && !btn_left) click_flag = true;
    if (new_right && !btn_right) right_click_flag = true;
    btn_left = new_left;
    btn_right = new_right;

    if (packet_size == 4) {
        int8_t wheel = (int8_t)packet[3];
        if (wheel != 0) {
            wheel_delta = wheel;
            wheel_flag = true;
            if (pointer_on || true) {
                // wheel scrolls the scrollback (4 lines a notch)
                int steps = wheel > 0 ? 4 : -4;
                for (int i = 0; i < 4; i++) {
                    if (steps > 0) VGA::scroll_up();
                    else VGA::scroll_down();
                }
            }
        }
    }

    packet_count++;

    if (dx == 0 && dy == 0) return;

    // accumulate the remainder so a slow mouse still moves (1 count used to
    // be dropped on the floor, which made slow movement feel dead)
    rem_x += dx;
    rem_y -= dy;

    int step_x = rem_x / (int)cell_div;
    int step_y = rem_y / (int)cell_div;
    rem_x -= step_x * (int)cell_div;
    rem_y -= step_y * (int)cell_div;

    if (step_x == 0 && step_y == 0) return;

    px += step_x;
    py += step_y;

    if (px < 0) { px = 0; rem_x = 0; }
    if (px > 79) { px = 79; rem_x = 0; }
    if (py < 0) { py = 0; rem_y = 0; }
    if (py > 24) { py = 24; rem_y = 0; }

    moved_flag = true;
    if (pointer_on) redraw();
}

void Mouse::handler(registers* r) {
    (void)r;

    if (cmd_phase) return;   // leave the bytes for the command code

    int guard = 0;
    while (guard++ < 32) {
        uint8_t status = inb(PS2_STATUS);
        if ((status & 0x01) == 0) break;
        if ((status & 0x20) == 0) {
            // byte belongs to the keyboard, leave it for IRQ1
            break;
        }
        handle_byte(inb(PS2_DATA));
    }
}

void Mouse::poll() {
    if (!present_flag) return;

    int guard = 0;
    while (guard++ < 32) {
        uint8_t status = inb(PS2_STATUS);
        if ((status & 0x21) != 0x21) break; // no data or not aux data
        handle_byte(inb(PS2_DATA));
    }
    if (pointer_on) redraw();
}

// --- pointer drawing ------------------------------------------------------

void Mouse::set_pointer(bool on) {
    if (on && !pointer_on) {
        pointer_on = true;
        saved_x = -1;
        redraw();
    } else if (!on && pointer_on) {
        pointer_on = false;
        if (saved_x >= 0) {
            VGA::poke_cell(saved_x, saved_y, saved_cell);
            saved_x = -1;
        }
    }
}

void Mouse::hide() {
    if (!pointer_on) return;
    if (saved_x >= 0) {
        VGA::poke_cell(saved_x, saved_y, saved_cell);
        saved_x = -1;
    }
}

void Mouse::invalidate() { saved_x = -1; }

void Mouse::cell_written(int x, int y) {
    if (!pointer_on) return;

    // the cell the pointer covers changed: forget the copy we had (it is
    // being overwritten) and repaint so the pointer does not disappear
    if (x == saved_x && y == saved_y) {
        saved_x = -1;
    }
    redraw();
}

void Mouse::redraw() {
    if (!pointer_on) return;

    // irq12 and the shell thread both draw the pointer. without this critical
    // section the shell can read the pointer's own painted cell as the cell it
    // should save, and then "restore" the inverted attribute later, which is
    // exactly the pale trail a fast mouse left behind.
    uint32_t flags;
    asm volatile("pushf\n\tpop %0\n\tcli" : "=r"(flags) : : "memory");

    do {
        // in scrollback there is no live cell to save, so hide instead of smear
        if (VGA::is_scrolled_up()) {
            if (saved_x >= 0) {
                VGA::poke_cell(saved_x, saved_y, saved_cell);
                saved_x = -1;
            }
            break;
        }

        // Already drawn here: peeking again would read our own painted cell,
        // store the inverted attribute as the "saved" one and restore that
        // later, leaving a pale block behind. (poll() and the irq both call
        // this function for the same position.)
        if (saved_x == px && saved_y == py) break;

        if (saved_x >= 0 && (saved_x != px || saved_y != py)) {
            VGA::poke_cell(saved_x, saved_y, saved_cell);
            saved_x = -1;
        }

        saved_x = px;
        saved_y = py;
        saved_cell = VGA::peek_cell(px, py);

        // keep the character under the pointer, swap its colours: an inverted
        // cell reads as a cursor on any background and restores byte-exact
        uint8_t attr = (uint8_t)(saved_cell >> 8);
        uint8_t inverted = (uint8_t)(((attr >> 4) | (attr << 4)) & 0xFF);
        VGA::poke_cell(px, py, (uint16_t)(saved_cell & 0x00FF) | ((uint16_t)inverted << 8));

        wheel_delta = 0;
    } while (0);

    asm volatile("push %0\n\tpopf" :: "r"(flags) : "memory");

    VGA::sync_cursor();
}

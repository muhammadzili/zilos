#include "drivers/input/mouse.hpp"
#include "drivers/video/vga.hpp"
#include "utils/ports.hpp"

static const uint16_t PS2_DATA = 0x60;
static const uint16_t PS2_STATUS = 0x64;
static const uint16_t PS2_CMD = 0x64;

bool Mouse::present_flag = false;
uint8_t Mouse::packet[Mouse::MAX_PACKET] = {0, 0, 0};
uint8_t Mouse::index = 0;

int Mouse::px = 40;
int Mouse::py = 12;
bool Mouse::btn_left = false;
bool Mouse::btn_right = false;
bool Mouse::moved_flag = false;

bool Mouse::pointer_on = false;
uint16_t Mouse::saved_cell = 0;
int Mouse::saved_x = -1;
int Mouse::saved_y = -1;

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

// returns true when the device ACKed (0xFA)
static bool aux_cmd(uint8_t value) {
    aux_write(value);
    uint8_t ack = read_byte();
    return ack == 0xFA;
}

// --- public ----------------------------------------------------------------

bool Mouse::initialize() {
    present_flag = false;
    index = 0;
    pointer_on = false;
    saved_x = -1;
    saved_y = -1;

    // enable the aux port
    ctrl_cmd(0xA8);

    // read the controller config, enable aux IRQ (bit 1), clear aux clock
    // disable (bit 5)
    ctrl_cmd(0x20);
    uint8_t cfg = read_byte();
    cfg |= 0x02;
    cfg &= (uint8_t)~0x20;
    ctrl_cmd(0x60);
    wait_input_clear();
    outb(PS2_DATA, cfg);

    // flush whatever the controller had queued
    for (int i = 0; i < 32 && (inb(PS2_STATUS) & 0x01); i++) {
        (void)inb(PS2_DATA);
    }

    if (!aux_cmd(0xF6)) return false;  // set defaults
    if (!aux_cmd(0xF4)) return false;  // enable data reporting

    register_interrupt_handler(44, Mouse::handler); // IRQ12
    present_flag = true;
    return true;
}

bool Mouse::present() { return present_flag; }
int Mouse::x() { return px; }
int Mouse::y() { return py; }
bool Mouse::left() { return btn_left; }
bool Mouse::right() { return btn_right; }
bool Mouse::pointer_enabled() { return pointer_on; }

bool Mouse::consume_moved() {
    bool m = moved_flag;
    moved_flag = false;
    return m;
}

void Mouse::handle_byte(uint8_t byte) {
    // first byte of a packet must have bit 3 set
    if (index == 0 && (byte & 0x08) == 0) return;

    packet[index++] = byte;
    if (index < MAX_PACKET) return;
    index = 0;

    uint8_t flags = packet[0];
    if (flags & 0xC0) return; // overflow, drop the packet

    int dx = (int)packet[1];
    int dy = (int)packet[2];
    if (flags & 0x10) dx -= 256;
    if (flags & 0x20) dy -= 256;

    btn_left = (flags & 0x01) != 0;
    btn_right = (flags & 0x02) != 0;

    if (dx == 0 && dy == 0) return;

    // 8 counts per text cell feels about right for a 80x25 screen
    px += dx / 8;
    py -= dy / 8;

    if (px < 0) px = 0;
    if (px > 79) px = 79;
    if (py < 0) py = 0;
    if (py > 24) py = 24;

    moved_flag = true;
    if (pointer_on) redraw();
}

void Mouse::handler(registers* r) {
    (void)r;

    int guard = 0;
    while (guard++ < 16) {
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
    while (guard++ < 16) {
        uint8_t status = inb(PS2_STATUS);
        if ((status & 0x21) != 0x21) break; // no data or not aux data
        handle_byte(inb(PS2_DATA));
    }
    if (pointer_on) redraw();
}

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

void Mouse::redraw() {
    if (!pointer_on) return;

    // restore whatever we covered last time
    if (saved_x >= 0) {
        VGA::poke_cell(saved_x, saved_y, saved_cell);
    }

    if (VGA::is_scrolled_up()) {
        saved_x = -1;
        return;
    }

    saved_x = px;
    saved_y = py;
    saved_cell = VGA::peek_cell(px, py);

    // CP437 0xDB is a full block; draw it inverse so it reads as a pointer
    uint16_t cell = (uint16_t)0xDB | (uint16_t)(VGA::entry_color(0, 15) << 8);
    VGA::poke_cell(px, py, cell);
    VGA::sync_cursor();
}
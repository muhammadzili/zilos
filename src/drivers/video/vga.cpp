#include "drivers/video/vga.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/serial/serial.hpp"
#include "utils/ports.hpp"

// static members init
size_t VGA::row = 0;
size_t VGA::column = 0;
uint8_t VGA::color = 0;
uint16_t* VGA::buffer = nullptr;
uint16_t VGA::crtc = 0x3D4;
uint32_t VGA::vid_base = 0xB8000;

// scrollback: a ring of single lines (200 * 80 * 2 = 32 KB total).
// The old version stored 100 whole screens and shifted 400 KB on every
// scrolled line, which is what made long output feel like it was hanging.
uint16_t VGA::history[SCROLLBACK_LINES][VGA_WIDTH] = {0};
size_t VGA::history_head = 0;
size_t VGA::history_count = 0;
size_t VGA::scroll_offset = 0;
bool VGA::in_scrollback = false;

// saved screen when scrolled up
uint16_t VGA::saved_screen[VGA_HEIGHT][VGA_WIDTH] = {0};
size_t VGA::saved_row = 0;
size_t VGA::saved_column = 0;

// init vga
void VGA::initialize() {
    row = 0;
    column = 0;
    color = entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);

    // pick the CRTC/framebuffer the BIOS actually left us in. Equipment word
    // bits 4-5 == 11b means MDA/HGC (mono, 0xB0000), everything else is
    // colour VGA/EGA (0xB8000).
    uint16_t equipment = 0;
    asm volatile("movw 0x0410, %0" : "=r"(equipment));
    if ((equipment & 0x30) == 0x30) {
        crtc = 0x3B4;
        vid_base = 0xB0000;
    } else {
        crtc = 0x3D4;
        vid_base = 0xB8000;
    }
    buffer = (uint16_t*) vid_base;
    history_head = 0;
    history_count = 0;
    scroll_offset = 0;
    in_scrollback = false;
    saved_row = 0;
    saved_column = 0;
    clear();
    enable_cursor(14, 15);
}

// clear screen
void VGA::clear() {
    // one stosw for the whole screen instead of 2000 bounds-checked writes
    uint16_t blank = (uint16_t)(' ' | (color << 8));
    uint32_t dst = vid_base;
    uint32_t words = (uint32_t)(VGA_WIDTH * VGA_HEIGHT);
    asm volatile("cld; rep stosw" : "+D"(dst), "+c"(words) : "a"(blank) : "memory");
    row = 0;
    column = 0;
    scroll_offset = 0;
    in_scrollback = false;
    Mouse::invalidate();
    update_cursor(0, 0);

    // marker in the serial log so a clear isn't just a random gap when
    // debugging headless (qemu -serial stdio)
    if (Serial::is_ready()) {
        Serial::print("\n----- [screen clear] -----\n");
    }
}

void VGA::set_color(uint8_t new_color) {
    color = new_color;
}

uint8_t VGA::entry_color(uint8_t fg, uint8_t bg) {
    return fg | (bg << 4);
}

// scroll: push the top line into history and shift the screen up one row
void VGA::scroll() {
    if (in_scrollback) {
        scroll_to_bottom();
    }

    // put the pointer's cell back before the rows move: restoring after the
    // shift paints the saved character at the wrong place, which is what left
    // the trail of pale blocks behind a fast mouse in the browser
    Mouse::hide();

    // remember the line that is about to leave the screen
    for (size_t x = 0; x < VGA_WIDTH; x++) {
        history[history_head][x] = buffer[x];
    }
    history_head = (history_head + 1) % SCROLLBACK_LINES;
    if (history_count < SCROLLBACK_LINES) history_count++;

    // move rows 1..H-1 to 0..H-2 with one rep movsw: the old nested loop did
    // 1920 loads+stores with a multiply per cell
    uint32_t dst = vid_base;
    uint32_t src = vid_base + VGA_WIDTH * 2;
    uint32_t words = (uint32_t)((VGA_HEIGHT - 1) * VGA_WIDTH);
    asm volatile("cld; rep movsw"
                 : "+D"(dst), "+S"(src), "+c"(words)
                 :
                 : "memory");

    // blank the new bottom row
    uint16_t blank = (uint16_t)(' ' | (color << 8));
    dst = vid_base + (uint32_t)((VGA_HEIGHT - 1) * VGA_WIDTH * 2);
    words = (uint32_t)VGA_WIDTH;
    asm volatile("cld; rep stosw" : "+D"(dst), "+c"(words) : "a"(blank) : "memory");

    row = VGA_HEIGHT - 1;
    if (column > VGA_WIDTH) column = 0;

    // every cell moved up one row, so the copy under the pointer is stale
    Mouse::invalidate();
    if (Mouse::pointer_enabled()) Mouse::poll();
}

void VGA::scroll_to_bottom() {
    if (!in_scrollback) return;

    in_scrollback = false;
    scroll_offset = 0;

    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            buffer[y * VGA_WIDTH + x] = saved_screen[y][x];
        }
    }
    row = saved_row;
    column = saved_column;
    update_cursor(column, row);
}

void VGA::scroll_up() {
    if (history_count == 0) return;

    if (!in_scrollback) {
        for (size_t y = 0; y < VGA_HEIGHT; y++) {
            for (size_t x = 0; x < VGA_WIDTH; x++) {
                saved_screen[y][x] = buffer[y * VGA_WIDTH + x];
            }
        }
        saved_row = row;
        saved_column = column;
        in_scrollback = true;
        scroll_offset = 0;
    }

    if (scroll_offset < history_count) {
        scroll_offset++;
        render_scrollback();
    }
}

void VGA::scroll_down() {
    if (!in_scrollback) return;

    if (scroll_offset > 0) {
        scroll_offset--;
    }

    if (scroll_offset == 0) {
        scroll_to_bottom();
    } else {
        render_scrollback();
    }
}

void VGA::scroll_page_up() {
    if (history_count == 0) return;

    if (!in_scrollback) {
        for (size_t y = 0; y < VGA_HEIGHT; y++) {
            for (size_t x = 0; x < VGA_WIDTH; x++) {
                saved_screen[y][x] = buffer[y * VGA_WIDTH + x];
            }
        }
        saved_row = row;
        saved_column = column;
        in_scrollback = true;
        scroll_offset = 0;
    }

    scroll_offset += VGA_HEIGHT - 1;
    if (scroll_offset > history_count) scroll_offset = history_count;
    render_scrollback();
}

void VGA::scroll_page_down() {
    if (!in_scrollback) return;

    if (scroll_offset > VGA_HEIGHT - 1) {
        scroll_offset -= VGA_HEIGHT - 1;
        render_scrollback();
    } else {
        scroll_to_bottom();
    }
}

// render_scrollback: draw the viewport ending `scroll_offset` lines above the
// live screen. Logical line space is [history..., current screen...].
void VGA::render_scrollback() {
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        long logical = (long)history_count - (long)scroll_offset + (long)y;

        for (size_t x = 0; x < VGA_WIDTH; x++) {
            uint16_t cell;

            if (logical < 0) {
                cell = ' ' | (color << 8);
            } else if ((size_t)logical < history_count) {
                size_t slot = (history_head + SCROLLBACK_LINES - history_count + (size_t)logical)
                              % SCROLLBACK_LINES;
                cell = history[slot][x];
            } else {
                size_t live_row = (size_t)logical - history_count;
                cell = (live_row < VGA_HEIGHT)
                         ? buffer[live_row * VGA_WIDTH + x]
                         : (' ' | (color << 8));
            }

            buffer[y * VGA_WIDTH + x] = cell;
        }
    }

    update_cursor(0, VGA_HEIGHT - 1);
}

bool VGA::is_scrolled_up() {
    return in_scrollback && scroll_offset > 0;
}

// putchar
void VGA::putchar(char c) {
    // mirror everything to COM1 so the kernel can be watched headless. a
    // backspace is sent as the three-byte erase sequence, otherwise terminals
    // leave the deleted character on screen
    if (c == '\b' && Serial::is_ready()) {
        Serial::print("\b \b");
    } else {
        Serial::write_char(c);
    }

    if (in_scrollback && c != 0) {
        scroll_to_bottom();
    }

    if (c == '\n') {
        column = 0;
        if (++row == VGA_HEIGHT) {
            scroll();
        }
    } else if (c == '\r') {
        column = 0;
    } else if (c == '\b') {
        if (column > 0) {
            column--;
            buffer[row * VGA_WIDTH + column] = ' ' | (color << 8);
            Mouse::cell_written((int)column, (int)row);
        } else if (row > 0) {
            row--;
            column = VGA_WIDTH - 1;
            buffer[row * VGA_WIDTH + column] = ' ' | (color << 8);
            Mouse::cell_written((int)column, (int)row);
        }
    } else if (c == '\t') {
        // 4 column tab stops, so `ls`-style output lines up
        size_t stop = (column + 4) & ~(size_t)3;
        while (column < stop && column < VGA_WIDTH) {
            buffer[row * VGA_WIDTH + column] = ' ' | (color << 8);
            Mouse::cell_written((int)column, (int)row);
            column++;
        }
    } else {
        buffer[row * VGA_WIDTH + column] = c | (color << 8);
        Mouse::cell_written((int)column, (int)row);
        if (++column == VGA_WIDTH) {
            column = 0;
            if (++row == VGA_HEIGHT) {
                scroll();
            }
        }
    }

    // the hardware cursor is synced by print()/println() instead of on every
    // single character: 4 port writes per char was a measurable drag while
    // redrawing a full screen
}

void VGA::sync_cursor() {
    update_cursor(column, row);
}

void VGA::print(const char* str) {
    while (*str) {
        putchar(*str++);
    }
    sync_cursor();
}

void VGA::println(const char* str) {
    while (*str) {
        putchar(*str++);
    }
    putchar('\n');
    sync_cursor();
}

void VGA::print_hex(uint32_t val) {
    const char* hex = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        putchar(hex[(val >> (i * 4)) & 0xF]);
    }
}

void VGA::println_hex(uint32_t val) {
    print_hex(val);
    putchar('\n');
    sync_cursor();
}

uint16_t VGA::peek_cell(int x, int y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= (int)VGA_WIDTH) x = VGA_WIDTH - 1;
    if (y >= (int)VGA_HEIGHT) y = VGA_HEIGHT - 1;
    return buffer[y * VGA_WIDTH + x];
}

void VGA::poke_cell(int x, int y, uint16_t cell) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= (int)VGA_WIDTH) x = VGA_WIDTH - 1;
    if (y >= (int)VGA_HEIGHT) y = VGA_HEIGHT - 1;
    buffer[y * VGA_WIDTH + x] = cell;
}

const char* VGA::video_kind() {
    return (crtc == 0x3B4) ? "mda 80x25 mono" : "vga 80x25 color";
}

uint32_t VGA::video_base() { return vid_base; }

void VGA::set_cursor(int x, int y) {
    column = x;
    row = y;
    update_cursor(x, y);
}

void VGA::enable_cursor(uint8_t cursor_start, uint8_t cursor_end) {
    outb(crtc, 0x0A);
    outb(crtc + 1, (inb(crtc + 1) & 0xC0) | cursor_start);
    outb(crtc, 0x0B);
    outb(crtc + 1, (inb(crtc + 1) & 0xE0) | cursor_end);
}

void VGA::show_cursor() { enable_cursor(14, 15); }

void VGA::disable_cursor() {
    outb(crtc, 0x0A);
    outb(crtc + 1, 0x20);
}

void VGA::update_cursor(int x, int y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= (int)VGA_WIDTH) x = VGA_WIDTH - 1;
    if (y >= (int)VGA_HEIGHT) y = VGA_HEIGHT - 1;

    uint16_t pos = (uint16_t)(y * VGA_WIDTH + x);
    outb(crtc, 0x0F);
    outb(crtc + 1, (uint8_t) (pos & 0xFF));
    outb(crtc, 0x0E);
    outb(crtc + 1, (uint8_t) ((pos >> 8) & 0xFF));
}

void VGA::itoa(size_t val, char* buf, int base) {
    char* p = buf;
    char* p1 = buf;
    char tmp;
    size_t tv;
    if (val == 0) {
        *p++ = '0';
        *p = '\0';
        return;
    }
    do {
        tv = val;
        val /= base;
        *p++ = "0123456789abcdef"[tv - val * base];
    } while (val);
    *p-- = '\0';
    while (p1 < p) {
        tmp = *p;
        *p-- = *p1;
        *p1++ = tmp;
    }
}
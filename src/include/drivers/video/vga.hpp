#pragma once

#include "utils/types.hpp"

class VGA {
public:
    static const size_t VGA_WIDTH = 80;
    static const size_t VGA_HEIGHT = 25;
    static const size_t SCROLLBACK_LINES = 200;

    static void initialize();
    static void clear();
    static void set_color(uint8_t color);
    static uint8_t entry_color(uint8_t fg, uint8_t bg);

    static void putchar(char c);
    static void print(const char* str);
    static void println(const char* str);
    static void print_hex(uint32_t val);
    static void println_hex(uint32_t val);
    static void itoa(size_t val, char* buf, int base);

    static void scroll_up();
    static void scroll_down();
    static bool is_scrolled_up();
    static void scroll_to_bottom();
    static void scroll_page_up();
    static void scroll_page_down();

    static void set_cursor(int x, int y);
    static void sync_cursor();
    static size_t get_row() { return row; }
    static size_t get_column() { return column; }

    /// raw cell access (the mouse pointer saves/restores what it covers)
    static uint16_t peek_cell(int x, int y);
    static void poke_cell(int x, int y, uint16_t cell);

    /// detected text mode: "vga 80x25 color" / "mda 80x25 mono"
    static const char* video_kind();
    static uint32_t video_base();
    static void disable_cursor();
    /// the normal text cursor (scanlines 14..15), used when leaving a gui
    static void show_cursor();
    static void enable_cursor(uint8_t cursor_start, uint8_t cursor_end);
    static void update_cursor(int x, int y);

private:
    static size_t row;
    static size_t column;
    static uint16_t crtc;          // 0x3D4 (VGA/EGA) or 0x3B4 (MDA)
    static uint32_t vid_base;      // 0xB8000 or 0xB0000
    static uint8_t color;
    static uint16_t* buffer;

    // line ring: only whole lines that scrolled off the top are kept, so
    // scrolling is O(80) plus one screen shift instead of copying the whole
    // history (the old 100-screen buffer shifted 400 KB per scrolled line)
    static uint16_t history[SCROLLBACK_LINES][VGA_WIDTH];
    static size_t history_head;   // next write slot
    static size_t history_count;  // valid lines (<= SCROLLBACK_LINES)
    static size_t scroll_offset;  // lines scrolled up from the bottom
    static bool in_scrollback;

    static uint16_t saved_screen[VGA_HEIGHT][VGA_WIDTH];
    static size_t saved_row;
    static size_t saved_column;

    static void scroll();
    static void render_scrollback();
};

enum VGA_COLOR {
    VGA_COLOR_BLACK         = 0,
    VGA_COLOR_BLUE          = 1,
    VGA_COLOR_GREEN         = 2,
    VGA_COLOR_CYAN          = 3,
    VGA_COLOR_RED           = 4,
    VGA_COLOR_MAGENTA       = 5,
    VGA_COLOR_BROWN         = 6,
    VGA_COLOR_LIGHT_GREY    = 7,
    VGA_COLOR_DARK_GREY     = 8,
    VGA_COLOR_LIGHT_BLUE    = 9,
    VGA_COLOR_LIGHT_GREEN   = 10,
    VGA_COLOR_LIGHT_CYAN    = 11,
    VGA_COLOR_LIGHT_RED     = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_LIGHT_BROWN   = 14,
    VGA_COLOR_WHITE         = 15,
};
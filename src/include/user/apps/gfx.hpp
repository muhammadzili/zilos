#pragma once
#include "utils/types.hpp"

/// Small text mode gui toolkit: windows with borders and a shadow, buttons,
/// checkboxes, progress bars, icon tiles and a taskbar. Everything is drawn
/// into the vga text buffer and tells the mouse driver when a cell changed so
/// the pointer keeps working on top of it.
namespace Gfx {

enum Color {
    BLK = 0, BLU = 1, GRN = 2, CYN = 3, RED = 4, MAG = 5, BRN = 6, LGR = 7,
    DGR = 8, LBL = 9, LGN = 10, LCY = 11, LRD = 12, LMG = 13, YEL = 14, WHT = 15,
};

const int W = 80;
const int H = 25;

uint8_t col(uint8_t fg, uint8_t bg);
void put(int x, int y, uint16_t cell);
void draw(int x, int y, char c, uint8_t color);
void text(int x, int y, const char* s, uint8_t color);
void text_n(int x, int y, const char* s, int n, uint8_t color);
void fill(int x, int y, int w, int h, uint8_t color);
void clear(uint8_t color);
void center(int x, int y, int w, const char* s, uint8_t color);

void frame(int x, int y, int w, int h, const char* title, bool active);

/// window chrome: frame + title + a close box in the top right corner.
/// close_x/close_y receive the cell of that box (for hit testing).
void window(int x, int y, int w, int h, const char* title, bool active,
            int* close_x, int* close_y);

/// pulldown list; `sel` is highlighted, returns the height used
int dropdown(int x, int y, int w, const char** items, int count, int sel);

/// transient message in the bottom right (a notification)
void toast(const char* text);
void shadow(int x, int y, int w, int h);

/// [ label ] with a highlight when `active`
void button(int x, int y, const char* label, bool active);
/// the width a button needs, so callers can lay them out
int button_width(const char* label);
bool hit(int x, int y, int w, int h, int px, int py);

void checkbox(int x, int y, const char* label, bool checked, bool active);
/// [#####.....] 42%
void progress(int x, int y, int w, int percent, uint8_t color);

/// a 3x2 icon tile with its label underneath, highlighted when selected
void icon(int x, int y, const char* glyph, const char* label, uint8_t tint,
          bool selected);
void taskbar(const char* left, const char* middle, const char* right);

}   // namespace Gfx

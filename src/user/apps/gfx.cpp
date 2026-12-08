#include "user/apps/gfx.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/mouse.hpp"

// CP437 pieces
static const char TL = (char)0xC9, TR = (char)0xBB, BL = (char)0xC8, BR = (char)0xBC;
static const char HZ = (char)0xCD, VT = (char)0xBA;
static const char SH = (char)0xB0;   // light shade, for shadows
static const char FULL = (char)0xDB;
static const char MED = (char)0xB1;

namespace Gfx {

uint8_t col(uint8_t fg, uint8_t bg) { return VGA::entry_color(fg, bg); }

void put(int x, int y, uint16_t cell) {
    if (x < 0 || x >= W || y < 0 || y >= H) return;
    VGA::poke_cell(x, y, cell);
    // keep the pointer's saved copy honest when we overwrite its cell
    Mouse::cell_written(x, y);
}

void draw(int x, int y, char c, uint8_t color) {
    put(x, y, (uint16_t)(uint8_t)c | ((uint16_t)color << 8));
}

void text(int x, int y, const char* s, uint8_t color) {
    for (int i = 0; s[i] && x + i < W; i++) draw(x + i, y, s[i], color);
}

void text_n(int x, int y, const char* s, int n, uint8_t color) {
    for (int i = 0; i < n && s[i] && x + i < W; i++) draw(x + i, y, s[i], color);
}

void fill(int x, int y, int w, int h, uint8_t color) {
    uint16_t cell = (uint16_t)' ' | ((uint16_t)color << 8);
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) put(x + i, y + j, cell);
    }
}

void clear(uint8_t color) { fill(0, 0, W, H, color); }

static int slen(const char* s) { int n = 0; while (s[n]) n++; return n; }

void center(int x, int y, int w, const char* s, uint8_t color) {
    int n = slen(s);
    int at = x + (w - n) / 2;
    if (at < x) at = x;
    text(at, y, s, color);
}

void shadow(int x, int y, int w, int h) {
    // one column right of the window and one row below, like a drop shadow
    for (int j = 1; j <= h; j++) {
        put(x + w, y + j, (uint16_t)(uint8_t)SH | ((uint16_t)col(BLK, DGR) << 8));
    }
    for (int i = 1; i <= w + 1; i++) {
        put(x + i, y + h + 1, (uint16_t)(uint8_t)SH | ((uint16_t)col(BLK, DGR) << 8));
    }
}

void frame(int x, int y, int w, int h, const char* title, bool active) {
    if (w < 4 || h < 3) return;

    uint8_t bg = active ? BLU : DGR;
    uint8_t border = col(WHT, bg);
    uint8_t body = col(LGR, BLK);

    fill(x + 1, y + 1, w - 2, h - 2, body);

    // borders
    for (int i = 1; i < w - 1; i++) {
        put(x + i, y, (uint16_t)(uint8_t)HZ | ((uint16_t)border << 8));
        put(x + i, y + h - 1, (uint16_t)(uint8_t)HZ | ((uint16_t)border << 8));
    }
    for (int j = 1; j < h - 1; j++) {
        put(x, y + j, (uint16_t)(uint8_t)VT | ((uint16_t)border << 8));
        put(x + w - 1, y + j, (uint16_t)(uint8_t)VT | ((uint16_t)border << 8));
    }
    draw(x, y, TL, border);
    draw(x + w - 1, y, TR, border);
    draw(x, y + h - 1, BL, border);
    draw(x + w - 1, y + h - 1, BR, border);

    // title bar
    uint8_t tb = col(active ? WHT : LGR, bg);
    for (int i = 1; i < w - 1; i++) draw(x + i, y, ' ', tb);
    if (title && title[0]) {
        text(x + 2, y, " ", tb);
        text(x + 3, y, title, tb);
    }
}

void window(int x, int y, int w, int h, const char* title, bool active,
            int* close_x, int* close_y) {
    shadow(x, y, w, h);
    frame(x, y, w, h, title, active);

    // close box, like every window manager has
    if (close_x) *close_x = x + w - 4;
    if (close_y) *close_y = y;
    uint8_t c = col(active ? BLK : DGR, active ? RED : DGR);
    if (w > 8) {
        draw(x + w - 5, y, '[', c);
        draw(x + w - 4, y, 'x', c);
        draw(x + w - 3, y, ']', c);
    }
}

int dropdown(int x, int y, int w, const char** items, int count, int sel) {
    if (count <= 0) return 0;
    shadow(x, y, w, count + 2);
    for (int j = 0; j <= count + 1; j++) {
        for (int i = 0; i < w; i++) {
            uint8_t c = col(LGR, DGR);
            put(x + i, y + j, (uint16_t)' ' | ((uint16_t)c << 8));
        }
    }
    // border
    uint8_t b = col(WHT, DGR);
    for (int i = 1; i < w - 1; i++) {
        put(x + i, y, (uint16_t)(uint8_t)HZ | ((uint16_t)b << 8));
        put(x + i, y + count + 1, (uint16_t)(uint8_t)HZ | ((uint16_t)b << 8));
    }
    for (int j = 1; j <= count; j++) {
        put(x, y + j, (uint16_t)(uint8_t)VT | ((uint16_t)b << 8));
        put(x + w - 1, y + j, (uint16_t)(uint8_t)VT | ((uint16_t)b << 8));
    }
    draw(x, y, TL, b);
    draw(x + w - 1, y, TR, b);
    draw(x, y + count + 1, BL, b);
    draw(x + w - 1, y + count + 1, BR, b);

    for (int i = 0; i < count; i++) {
        bool active = (i == sel);
        uint8_t c = active ? col(BLK, CYN) : col(LGR, DGR);
        if (active) {
            for (int k = 1; k < w - 1; k++) put(x + k, y + 1 + i, (uint16_t)' ' | ((uint16_t)c << 8));
        }
        text(x + 2, y + 1 + i, items[i], c);
    }
    return count + 2;
}

void toast(const char* message) {
    int n = slen(message) + 4;
    int x = W - n - 2;
    int y = H - 3;
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < n; i++) {
            uint8_t c = col(BLK, YEL);
            put(x + i, y + j, (uint16_t)' ' | ((uint16_t)c << 8));
        }
    }
    uint8_t c = col(BLK, YEL);
    for (int i = 1; i < n - 1; i++) {
        draw(x + i, y, HZ, c);
        draw(x + i, y + 2, HZ, c);
    }
    for (int j = 1; j <= 1; j++) {
        draw(x, y + j, VT, c);
        draw(x + n - 1, y + j, VT, c);
    }
    draw(x, y, TL, c);
    draw(x + n - 1, y, TR, c);
    draw(x, y + 2, BL, c);
    draw(x + n - 1, y + 2, BR, c);
    text(x + 2, y + 1, message, c);
}

int button_width(const char* label) { return slen(label) + 4; }

void button(int x, int y, const char* label, bool active) {
    uint8_t c = active ? col(BLK, CYN) : col(LGR, DGR);
    int w = button_width(label);
    draw(x, y, '[', c);
    draw(x + 1, y, ' ', c);
    text(x + 2, y, label, c);
    draw(x + 2 + slen(label), y, ' ', c);
    draw(x + w - 1, y, ']', c);
}

bool hit(int x, int y, int w, int h, int px, int py) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

void checkbox(int x, int y, const char* label, bool checked, bool active) {
    uint8_t c = active ? col(BLK, CYN) : col(LGR, BLK);
    draw(x, y, '[', c);
    draw(x + 1, y, checked ? 'x' : ' ', c);
    draw(x + 2, y, ']', c);
    text(x + 4, y, label, c);
}

void progress(int x, int y, int w, int percent, uint8_t color) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    uint8_t c = col(color, BLK);
    draw(x, y, '[', c);
    int inner = w - 2;
    int filled = (inner * percent) / 100;
    for (int i = 0; i < inner; i++) {
        draw(x + 1 + i, y, i < filled ? FULL : MED, i < filled ? c : col(DGR, BLK));
    }
    draw(x + w - 1, y, ']', c);
}

void icon(int x, int y, const char* glyph, const char* label, uint8_t tint,
          bool selected) {
    uint8_t bg = selected ? col(WHT, BLU) : col(WHT, DGR);
    int gw = slen(glyph);

    // tile: 3 cells wide, 2 tall
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 3; i++) draw(x + i, y + j, ' ', bg);
    }
    int gx = x + (3 - gw) / 2;
    if (gx < x) gx = x;
    for (int i = 0; glyph[i] && gx + i < x + 3; i++) {
        draw(gx + i, y, glyph[i], col(tint, bg >> 4));
    }

    uint8_t lc = selected ? col(BLK, CYN) : col(LGR, BLK);
    int n = slen(label);
    int lx = x + (3 - n) / 2;
    if (lx < 0) lx = 0;
    text_n(lx, y + 2, label, n, lc);
}

void taskbar(const char* left, const char* middle, const char* right) {
    uint8_t c = col(BLK, LGR);
    fill(0, H - 1, W, 1, c);
    text(1, H - 1, left ? left : "", c);
    if (middle && middle[0]) center(0, H - 1, W, middle, c);
    if (right && right[0]) {
        int n = slen(right);
        text(W - 2 - n, H - 1, right, c);
    }
}

}   // namespace Gfx

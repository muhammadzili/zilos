#include "user/apps/editor.hpp"
#include "utils/types.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "fs/vfs.hpp"
#include "net/netutils.hpp"

// A small full screen editor. No version banner, no "pro": the header shows the
// file name, a modified marker and line:col; the footer shows the keys. esc
// saves and exits, ctrl+s saves in place, ctrl+q quits without writing.

#define EDIT_MEM ((uint16_t*)0xB8000)

static const int ROWS = 23;          // text area, screen rows 1..23
static const int COLS = 80;

static char grid[ROWS][COLS];
static int cur_x = 0;
static int cur_y = 0;
static bool modified = false;
static char g_name[40];

static void put(int x, int y, char c, uint8_t color) {
    if (x < 0 || x >= COLS || y < 0 || y > 24) return;
    EDIT_MEM[y * COLS + x] = (uint16_t)(uint8_t)c | ((uint16_t)color << 8);
}

static void fill(int y, uint8_t color) {
    for (int x = 0; x < COLS; x++) put(x, y, ' ', color);
}

static void draw_number(int* col, int value, uint8_t color) {
    char b[12];
    VGA::itoa((size_t)value, b, 10);
    for (int i = 0; b[i] && *col < COLS; i++) put((*col)++, 0, b[i], color);
}

static void draw(void) {
    uint8_t bar = VGA::entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY);
    uint8_t text = VGA::entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    // header
    fill(0, bar);
    for (int i = 0; g_name[i] && i < 40; i++) put(1 + i, 0, g_name[i], bar);
    int len = 0;
    while (g_name[len]) len++;
    if (modified) put(2 + len, 0, '*', bar);

    int col = 62;
    const char* lc = "line ";
    for (int i = 0; lc[i] && col < COLS; i++) put(col++, 0, lc[i], bar);
    draw_number(&col, cur_y + 1, bar);
    put(col++, 0, ' ', bar);
    put(col++, 0, 'c', bar);
    draw_number(&col, cur_x + 1, bar);

    // text
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) put(x, y + 1, grid[y][x], text);
    }

    // footer
    fill(24, bar);
    const char* help = "esc save+quit   ctrl+s save   ctrl+q quit   del/backspace erase";
    for (int i = 0; help[i] && 1 + i < COLS; i++) put(1 + i, 24, help[i], bar);
}

static void sync_cursor(void) {
    VGA::set_cursor(cur_x, cur_y + 1);
    VGA::sync_cursor();
}

static void save(void) {
    char out[MAX_FILESIZE];
    net_memset(out, 0, MAX_FILESIZE);
    size_t p = 0;

    for (int y = 0; y < ROWS && p < MAX_FILESIZE - 2; y++) {
        int last = -1;
        for (int x = 0; x < COLS; x++) {
            if (grid[y][x] && grid[y][x] != ' ') last = x;
        }
        for (int x = 0; x <= last && p < MAX_FILESIZE - 2; x++) {
            out[p++] = grid[y][x] ? grid[y][x] : ' ';
        }
        out[p++] = '\n';
    }

    if (!VFS::get_file(g_name)) VFS::create_file(g_name, false);
    VFS::write_file(g_name, out);
    VFS::save_to_disk();
    modified = false;
}

static void shift_left(int y, int from) {
    for (int x = from; x < COLS - 1; x++) grid[y][x] = grid[y][x + 1];
    grid[y][COLS - 1] = ' ';
}

void Editor::start(const char* filename) {
    net_memset(grid, ' ', sizeof(grid));
    cur_x = 0;
    cur_y = 0;
    modified = false;

    int n = 0;
    for (int i = 0; filename[i] && i < 39; i++) g_name[n++] = filename[i];
    g_name[n] = '\0';

    VFile* f = VFS::get_file(filename);
    if (f && !f->is_dir) {
        int tx = 0, ty = 0;
        for (size_t i = 0; i < f->size && ty < ROWS; i++) {
            char c = f->content[i];
            if (c == '\n') { tx = 0; ty++; }
            else {
                grid[ty][tx++] = c;
                if (tx >= COLS) { tx = 0; ty++; }
            }
        }
    }

    while (true) {
        draw();
        sync_cursor();

        char c = Keyboard::wait_get_char();
        if (c == 0) continue;

        if (c == KEY_CODE_ESC || c == 27) {
            if (modified) save();
            break;
        }
        if (c == KEY_CODE_CTRL_S) { save(); continue; }
        if (c == KEY_CODE_CTRL_Q) break;

        if (c == KEY_CODE_UP) {
            if (cur_y > 0) cur_y--;
        } else if (c == KEY_CODE_DOWN) {
            if (cur_y < ROWS - 1) cur_y++;
        } else if (c == KEY_CODE_LEFT) {
            if (cur_x > 0) cur_x--;
            else if (cur_y > 0) { cur_y--; cur_x = COLS - 1; }
        } else if (c == KEY_CODE_RIGHT) {
            if (cur_x < COLS - 1) cur_x++;
            else if (cur_y < ROWS - 1) { cur_y++; cur_x = 0; }
        } else if (c == KEY_CODE_HOME) {
            cur_x = 0;
        } else if (c == KEY_CODE_END) {
            cur_x = COLS - 1;
            while (cur_x > 0 && grid[cur_y][cur_x] == ' ') cur_x--;
        } else if (c == KEY_CODE_PAGE_UP) {
            cur_y = cur_y > 10 ? cur_y - 10 : 0;
        } else if (c == KEY_CODE_PAGE_DOWN) {
            cur_y = cur_y + 10 < ROWS ? cur_y + 10 : ROWS - 1;
        } else if (c == KEY_CODE_DELETE) {
            shift_left(cur_y, cur_x);
            modified = true;
        } else if (c == '\b') {
            if (cur_x > 0) cur_x--;
            else if (cur_y > 0) { cur_y--; cur_x = COLS - 1; }
            else continue;
            shift_left(cur_y, cur_x);
            modified = true;
        } else if (c == '\n') {
            if (cur_y < ROWS - 1) { cur_y++; cur_x = 0; }
            modified = true;
        } else if (c >= 32 && c <= 126) {
            grid[cur_y][cur_x] = c;
            modified = true;
            if (cur_x < COLS - 1) cur_x++;
            else if (cur_y < ROWS - 1) { cur_y++; cur_x = 0; }
        }
    }

    VGA::clear();
}
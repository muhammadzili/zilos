#include "user/apps/fm.hpp"
#include "user/apps/editor.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/storage/ata.hpp"
#include "fs/vfs.hpp"

// Two pane file manager. Left: the vfs entries with their size. Right: a
// preview of the highlighted file. enter opens it in the editor, n creates a
// file, d deletes one after a y/n question, q leaves.

#define FM_MEM ((uint16_t*)0xB8000)

static const int COLS = 80;
static const int ROWS = 25;
static const int LEFT_W = 31;          // left pane width, header included
static const int LIST_Y = 2;           // first list row
static const int LIST_ROWS = 21;

static void put(int x, int y, char c, uint8_t color) {
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS) return;
    FM_MEM[y * COLS + x] = (uint16_t)(uint8_t)c | ((uint16_t)color << 8);
}

static void fill(int y, uint8_t color, int x0, int x1) {
    for (int x = x0; x < x1; x++) put(x, y, ' ', color);
}

static void text_at(int x, int y, const char* s, uint8_t color, int max_x) {
    for (int i = 0; s[i] && x + i < max_x && x + i < COLS; i++) put(x + i, y, s[i], color);
}

static void num_at(int x, int y, size_t v, uint8_t color, int max_x) {
    char b[12];
    VGA::itoa(v, b, 10);
    text_at(x, y, b, color, max_x);
}

// entries, rebuilt on every redraw so it always matches the vfs
struct Item {
    char name[MAX_FILENAME];
    bool is_dir;
    size_t size;
};

static Item items[MAX_FILES];
static int item_count = 0;
static int sel = 0;

static void collect(void) {
    VFile* files = VFS::get_all_files();
    item_count = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!files[i].exists) continue;
        int n = 0;
        for (int k = 0; files[i].name[k] && n < MAX_FILENAME - 1; k++) items[item_count].name[n++] = files[i].name[k];
        items[item_count].name[n] = '\0';
        items[item_count].is_dir = files[i].is_dir;
        items[item_count].size = files[i].size;
        item_count++;
        if (item_count >= MAX_FILES) break;
    }
    if (sel >= item_count) sel = item_count > 0 ? item_count - 1 : 0;
}

static void draw(const char* message) {
    uint8_t bar = VGA::entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY);
    uint8_t bg = VGA::entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t dim = VGA::entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    uint8_t hl = VGA::entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_CYAN);

    for (int y = 0; y < ROWS; y++) fill(y, bg, 0, COLS);

    fill(0, bar, 0, COLS);
    text_at(1, 0, "files", bar, 20);
    text_at(20, 0, "/", bar, 24);
    num_at(24, 0, (size_t)item_count, bar, 28);
    text_at(26, 0, "entries", bar, COLS);
    if (ATA::is_present()) text_at(COLS - 12, 0, "disk: ata", bar, COLS);
    else text_at(COLS - 14, 0, "disk: none", bar, COLS);

    // list
    for (int i = 0; i < LIST_ROWS && i < item_count; i++) {
        int y = LIST_Y + i;
        bool active = (i == sel);
        uint8_t color = active ? hl : bg;
        if (active) fill(y, hl, 0, LEFT_W);

        int x = 1;
        if (items[i].is_dir) put(x++, y, '/', color);
        else put(x++, y, ' ', color);
        text_at(x, y, items[i].name, color, LEFT_W - 8);

        if (!items[i].is_dir) {
            size_t sz = items[i].size;
            char b[12];
            VGA::itoa(sz, b, 10);
            int n = 0;
            while (b[n]) n++;
            num_at(LEFT_W - 3 - n, y, sz, color, LEFT_W);
        }
    }

    // divider + preview
    for (int y = 1; y < 24; y++) put(LEFT_W, y, '|', dim);

    if (item_count > 0) {
        VFile* f = VFS::get_file(items[sel].name);
        text_at(LEFT_W + 2, 1, items[sel].name, bar, COLS);
        if (f && !f->is_dir) {
            int x = LEFT_W + 2, y = LIST_Y;
            for (size_t i = 0; i < f->size && y < 23; i++) {
                char c = f->content[i];
                if (c == '\n') { x = LEFT_W + 2; y++; continue; }
                put(x++, y, c, bg);
                if (x >= COLS - 1) { x = LEFT_W + 2; y++; }
            }
        } else {
            text_at(LEFT_W + 2, LIST_Y, "(directory)", dim, COLS);
        }
    } else {
        text_at(LEFT_W + 2, LIST_Y, "(empty)", dim, COLS);
    }

    fill(24, bar, 0, COLS);
    text_at(1, 24, message && message[0] ? message
                     : "up/down  enter edit  n new  d delete  q quit", bar, COLS);

    VGA::set_cursor(1, 24);
    VGA::sync_cursor();
}

// one line text prompt on the footer row; returns false on esc
static bool prompt(const char* label, char* out, int max) {
    uint8_t bar = VGA::entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY);
    int len = 0;
    out[0] = '\0';

    while (true) {
        fill(24, bar, 0, COLS);
        text_at(1, 24, label, bar, 30);
        int lx = 1;
        while (label[lx - 1]) lx++;
        text_at(lx + 1, 24, out, bar, COLS);
        VGA::set_cursor(lx + 1 + len, 24);
        VGA::sync_cursor();

        char c = Keyboard::wait_get_char();
        if (c == KEY_CODE_ESC || c == 27) return false;
        if (c == '\n') { out[len] = '\0'; return len > 0; }
        if (c == '\b') { if (len > 0) out[--len] = '\0'; continue; }
        if (c >= 32 && c <= 126 && len < max - 1) {
            out[len++] = c;
            out[len] = '\0';
        }
    }
}

void FileManager::run() {
    collect();

    while (true) {
        draw(0);
        char c = Keyboard::wait_get_char();
        if (c == 0) continue;

        if (c == 'q' || c == 'Q' || c == KEY_CODE_ESC || c == KEY_CODE_CTRL_C) break;

        if (c == KEY_CODE_UP) {
            if (sel > 0) sel--;
        } else if (c == KEY_CODE_DOWN) {
            if (sel + 1 < item_count) sel++;
        } else if (c == KEY_CODE_PAGE_UP) {
            sel = sel > 10 ? sel - 10 : 0;
        } else if (c == KEY_CODE_PAGE_DOWN) {
            sel = sel + 10 < item_count ? sel + 10 : (item_count > 0 ? item_count - 1 : 0);
        } else if (c == '\n') {
            if (item_count > 0 && !items[sel].is_dir) {
                Editor::start(items[sel].name);
                collect();
            }
        } else if (c == 'e' || c == 'E') {
            if (item_count > 0 && !items[sel].is_dir) {
                Editor::start(items[sel].name);
                collect();
            }
        } else if (c == 'n' || c == 'N') {
            char name[MAX_FILENAME];
            if (prompt("new file: ", name, MAX_FILENAME)) {
                if (!VFS::get_file(name)) VFS::create_file(name, false);
                VFS::save_to_disk();
                collect();
            }
        } else if (c == 'd' || c == 'D') {
            if (item_count > 0) {
                draw("delete it? y / n");
                char k = Keyboard::wait_get_char();
                if (k == 'y' || k == 'Y') {
                    VFS::delete_file(items[sel].name);
                    VFS::save_to_disk();
                    collect();
                }
            }
        }
    }

    VGA::clear();
}
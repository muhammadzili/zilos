#include "user/apps/pkgui.hpp"
#include "user/apps/gfx.hpp"
#include "user/cli/pkg.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/video/vga.hpp"
#include "fs/vfs.hpp"
#include "utils/ports.hpp"

// zilOS Update: the windows-update style front end. Check for updates, tick
// what you want, watch the bar, then restart or keep working.

using namespace Gfx;

static const int WX = 6, WY = 2, WW = 68, WH = 20;

static const int MAX_ROWS = 9;
static const int LIST_X = WX + 3;
static const int LIST_Y = WY + 3;

struct Row {
    char name[32];
    char version[12];
    char type[12];
    char summary[64];
    bool installed;
    bool selected;
};

static Row rows[MAX_ROWS];
static int row_count = 0;
static int row_scroll = 0;
static int cursor = 0;

static int bar_percent = 0;
static const char* status = "";
static bool checked = false;
static bool busy = false;
static bool done_all = false;
static char current_item[40] = "";

// buttons, laid out along the bottom of the window
static const int BTN_Y = WY + WH - 4;
static int btn_x[3];        // check, install, close
static const char* btn_label[3] = { "Check", "Install", "Close" };

static void layout_buttons(void) {
    int total = 0;
    for (int i = 0; i < 3; i++) total += button_width(btn_label[i]) + 2;
    int x = WX + (WW - total) / 2;
    for (int i = 0; i < 3; i++) {
        btn_x[i] = x;
        x += button_width(btn_label[i]) + 2;
    }
}

static void progress_hook(int stage, int got, int expected) {
    // stage 0 dns, 1 connect, 2 body, 3 done
    if (stage == 0) {
        status = "resolving";
        bar_percent = 5;
    } else if (stage == 1) {
        status = "connecting";
        bar_percent = 12;
    } else if (stage == 2) {
        status = "downloading";
        bar_percent = (expected > 0) ? (got * 90) / expected : 40;
        if (bar_percent > 90) bar_percent = 90;
    } else {
        bar_percent = 100;
    }
    // redraw the window slice so the bar moves while we are inside pkg
    Gfx::frame(WX, WY, WW, WH, "zilOS Update", true);
    Gfx::text(WX + 3, WY + WH - 6, current_item, col(LGN, BLK));
    Gfx::progress(WX + 3, WY + WH - 5, WW - 8, bar_percent, LGN);
    Gfx::text(WX + 3, WY + WH - 7, status, col(LGR, BLK));
    Mouse::refresh();
}

static void draw(void) {
    clear(col(LGR, BLU));

    // desktop hint behind the window
    center(0, 0, W, "zilOS Update", col(WHT, BLU));

    frame(WX, WY, WW, WH, "zilOS Update", true);

    if (!checked) {
        center(WX, WY + 8, WW, "press Check to look for updates", col(LGR, BLK));
    } else if (row_count == 0) {
        center(WX, WY + 8, WW, "no packages in the index", col(LRD, BLK));
    } else {
        for (int i = 0; i < MAX_ROWS && row_scroll + i < row_count; i++) {
            int idx = row_scroll + i;
            int y = LIST_Y + i;
            bool active = (idx == cursor);
            if (active) fill(LIST_X - 1, y, WW - 6, 1, col(BLK, CYN));

            checkbox(LIST_X, y, "", rows[idx].selected, active);
            text(LIST_X + 4, y, rows[idx].name, active ? col(BLK, CYN) : col(WHT, BLK));
            text(LIST_X + 24, y, rows[idx].version, active ? col(BLK, CYN) : col(DGR, BLK));
            if (rows[idx].installed) {
                text(LIST_X + 32, y, "installed", active ? col(BLK, CYN) : col(LGN, BLK));
            } else {
                text_n(LIST_X + 30, y, rows[idx].summary, 26, active ? col(BLK, CYN) : col(LGR, BLK));
            }
        }
    }

    // status + bar
    if (busy || done_all) {
        text(WX + 3, WY + WH - 7, status, col(LGR, BLK));
        text(WX + 3, WY + WH - 6, current_item, col(LGN, BLK));
        progress(WX + 3, WY + WH - 5, WW - 8, bar_percent, LGN);
    } else {
        text(WX + 3, WY + WH - 7, checked ? "up to date list loaded" : "not checked yet", col(DGR, BLK));
        progress(WX + 3, WY + WH - 5, WW - 8, checked ? 100 : 0, DGR);
    }

    // buttons
    for (int i = 0; i < 3; i++) button(btn_x[i], BTN_Y, btn_label[i], false);
    center(WX, WY + WH - 1, WW, "space tick   enter install   esc close", col(LGR, BLK));

    if (done_all) {
        // the restart offer, like an update that wants a reboot
        int dw = 52, dh = 7;
        int dx = (W - dw) / 2, dy = (H - dh) / 2 - 1;
        shadow(dx, dy, dw, dh);
        frame(dx, dy, dw, dh, "restart", true);
        center(dx, dy + 2, dw, "Updates installed.", col(WHT, BLK));
        center(dx, dy + 3, dw, "Restart to finish.", col(LGR, BLK));
        button(dx + 6, dy + 5, "Restart now", false);
        button(dx + dw - 20, dy + 5, "Later", false);
    }

    taskbar("zilOS Update", "", "esc = close");
    VGA::set_cursor(40, H - 1);
    VGA::sync_cursor();
}

static void load_index(void) {
    row_count = 0;
    cursor = 0;
    row_scroll = 0;

    int n = Pkg::index_count();
    for (int i = 0; i < n && row_count < MAX_ROWS; i++) {
        char name[32], version[12], type[12], summary[64];
        if (!Pkg::index_entry(i, name, sizeof(name), version, sizeof(version),
                              type, sizeof(type), summary, sizeof(summary))) {
            continue;
        }
        Row* r = &rows[row_count];
        int k = 0;
        for (int j = 0; name[j] && k < 31; j++) r->name[k++] = name[j];
        r->name[k] = '\0';
        k = 0;
        for (int j = 0; version[j] && k < 11; j++) r->version[k++] = version[j];
        r->version[k] = '\0';
        k = 0;
        for (int j = 0; type[j] && k < 11; j++) r->type[k++] = type[j];
        r->type[k] = '\0';
        k = 0;
        for (int j = 0; summary[j] && k < 63; j++) r->summary[k++] = summary[j];
        r->summary[k] = '\0';
        r->installed = Pkg::installed(r->name);
        r->selected = !r->installed;      // default: install what is missing
        row_count++;
    }
}

static void do_check(void) {
    busy = true;
    checked = false;
    status = "checking";
    const char* item = "contacting the repository";
    int k = 0;
    for (int i = 0; item[i] && k < 39; i++) current_item[k++] = item[i];
    current_item[k] = '\0';
    bar_percent = 3;
    draw();

    Pkg::set_progress_hook(progress_hook);
    Pkg::update();
    Pkg::set_progress_hook(0);

    load_index();
    checked = true;
    busy = false;
    bar_percent = 100;
    status = "up to date list loaded";
    current_item[0] = '\0';
}

static void do_install(void) {
    if (!checked || row_count == 0) return;

    int todo = 0;
    for (int i = 0; i < row_count; i++) if (rows[i].selected) todo++;
    if (todo == 0) {
        status = "nothing ticked";
        return;
    }

    busy = true;
    int done = 0;
    for (int i = 0; i < row_count; i++) {
        if (!rows[i].selected) continue;

        // "installing name (i/n)"
        int k = 0;
        const char* pre = "installing ";
        for (int j = 0; pre[j] && k < 30; j++) current_item[k++] = pre[j];
        for (int j = 0; rows[i].name[j] && k < 38; j++) current_item[k++] = rows[i].name[j];
        current_item[k] = '\0';
        status = "working";
        bar_percent = 0;

        Pkg::set_progress_hook(progress_hook);
        Pkg::install(rows[i].name);
        Pkg::set_progress_hook(0);

        rows[i].installed = true;
        rows[i].selected = false;
        done++;
        bar_percent = (done * 100) / todo;
    }

    busy = false;
    if (done > 0) {
        done_all = true;
        status = "done";
    } else {
        status = "nothing installed";
    }
}

static void restart_now(void) {
    VFS::save_to_disk();
    Pkg::set_quiet(false);
    outb(0x64, 0xFE);            // keyboard controller reset, same as `reboot`
}

void PkgUI::run(void) {
    layout_buttons();
    checked = false;
    done_all = false;
    busy = false;
    bar_percent = 0;
    current_item[0] = '\0';
    Mouse::set_pointer(true);
    Pkg::set_quiet(true);

    // an updater that does not check by itself is not an updater
    do_check();

    bool dirty = true;

    while (true) {
        Mouse::refresh();
        int mx = Mouse::x(), my = Mouse::y();

        // hover highlight follows the pointer when it is over the list
        if (hit(LIST_X - 1, LIST_Y, WW - 6, MAX_ROWS, mx, my)) {
            int idx = row_scroll + (my - LIST_Y);
            if (idx >= 0 && idx < row_count && idx != cursor) {
                cursor = idx;
                dirty = true;
            }
        }

        if (Mouse::consume_click()) {
            // list rows toggle
            if (hit(LIST_X - 1, LIST_Y, WW - 6, MAX_ROWS, mx, my) && row_count > 0) {
                int idx = row_scroll + (my - LIST_Y);
                if (idx >= 0 && idx < row_count) {
                    rows[idx].selected = !rows[idx].selected;
                    dirty = true;
                }
            }
            // buttons
            for (int i = 0; i < 3; i++) {
                if (hit(btn_x[i], BTN_Y, button_width(btn_label[i]), 1, mx, my)) {
                    if (i == 0) do_check();
                    else if (i == 1) do_install();
                    else return;
                    dirty = true;
                }
            }
            // the restart dialog
            if (done_all) {
                int dw = 52, dh = 7;
                int dx = (W - dw) / 2, dy = (H - dh) / 2 - 1;
                if (hit(dx + 6, dy + 5, button_width("Restart now"), 1, mx, my)) {
                    restart_now();
                } else if (hit(dx + dw - 20, dy + 5, button_width("Later"), 1, mx, my)) {
                    done_all = false;
                }
            }
        }

        char c = Keyboard::get_char();
        if (c == 0) {
            if (dirty) { draw(); dirty = false; }
            else asm volatile("hlt");
            continue;
        }
        dirty = true;

        if (c == KEY_CODE_ESC || c == 'q') {
            if (done_all) { done_all = false; continue; }
            return;
        }
        if (done_all) {
            if (c == 'r' || c == '\n') restart_now();
            if (c == 'l' || c == 'n') done_all = false;
            continue;
        }
        if (c == KEY_CODE_UP) {
            if (cursor > 0) { cursor--; if (cursor < row_scroll) row_scroll = cursor; }
        } else if (c == KEY_CODE_DOWN) {
            if (cursor + 1 < row_count) {
                cursor++;
                if (cursor >= row_scroll + MAX_ROWS) row_scroll = cursor - MAX_ROWS + 1;
            }
        } else if (c == ' ') {
            if (row_count > 0) rows[cursor].selected = !rows[cursor].selected;
        } else if (c == '\n') {
            do_install();
        } else if (c == 'c') {
            do_check();
        } else if (c == 'a') {
            for (int i = 0; i < row_count; i++) rows[i].selected = !rows[i].installed;
        }
    }
}

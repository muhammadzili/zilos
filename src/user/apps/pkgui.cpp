#include "user/apps/pkgui.hpp"
#include "user/apps/gfx.hpp"
#include "user/cli/pkg.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/video/vga.hpp"
#include "fs/vfs.hpp"
#include "utils/ports.hpp"

// zilOS Update, as a window inside the desktop. The desktop drives the events
// (draw/click/key) so the window can be dragged, focused and closed like any
// other, and the progress bar keeps moving while the package manager runs.

using namespace Gfx;

static int WX = 8, WY = 2, WW = 66, WH = 19;
static bool is_open_flag = false;

static const int MAX_ROWS = 8;

struct Row {
    char name[32];
    char version[12];
    char summary[64];
    bool installed;
    bool selected;
};

static Row rows[MAX_ROWS];
static int row_count = 0;
static int row_scroll = 0;
static int cursor = 0;

static int bar_percent = 0;
static const char* status = "not checked yet";
static bool checked = false;
static bool busy = false;
static bool done_all = false;
static char current_item[40] = "";

static int btn_x[3];
static const char* btn_label[3] = { "Check", "Install", "Close" };

static int list_x() { return WX + 3; }
static int list_y() { return WY + 3; }
static int btn_y() { return WY + WH - 4; }
static int status_y() { return WY + WH - 7; }

static void layout_buttons(void) {
    int total = 0;
    for (int i = 0; i < 3; i++) total += button_width(btn_label[i]) + 2;
    int x = WX + (WW - total) / 2;
    for (int i = 0; i < 3; i++) {
        btn_x[i] = x;
        x += button_width(btn_label[i]) + 2;
    }
}

int PkgUI::x() { return WX; }
int PkgUI::y() { return WY; }
int PkgUI::w() { return WW; }
int PkgUI::h() { return WH; }

// ---- the progress callback the package manager calls while downloading ------
void pkgui_progress_hook(int stage, int got, int expected) {
    if (stage == 0) { status = "resolving"; bar_percent = 5; }
    else if (stage == 1) { status = "connecting"; bar_percent = 12; }
    else if (stage == 2) {
        status = "downloading";
        bar_percent = (expected > 0) ? (got * 90) / expected : 40;
        if (bar_percent > 90) bar_percent = 90;
    } else {
        bar_percent = 100;
    }
    // repaint just this window so the bar visibly moves during the download
    PkgUI::draw(true);
    Mouse::refresh();
}

// ---- drawing ----------------------------------------------------------------
void PkgUI::draw(bool focused) {
    int close_x = 0, close_y = 0;
    window(WX, WY, WW, WH, "zilOS Update", focused, &close_x, &close_y);

    if (row_count == 0) {
        center(WX, WY + 6, WW, checked ? "no packages in the index"
                                       : "checking for updates", col(LGR, BLK));
    } else {
        for (int i = 0; i < MAX_ROWS && row_scroll + i < row_count; i++) {
            int idx = row_scroll + i;
            int y = list_y() + i;
            bool active = (idx == cursor) && focused;
            if (active) fill(list_x() - 1, y, WW - 5, 1, col(BLK, CYN));

            checkbox(list_x(), y, "", rows[idx].selected, active);
            text(list_x() + 4, y, rows[idx].name, active ? col(BLK, CYN) : col(WHT, BLK));
            text(list_x() + 23, y, rows[idx].version, active ? col(BLK, CYN) : col(DGR, BLK));
            if (rows[idx].installed) {
                text(list_x() + 31, y, "installed", active ? col(BLK, CYN) : col(LGN, BLK));
            } else {
                text_n(list_x() + 29, y, rows[idx].summary, WW - 34, active ? col(BLK, CYN) : col(LGR, BLK));
            }
        }
    }

    text(WX + 3, status_y(), status, col(LGR, BLK));
    if (current_item[0]) text(WX + 3, status_y() + 1, current_item, col(LGN, BLK));
    progress(WX + 3, WY + WH - 5, WW - 8, bar_percent, busy ? LGN : DGR);

    for (int i = 0; i < 3; i++) button(btn_x[i], btn_y(), btn_label[i], false);
    center(WX, WY + WH - 1, WW, "space tick   enter install   esc close", col(DGR, BLK));

    if (done_all) {
        int dw = 46, dh = 7;
        int dx = WX + (WW - dw) / 2, dy = WY + (WH - dh) / 2;
        shadow(dx, dy, dw, dh);
        frame(dx, dy, dw, dh, "restart", true);
        center(dx, dy + 2, dw, "Updates installed.", col(WHT, BLK));
        center(dx, dy + 3, dw, "Restart to finish.", col(LGR, BLK));
        button(dx + 4, dy + 5, "Restart now", false);
        button(dx + dw - 17, dy + 5, "Later", false);
    }
}

// ---- work -------------------------------------------------------------------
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
        for (int j = 0; summary[j] && k < 63; j++) r->summary[k++] = summary[j];
        r->summary[k] = '\0';
        r->installed = Pkg::installed(r->name);
        r->selected = !r->installed;
        row_count++;
    }
}

void PkgUI::check(void) {
    busy = true;
    checked = false;
    status = "checking";
    const char* item = "contacting the repository";
    int k = 0;
    for (int i = 0; item[i] && k < 39; i++) current_item[k++] = item[i];
    current_item[k] = '\0';
    bar_percent = 3;
    PkgUI::draw(true);

    Pkg::set_progress_hook(pkgui_progress_hook);
    Pkg::update();
    Pkg::set_progress_hook(0);

    load_index();
    checked = true;
    busy = false;
    bar_percent = 100;
    status = row_count > 0 ? "up to date list loaded" : "index empty";
    current_item[0] = '\0';
}

void PkgUI::install(void) {
    if (!checked || row_count == 0) return;

    int todo = 0;
    for (int i = 0; i < row_count; i++) if (rows[i].selected) todo++;
    if (todo == 0) { status = "nothing ticked"; return; }

    busy = true;
    int done = 0;
    for (int i = 0; i < row_count; i++) {
        if (!rows[i].selected) continue;

        int k = 0;
        const char* pre = "installing ";
        for (int j = 0; pre[j] && k < 28; j++) current_item[k++] = pre[j];
        for (int j = 0; rows[i].name[j] && k < 38; j++) current_item[k++] = rows[i].name[j];
        current_item[k] = '\0';
        status = "working";
        bar_percent = 0;

        Pkg::set_progress_hook(pkgui_progress_hook);
        Pkg::install(rows[i].name);
        Pkg::set_progress_hook(0);

        rows[i].installed = true;
        rows[i].selected = false;
        done++;
        bar_percent = (done * 100) / todo;
    }

    busy = false;
    if (done > 0) { done_all = true; status = "done"; }
    else status = "nothing installed";
}

void PkgUI::restart_now(void) {
    VFS::save_to_disk();
    Pkg::set_quiet(false);
    outb(0x64, 0xFE);            // keyboard controller reset, same as `reboot`
}

// ---- events -----------------------------------------------------------------
bool PkgUI::click(int mx, int my) {
    // close box in the title bar
    if (hit(WX + WW - 5, WY, 3, 1, mx, my)) return true;

    if (done_all) {
        int dw = 46, dh = 7;
        int dx = WX + (WW - dw) / 2, dy = WY + (WH - dh) / 2;
        if (hit(dx + 4, dy + 5, button_width("Restart now"), 1, mx, my)) { restart_now(); return false; }
        if (hit(dx + dw - 17, dy + 5, button_width("Later"), 1, mx, my)) { done_all = false; return false; }
        return false;
    }

    if (hit(list_x() - 1, list_y(), WW - 5, MAX_ROWS, mx, my) && row_count > 0) {
        int idx = row_scroll + (my - list_y());
        if (idx >= 0 && idx < row_count) {
            cursor = idx;
            rows[idx].selected = !rows[idx].selected;
        }
        return false;
    }

    for (int i = 0; i < 3; i++) {
        if (hit(btn_x[i], btn_y(), button_width(btn_label[i]), 1, mx, my)) {
            if (i == 0) check();
            else if (i == 1) install();
            else return true;
        }
    }
    return false;
}

void PkgUI::key(char c) {
    if (c == KEY_CODE_ESC || c == 'q') {
        if (done_all) { done_all = false; return; }
        return;                       // the desktop closes the window on esc
    }
    if (done_all) {
        if (c == 'r' || c == '\n') restart_now();
        if (c == 'l' || c == 'n') done_all = false;
        return;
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
        install();
    } else if (c == 'c') {
        check();
    } else if (c == 'a') {
        for (int i = 0; i < row_count; i++) rows[i].selected = !rows[i].installed;
    }
}

// ---- lifecycle --------------------------------------------------------------
void PkgUI::open(int x, int y, int w, int h) {
    WX = x; WY = y; WW = w; WH = h;
    layout_buttons();
    checked = false;
    done_all = false;
    busy = false;
    bar_percent = 0;
    current_item[0] = '\0';
    row_count = 0;
    cursor = 0;
    row_scroll = 0;
    status = "checking";
    is_open_flag = true;

    Pkg::set_quiet(true);
    check();                 // an updater that does not check itself is useless
}

void PkgUI::move(int x, int y) {
    WX = x;
    WY = y;
    layout_buttons();
}

void PkgUI::close() { is_open_flag = false; }
bool PkgUI::is_open() { return is_open_flag; }

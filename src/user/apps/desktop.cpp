#include "user/apps/desktop.hpp"
#include "user/apps/gfx.hpp"
#include "user/apps/pkgui.hpp"
#include "user/apps/fm.hpp"
#include "user/apps/calc.hpp"
#include "user/apps/editor.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/rtc/rtc.hpp"
#include "drivers/video/vga.hpp"
#include "fs/vfs.hpp"
#include "kernel/memory.hpp"
#include "utils/ports.hpp"
#include "arch/i386/timer.hpp"

// A small desktop environment: a panel with a menu button and window buttons,
// a start menu, windows you can drag, focus and close, a right click desktop
// menu, notifications, and the mouse pointer. The blinking text cursor is
// switched off here — in a gui it just looks like a second, broken cursor.

using namespace Gfx;

// ------------------------------------------------------------------ windows
enum WinKind { W_UPDATE = 0, W_SYS = 1, W_FILES = 2 };
// the enum used to provide the count as well, but auto increment made it 4
// while wins[] only holds three windows -> out of bounds writes
static const int W_COUNT = 3;

struct Win {
    bool open;
    int x, y, w, h;
    const char* title;
};

static Win wins[3];                 // 0 = update, 1 = system, 2 = files
static int focused = -1;
static int drag_win = -1;
static int drag_dx = 0, drag_dy = 0;

static const char* win_titles[3] = { "zilOS Update", "System", "Files" };

// ------------------------------------------------------------------ desktop
static const int PANEL_Y = H - 1;
static bool menu_open = false;
static int menu_sel = 0;
static bool ctx_open = false;
static bool desktop_repaint = false;
static int ctx_sel = 0;

static const char* menu_items[] = {
    "Update", "Files", "Calc", "Editor", "Terminal", "---", "About", "Restart",
};
static const int MENU_COUNT = 8;

static const char* ctx_items[] = { "New note", "Terminal", "Close windows", "About" };
static const int CTX_COUNT = 4;

static int icon_sel = -1;
static char toast_text[40] = "";
static uint32_t toast_until = 0;

static int menu_x = 1, menu_y = 0, menu_w = 18;
static int ctx_x = 0, ctx_y = 0;

static void say(const char* text) {
    int k = 0;
    for (int i = 0; text[i] && k < 39; i++) toast_text[k++] = text[i];
    toast_text[k] = '\0';
    toast_until = Timer::uptime_ms() + 2500;
}

// ------------------------------------------------------------------ helpers
static void clock_text(char* out) {
    DateTime now;
    out[0] = '\0';
    if (!RTC::read(&now)) return;
    char hh[4], mm[4];
    VGA::itoa(now.hour, hh, 10);
    VGA::itoa(now.minute, mm, 10);
    int k = 0;
    if (now.hour < 10) out[k++] = '0';
    for (int i = 0; hh[i]; i++) out[k++] = hh[i];
    out[k++] = ':';
    if (now.minute < 10) out[k++] = '0';
    for (int i = 0; mm[i]; i++) out[k++] = mm[i];
    out[k] = '\0';
}

static void wall(void) {
    for (int y = 0; y < H - 1; y++) fill(0, y, W, 1, col(LGR, BLU));
    center(0, 1, W, "zilOS desktop", col(WHT, BLU));
    center(0, 2, W, "menu at the bottom left", col(LCY, BLU));
}

static void panel(void) {
    uint8_t c = col(BLK, LGR);
    fill(0, PANEL_Y, W, 1, c);

    // menu button, highlighted while the menu is open
    uint8_t mb = menu_open ? col(BLK, CYN) : col(BLK, LGR);
    text(1, PANEL_Y, " menu ", mb);

    // one button per open window
    int x = 8;
    for (int i = 0; i < W_COUNT; i++) {
        if (!wins[i].open) continue;
        bool act = (i == focused);
        uint8_t wc = act ? col(WHT, BLU) : col(BLK, LGR);
        int n = 0;
        while (win_titles[i][n]) n++;
        text(x, PANEL_Y, " ", wc);
        text(x + 1, PANEL_Y, win_titles[i], wc);
        text(x + 1 + n, PANEL_Y, " ", wc);
        x += n + 3;
    }

    char clk[8];
    clock_text(clk);
    int n = 0;
    while (clk[n]) n++;
    text(W - n - 2, PANEL_Y, clk, col(BLK, LGR));
}

static void draw_sys_window(int i) {
    int x = wins[i].x, y = wins[i].y;
    text(x + 2, y + 1, "kernel", col(LGR, BLK));
    text(x + 12, y + 1, "zilOS v1.2.1", col(WHT, BLK));
    text(x + 2, y + 2, "ram", col(LGR, BLK));
    char b[16];
    VGA::itoa(Memory::Heap::get_free(), b, 10);
    text(x + 12, y + 2, b, col(LGN, BLK));
    text(x + 12 + 6, y + 2, "bytes free in the heap", col(DGR, BLK));
    text(x + 2, y + 3, "mouse", col(LGR, BLK));
    text(x + 12, y + 3, Mouse::present() ? (Mouse::wheel_seen() ? "ps/2 + wheel" : "ps/2") : "none",
         col(Mouse::present() ? LGN : LRD, BLK));
    text(x + 2, y + 4, "clock", col(LGR, BLK));
    char clk[8];
    clock_text(clk);
    text(x + 12, y + 4, clk, col(LGN, BLK));
    text(x + 2, y + 6, "drag the title bar to move me", col(DGR, BLK));
}

static void draw_files_window(int i) {
    int x = wins[i].x, y = wins[i].y;
    VFile* files = VFS::get_all_files();
    int row = 0;
    for (int f = 0; f < MAX_FILES && row < wins[i].h - 3; f++) {
        if (!files[f].exists) continue;
        text(x + 2, y + 1 + row, files[f].is_dir ? "/" : " ", col(YEL, BLK));
        text(x + 3, y + 1 + row, files[f].name, col(LGR, BLK));
        if (!files[f].is_dir) {
            char b[12];
            VGA::itoa(files[f].size, b, 10);
            int n = 0;
            while (b[n]) n++;
            text(x + wins[i].w - 3 - n, y + 1 + row, b, col(DGR, BLK));
        }
        row++;
    }
    if (row == 0) text(x + 2, y + 1, "(empty)", col(DGR, BLK));
}

static void draw_window(int i) {
    if (!wins[i].open) return;

    if (i == 0) {                       // the updater paints its own window
        if (PkgUI::is_open()) PkgUI::draw(i == focused);
        return;
    }

    int cx = 0, cy = 0;
    window(wins[i].x, wins[i].y, wins[i].w, wins[i].h, wins[i].title, i == focused, &cx, &cy);

    switch (i) {
    case 0: if (PkgUI::is_open()) PkgUI::draw(i == focused); break;
    case 1: draw_sys_window(i); break;
    case 2: draw_files_window(i); break;
    default: break;
    }
}

static void draw_menu(void) {
    dropdown(menu_x, menu_y, menu_w, menu_items, MENU_COUNT, menu_sel);
}

static void draw_ctx(void) {
    dropdown(ctx_x, ctx_y, 16, ctx_items, CTX_COUNT, ctx_sel);
}

static void draw(void) {
    wall();

    // desktop icons stay on the left, like a real desktop
    const char* names[4] = { "Update", "Files", "Terminal", "About" };
    const char* glyphs[4] = { "\x18\x18", "\xFE\xFE", "\x9E\x9E", "\x0F\x0F" };
    for (int i = 0; i < 4; i++) {
        icon(2, 4 + i * 4, glyphs[i], names[i], LGR, i == icon_sel);
    }

    for (int i = 0; i < W_COUNT; i++) {
        if (i == focused) continue;         // focused window is painted last
        draw_window(i);
    }
    if (focused >= 0) draw_window(focused);

    panel();

    if (menu_open) draw_menu();
    if (ctx_open) draw_ctx();

    if (toast_text[0] && Timer::uptime_ms() < toast_until) {
        toast(toast_text);
    }

    VGA::disable_cursor();                  // only the mouse pointer in the gui
}

// ------------------------------------------------------------------ actions
static void open_window(int kind) {
    switch (kind) {
    case 0:
        wins[0].open = true;
        wins[0].w = 66; wins[0].h = 19;
        if (wins[0].x == 0 && wins[0].y == 0) { wins[0].x = 9; wins[0].y = 1; }
        PkgUI::open(wins[0].x, wins[0].y, wins[0].w, wins[0].h);
        focused = 0;
        break;
    case 1:
        wins[1].open = true;
        wins[1].w = 44; wins[1].h = 9;
        wins[1].x = 26; wins[1].y = 6;
        focused = 1;
        break;
    case 2:
        wins[2].open = true;
        wins[2].w = 40; wins[2].h = 12;
        wins[2].x = 4; wins[2].y = 3;
        focused = 2;
        break;
    default: break;
    }
}

static void close_window(int i) {
    if (i < 0 || i >= W_COUNT) return;
    wins[i].open = false;
    if (i == 0) PkgUI::close();
    if (focused == i) {
        focused = -1;
        for (int k = 0; k < W_COUNT; k++) if (wins[k].open) focused = k;
    }
}

static void do_restart(void) {
    say("saving and restarting");
    VFS::save_to_disk();
    outb(0x64, 0xFE);
}

static bool do_menu_item(int i) {
    switch (i) {
    case 0: open_window(0); say("updater opened"); return false;
    case 1: open_window(2); return false;
    case 2: { VGA::show_cursor(); VGA::clear(); Calc::run(); VGA::disable_cursor(); desktop_repaint = true; return false; }
    case 3: { VGA::show_cursor(); Editor::start("/etc/motd"); VGA::disable_cursor(); desktop_repaint = true; return false; }
    case 4: VGA::show_cursor(); VGA::clear(); return true;      // back to the shell
    case 5: return false;                                        // separator
    case 6: open_window(1); say("about: zilOS v1.2.1"); return false;
    case 7: do_restart(); return false;
    default: return false;
    }
}

// ------------------------------------------------------------------ loop
void Desktop::run(bool with_updater) {
    for (int i = 0; i < W_COUNT; i++) { wins[i].open = false; wins[i].x = 0; wins[i].y = 0; }
    wins[0].title = win_titles[0];
    wins[1].title = win_titles[1];
    wins[2].title = win_titles[2];
    focused = -1;
    menu_open = false;
    ctx_open = false;
    toast_text[0] = '\0';

    Mouse::set_pointer(true);
    VGA::disable_cursor();

    if (with_updater) open_window(0);
    say(with_updater ? "checking for updates" : "welcome - click menu at the bottom left");
    bool dirty = true;

    while (true) {
        Mouse::refresh();
        int mx = Mouse::x(), my = Mouse::y();
        if (Mouse::consume_moved()) {
            dirty = true;
            // hover highlight for the desktop icons
            int hover = -1;
            for (int i = 0; i < 4; i++) {
                if (hit(2, 4 + i * 4, 4, 3, mx, my)) hover = i;
            }
            if (hover != icon_sel) { icon_sel = hover; dirty = true; }
        }

        // right click anywhere on the wallpaper opens the context menu
        if (Mouse::consume_right_click() && !menu_open && drag_win < 0) {
            ctx_open = true;
            ctx_sel = 0;
            ctx_x = mx;
            ctx_y = my;
            if (ctx_x + 16 > W) ctx_x = W - 16;
            if (ctx_y + CTX_COUNT + 2 > PANEL_Y) ctx_y = PANEL_Y - CTX_COUNT - 2;
            dirty = true;
        }

        // dragging a window by its title bar
        if (drag_win >= 0) {
            if (Mouse::left()) {
                int nx = mx - drag_dx, ny = my - drag_dy;
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (nx + wins[drag_win].w > W) nx = W - wins[drag_win].w;
                if (ny + wins[drag_win].h > H - 1) ny = H - 1 - wins[drag_win].h;
                if (nx != wins[drag_win].x || ny != wins[drag_win].y) {
                    wins[drag_win].x = nx;
                    wins[drag_win].y = ny;
                    if (drag_win == 0) PkgUI::move(nx, ny);
                    dirty = true;
                }
            } else {
                drag_win = -1;
            }
        }

        if (Mouse::consume_click()) {
            dirty = true;

            // menus first
            if (menu_open) {
                if (hit(menu_x, menu_y + 1, menu_w, MENU_COUNT, mx, my)) {
                    int idx = my - menu_y - 1;
                    menu_open = false;
                    if (do_menu_item(idx)) { VGA::show_cursor(); return; }
                } else {
                    menu_open = false;
                }
                continue;
            }
            if (ctx_open) {
                if (hit(ctx_x, ctx_y + 1, 16, CTX_COUNT, mx, my)) {
                    int idx = my - ctx_y - 1;
                    ctx_open = false;
                    if (idx == 0) { VFS::create_file("/note.txt", false); VFS::save_to_disk(); say("created /note.txt"); }
                    else if (idx == 1) { VGA::show_cursor(); VGA::clear(); return; }
                    else if (idx == 2) { for (int i = 0; i < W_COUNT; i++) close_window(i); say("windows closed"); }
                    else open_window(1);
                } else {
                    ctx_open = false;
                }
                continue;
            }

            // panel
            if (my == PANEL_Y) {
                if (mx >= 1 && mx <= 6) {
                    menu_open = true;
                    menu_sel = 0;
                    menu_y = PANEL_Y - MENU_COUNT - 2;
                    continue;
                }
                int x = 8;
                for (int i = 0; i < W_COUNT; i++) {
                    if (!wins[i].open) continue;
                    int n = 0;
                    while (win_titles[i][n]) n++;
                    if (mx >= x && mx < x + n + 2) { focused = i; continue; }
                    x += n + 3;
                }
                continue;
            }

            // windows, newest first: focused, then the rest
            int order[3];
            int n_ord = 0;
            if (focused >= 0 && wins[focused].open) order[n_ord++] = focused;
            for (int i = W_COUNT - 1; i >= 0; i--) {
                if (i != focused && wins[i].open) order[n_ord++] = i;
            }
            bool handled = false;
            for (int k = 0; k < n_ord && !handled; k++) {
                int i = order[k];
                if (!hit(wins[i].x, wins[i].y, wins[i].w, wins[i].h, mx, my)) continue;
                handled = true;
                focused = i;

                // close box
                if (hit(wins[i].x + wins[i].w - 5, wins[i].y, 3, 1, mx, my)) {
                    close_window(i);
                    say("window closed");
                    break;
                }
                // title bar -> start dragging
                if (hit(wins[i].x, wins[i].y, wins[i].w - 5, 1, mx, my)) {
                    drag_win = i;
                    drag_dx = mx - wins[i].x;
                    drag_dy = my - wins[i].y;
                    break;
                }
                if (i == 0 && PkgUI::is_open()) {
                    if (PkgUI::click(mx, my)) { close_window(0); say("window closed"); }
                }
                break;
            }
            if (handled) continue;

            // desktop icons
            for (int i = 0; i < 4; i++) {
                int iy = 4 + i * 4;
                if (hit(2, iy, 4, 3, mx, my)) {
                    if (i == 0) open_window(0);
                    else if (i == 1) open_window(2);
                    else if (i == 3) open_window(1);
                    else { VGA::show_cursor(); VGA::clear(); return; }      // terminal
                    break;
                }
            }
            continue;
        }

        // keyboard
        if (desktop_repaint) { desktop_repaint = false; dirty = true; }

        char c = Keyboard::get_char();
        if (c == 0) {
            if (dirty) { draw(); dirty = false; }
            else if (toast_text[0] && Timer::uptime_ms() < toast_until) {
                Timer::sleep_ms(120);
                dirty = true;
            } else {
                asm volatile("hlt");
            }
            continue;
        }
        dirty = true;

        if (menu_open) {
            if (c == KEY_CODE_UP) menu_sel = (menu_sel + MENU_COUNT - 1) % MENU_COUNT;
            else if (c == KEY_CODE_DOWN) menu_sel = (menu_sel + 1) % MENU_COUNT;
            else if (c == '\n') {
                menu_open = false;
                if (do_menu_item(menu_sel)) { VGA::show_cursor(); return; }
            } else if (c == KEY_CODE_ESC) menu_open = false;
            continue;
        }
        if (ctx_open) {
            if (c == KEY_CODE_UP) ctx_sel = (ctx_sel + CTX_COUNT - 1) % CTX_COUNT;
            else if (c == KEY_CODE_DOWN) ctx_sel = (ctx_sel + 1) % CTX_COUNT;
            else if (c == KEY_CODE_ESC) ctx_open = false;
            else if (c == '\n') {
                int idx = ctx_sel;
                ctx_open = false;
                if (idx == 0) { VFS::create_file("/note.txt", false); VFS::save_to_disk(); say("created /note.txt"); }
                else if (idx == 2) { for (int i = 0; i < W_COUNT; i++) close_window(i); say("windows closed"); }
                else open_window(1);
            }
            continue;
        }

        if (c == KEY_CODE_ESC) {
            if (focused >= 0 && wins[focused].open) { close_window(focused); say("window closed"); }
            else { VGA::show_cursor(); VGA::clear(); return; }
            continue;
        }
        if (c == KEY_CODE_CTRL_C) { VGA::show_cursor(); VGA::clear(); return; }
        if (c == KEY_CODE_TAB) {
            int start = focused < 0 ? 0 : focused + 1;
            for (int k = 0; k < W_COUNT; k++) {
                int i = (start + k) % W_COUNT;
                if (wins[i].open) { focused = i; break; }
            }
            continue;
        }
        if (c == 'm') { menu_open = true; menu_sel = 0; menu_y = PANEL_Y - MENU_COUNT - 2; continue; }
        if (c == 'u') { open_window(0); continue; }
        if (c == 'f') { open_window(2); continue; }
        if (c == 'a') { open_window(1); continue; }

        if (focused == 0 && PkgUI::is_open()) PkgUI::key(c);
    }
}

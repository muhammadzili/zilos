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
#include "utils/ports.hpp"

// The desktop: a background, a row of icons with a mouse hover/click, and a
// taskbar. Apps here are full screen text programs, so launching one takes the
// whole screen and the desktop is redrawn when it returns.

using namespace Gfx;

struct App {
    const char* glyph;
    const char* label;
    uint8_t tint;
};

static App apps[] = {
    { "\x10\x10", "Update", LGN },
    { "\xFE\xFE", "Files",  YEL },
    { "\xE5\xE5", "Calc",   LCY },
    { "\xF9\xF9", "Edit",   LGR },
    { "\x9E\x9E", "Shell",  WHT },
    { "\x1E\x1E", "Restart", LRD },
};
static const int APP_COUNT = 6;

static int sel = 0;
static bool confirm_restart = false;
static const int ICON_W = 9, ICON_H = 4;
static const int ICON_X0 = 2, ICON_Y0 = 3;

static void icon_xy(int i, int* x, int* y) {
    *x = ICON_X0 + (i % 6) * ICON_W;
    *y = ICON_Y0 + (i / 6) * ICON_H;
}

static void draw(void) {
    clear(col(LGR, BLU));

    // a quiet title line, so the screen does not look empty
    center(0, 0, W, "zilOS", col(WHT, BLU));
    center(0, 1, W, "pick an app", col(LCY, BLU));

    for (int i = 0; i < APP_COUNT; i++) {
        int x, y;
        icon_xy(i, &x, &y);
        icon(x, y, apps[i].glyph, apps[i].label, apps[i].tint, i == sel);
    }

    // a small info panel on the right
    int px = 52, py = 3, pw = 25, ph = 10;
    frame(px, py, pw, ph, "system", false);
    text(px + 2, py + 1, "kernel  zilOS", col(LGR, BLK));
    text(px + 2, py + 2, "version v1.2.1", col(LGR, BLK));

    DateTime now;
    char clock[20];
    if (RTC::read(&now)) {
        char hh[4], mm[4];
        VGA::itoa(now.hour, hh, 10);
        VGA::itoa(now.minute, mm, 10);
        int k = 0;
        if (now.hour < 10) clock[k++] = '0';
        for (int i = 0; hh[i]; i++) clock[k++] = hh[i];
        clock[k++] = ':';
        if (now.minute < 10) clock[k++] = '0';
        for (int i = 0; mm[i]; i++) clock[k++] = mm[i];
        clock[k] = '\0';
        text(px + 2, py + 3, "clock", col(LGR, BLK));
        text(px + 12, py + 3, clock, col(LGN, BLK));
    }

    text(px + 2, py + 5, "mouse", col(LGR, BLK));
    text(px + 12, py + 5, Mouse::present() ? (Mouse::wheel_seen() ? "ps/2 wheel" : "ps/2") : "none",
         col(Mouse::present() ? LGN : LRD, BLK));

    text(px + 2, py + 7, "click an icon or", col(DGR, BLK));
    text(px + 2, py + 8, "use arrows + enter", col(DGR, BLK));

    if (confirm_restart) {
        int dw = 46, dh = 7;
        int dx = (W - dw) / 2, dy = (H - dh) / 2;
        shadow(dx, dy, dw, dh);
        frame(dx, dy, dw, dh, "restart", true);
        center(dx, dy + 2, dw, "Restart the machine?", col(WHT, BLK));
        center(dx, dy + 3, dw, "unsaved ram is written to disk first", col(LGR, BLK));
        button(dx + 4, dy + 5, "Restart", false);
        button(dx + dw - 17, dy + 5, "Cancel", false);
    }

    taskbar("zilOS desktop", "esc = back to the shell", "mouse on");
    VGA::set_cursor(1, H - 1);
    VGA::sync_cursor();
}

static void launch(int i) {
    switch (i) {
    case 0: PkgUI::run(); break;
    case 1: FileManager::run(); break;
    case 2: Calc::run(); break;
    case 3: Editor::start("/etc/motd"); break;
    case 4: return;                     // shell: handled by run()
    case 5: confirm_restart = true; break;
    default: break;
    }
}

void Desktop::run(void) {
    Mouse::set_pointer(true);

    // only repaint when something actually changed: redrawing every iteration
    // means the screen is permanently half drawn (and burns a core)
    bool dirty = true;

    while (true) {
        Mouse::refresh();
        int mx = Mouse::x(), my = Mouse::y();

        if (!confirm_restart) {
            for (int i = 0; i < APP_COUNT; i++) {
                int x, y;
                icon_xy(i, &x, &y);
                if (hit(x, y, 4, 3, mx, my) && sel != i) { sel = i; dirty = true; }
            }
            if (Mouse::consume_click()) {
                for (int i = 0; i < APP_COUNT; i++) {
                    int x, y;
                    icon_xy(i, &x, &y);
                    if (hit(x, y, 4, 3, mx, my)) {
                        if (i == 4) { VGA::clear(); return; }   // back to the shell
                        sel = i;
                        dirty = true;
                        launch(i);
                    }
                }
            }
        } else if (Mouse::consume_click()) {
            int dw = 46, dh = 7;
            int dx = (W - dw) / 2, dy = (H - dh) / 2;
            if (hit(dx + 4, dy + 5, button_width("Restart"), 1, mx, my)) {
                VFS::save_to_disk();
                outb(0x64, 0xFE);
            } else if (hit(dx + dw - 17, dy + 5, button_width("Cancel"), 1, mx, my)) {
                confirm_restart = false;
            }
        }

        char c = Keyboard::get_char();
        if (c == 0) {
            if (dirty) { draw(); dirty = false; }
            else asm volatile("hlt");     // wake on the next irq (mouse, key, tick)
            continue;
        }
        dirty = true;

        if (confirm_restart) {
            if (c == KEY_CODE_ESC || c == 'n') confirm_restart = false;
            else if (c == '\n' || c == 'y' || c == 'r') {
                VFS::save_to_disk();
                outb(0x64, 0xFE);
            }
            continue;
        }

        if (c == KEY_CODE_ESC) { VGA::clear(); return; }
        if (c == KEY_CODE_LEFT) sel = (sel + APP_COUNT - 1) % APP_COUNT;
        else if (c == KEY_CODE_RIGHT) sel = (sel + 1) % APP_COUNT;
        else if (c == KEY_CODE_UP || c == KEY_CODE_DOWN) sel = (sel + 3) % APP_COUNT;
        else if (c == '\n') {
            if (sel == 4) { VGA::clear(); return; }
            launch(sel);
        }
    }
}

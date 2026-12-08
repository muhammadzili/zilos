#include "drivers/serial/serial_console.hpp"
#include "drivers/serial/serial.hpp"
#include "drivers/input/keyboard.hpp"

namespace SerialConsole {

enum State {
    ST_NORMAL = 0,
    ST_ESC,     // got ESC
    ST_CSI,     // got ESC [
    ST_SS3      // got ESC O (application keypad / arrows)
};

static int state = ST_NORMAL;
static char csi[8];
static int csi_len = 0;
static bool got_input = false;

void reset() {
    state = ST_NORMAL;
    csi_len = 0;
    csi[0] = '\0';
}

bool saw_input() { return got_input; }

static void push(char c) {
    got_input = true;
    Keyboard::push_char(c);
}

static void handle_normal(char c) {
    uint8_t u = (uint8_t)c;

    if (c == '\r') {
        push('\n');
    } else if (c == 0x7F || c == 0x08) {
        push('\b');
    } else if (c == 0x03) {
        push(KEY_CODE_CTRL_C);
    } else if (c == 0x0C) {
        push(KEY_CODE_CTRL_L);
    } else if (c == 0x09) {
        push(KEY_CODE_TAB);
    } else if (u >= 32 && u < 127) {
        push(c);
    }
    // everything else (bell, flow control, ...) is ignored
}

static void handle_csi(const char* params, char final_byte) {
    if (final_byte == 'A') { push(KEY_CODE_UP); return; }
    if (final_byte == 'B') { push(KEY_CODE_DOWN); return; }
    if (final_byte == 'C') { push(KEY_CODE_RIGHT); return; }
    if (final_byte == 'D') { push(KEY_CODE_LEFT); return; }
    if (final_byte == 'H') { push(KEY_CODE_HOME); return; }
    if (final_byte == 'F') { push(KEY_CODE_END); return; }

    if (final_byte == '~') {
        // xterm: ESC [ <n> ~
        int n = 0;
        for (int i = 0; params[i] >= '0' && params[i] <= '9'; i++) {
            n = n * 10 + (params[i] - '0');
        }
        if (n == 1 || n == 7) { push(KEY_CODE_HOME); return; }
        if (n == 5) { push(KEY_CODE_PAGE_UP); return; }
        if (n == 6) { push(KEY_CODE_PAGE_DOWN); return; }
        if (n == 3) { push(KEY_CODE_DELETE); return; }
        if (n == 4 || n == 8) { push(KEY_CODE_END); return; }
        // 200/201 are bracketed-paste markers: swallow them
    }
}

static void feed(char c) {
    switch (state) {
    case ST_NORMAL:
        if (c == 0x1B) {
            state = ST_ESC;
            return;
        }
        handle_normal(c);
        return;

    case ST_ESC:
        if (c == '[') {
            state = ST_CSI;
            csi_len = 0;
            csi[0] = '\0';
            return;
        }
        if (c == 'O') {
            state = ST_SS3;
            return;
        }
        // lone ESC
        state = ST_NORMAL;
        push(KEY_CODE_ESC);
        feed(c);
        return;

    case ST_SS3:
        if (c == 'A') push(KEY_CODE_UP);
        else if (c == 'B') push(KEY_CODE_DOWN);
        else if (c == 'C') push(KEY_CODE_RIGHT);
        else if (c == 'D') push(KEY_CODE_LEFT);
        state = ST_NORMAL;
        return;

    case ST_CSI:
        if ((uint8_t)c >= 0x40 && (uint8_t)c <= 0x7E) {
            csi[csi_len] = '\0';
            handle_csi(csi, c);
            state = ST_NORMAL;
            return;
        }
        if (csi_len < 7) {
            csi[csi_len++] = c;
        }
        return;
    }
}

void poll() {
    if (!Serial::is_ready()) return;

    // bounded: never spend more than a few dozen bytes per call
    for (int guard = 0; guard < 64; guard++) {
        if (!Serial::rx_ready()) return;
        feed(Serial::read_char());
    }
}

}
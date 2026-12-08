#include "drivers/input/keyboard.hpp"
#include "drivers/serial/serial.hpp"
#include "drivers/serial/serial_console.hpp"
#include "utils/ports.hpp"

bool Keyboard::is_shift_pressed = false;
bool Keyboard::is_ctrl_pressed = false;

char Keyboard::queue[Keyboard::QUEUE_SIZE];
uint32_t Keyboard::q_head = 0;
uint32_t Keyboard::q_tail = 0;
uint32_t Keyboard::q_count = 0;

static bool g_extended = false;
static bool g_e0 = false;
static bool g_break = false;
static uint8_t g_set = 1;

static inline uint32_t irq_save() {
    uint32_t flags;
    asm volatile("pushf; cli; pop %0" : "=r"(flags) :: "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags) {
    asm volatile("push %0; popf" :: "r"(flags) : "memory", "cc");
}

// --- 8042 helpers ----------------------------------------------------------

static bool ctrl_wait_write() {
    for (int i = 0; i < 100000; i++) {
        if ((inb(0x64) & 0x02) == 0) return true;
    }
    return false;
}

static bool ctrl_wait_read() {
    for (int i = 0; i < 100000; i++) {
        if (inb(0x64) & 0x01) return true;
    }
    return false;
}

static uint8_t ctrl_read() {
    if (!ctrl_wait_read()) return 0;
    return inb(0x60);
}

// read the controller configuration byte: bit 6 = scancode translation.
// Translation on -> we see set 1; off -> the keyboard's native set (2 on AT).
static uint8_t detect_scancode_set() {
    if (!ctrl_wait_write()) return 1;
    outb(0x64, 0x20);
    uint8_t cfg = ctrl_read();
    return (cfg & 0x40) ? 1 : 2;
}

// set 2 -> set 1 translation. The alphanumeric block shares codes; the
// modifiers and the E0-prefixed nav block do not.
static uint8_t translate_set2(uint8_t code, bool e0) {
    if (e0) {
        switch (code) {
            case 0x75: return 0x48; // up
            case 0x72: return 0x50; // down
            case 0x6B: return 0x4B; // left
            case 0x74: return 0x4D; // right
            case 0x6C: return 0x47; // home
            case 0x69: return 0x4F; // end
            case 0x7D: return 0x49; // pgup
            case 0x7A: return 0x51; // pgdn
            case 0x71: return 0x53; // delete
            case 0x5A: return 0x1C; // keypad enter
            case 0x14: return 0x1D; // right ctrl
            case 0x11: return 0x38; // right alt
            default:   return 0;
        }
    }

    switch (code) {
        case 0x12: return 0x2A; // left shift
        case 0x59: return 0x36; // right shift
        case 0x14: return 0x1D; // left ctrl
        case 0x11: return 0x38; // left alt
        case 0x58: return 0x3A; // caps lock
        case 0x5A: return 0x1C; // keypad enter
        case 0x61: return 0x56; // oem 102 (backslash on some layouts)
        default:   return code;
    }
}

// --- queue -----------------------------------------------------------------

void Keyboard::push_char(char c) {
    uint32_t flags = irq_save();
    if (q_count < QUEUE_SIZE) {
        queue[q_head] = c;
        q_head = (q_head + 1) % QUEUE_SIZE;
        q_count++;
    }
    irq_restore(flags);
}

uint32_t Keyboard::pending() {
    return q_count;
}

uint8_t Keyboard::set() {
    return g_set;
}

// --- driver ----------------------------------------------------------------

const char kbd_US[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
  '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/',   0,
  '*',
    0,  ' ',
    0,
};

const char kbd_US_shift[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
  '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?',   0,
  '*',
    0,  ' ',
    0,
};

void Keyboard::initialize() {
    is_shift_pressed = false;
    is_ctrl_pressed = false;
    q_head = q_tail = q_count = 0;
    g_extended = false;
    g_e0 = false;
    g_break = false;

    while (inb(0x64) & 0x01) {
        (void)inb(0x60);
    }

    g_set = detect_scancode_set();

    register_interrupt_handler(33, Keyboard::handler);
}

void Keyboard::handler(registers* r) {
    (void)r;

    int guard = 0;
    while (guard++ < 16) {
        uint8_t status = inb(0x64);
        if ((status & 0x01) == 0) break;
        if (status & 0x20) break; // aux (mouse) byte, IRQ12 owns it

        uint8_t scancode = inb(0x60);

        if (g_set == 2) {
            if (scancode == 0xE0) { g_e0 = true; continue; }
            if (scancode == 0xE1) { g_e0 = false; continue; } // pause sequence
            if (scancode == 0xF0) { g_break = true; continue; }

            uint8_t code = translate_set2(scancode, g_e0);
            bool was_break = g_break;
            g_e0 = false;
            g_break = false;

            if (code == 0) continue;
            scancode = was_break ? (uint8_t)(code | 0x80) : code;
        }

        char c = scancode_to_ascii(scancode);
        if (c != 0) push_char(c);
    }
}

char Keyboard::scancode_to_ascii(uint8_t scancode) {
    if (scancode == 0xE0) {
        g_extended = true;
        return 0;
    }

    if (scancode & 0x80) {
        uint8_t release_code = scancode & 0x7F;
        if (release_code == 0x2A || release_code == 0x36) is_shift_pressed = false;
        if (release_code == 0x1D) is_ctrl_pressed = false;
        g_extended = false;
        return 0;
    }

    bool extended = g_extended;
    g_extended = false;

    if (!extended) {
        if (scancode == 0x2A || scancode == 0x36) {
            is_shift_pressed = true;
            return 0;
        }
        if (scancode == 0x1D) {
            is_ctrl_pressed = true;
            return 0;
        }
    }

    if (scancode == 0x48) return KEY_CODE_UP;
    if (scancode == 0x50) return KEY_CODE_DOWN;
    if (scancode == 0x4B) return KEY_CODE_LEFT;
    if (scancode == 0x4D) return KEY_CODE_RIGHT;
    if (scancode == 0x49) return KEY_CODE_PAGE_UP;
    if (scancode == 0x51) return KEY_CODE_PAGE_DOWN;
    if (scancode == 0x47) return KEY_CODE_HOME;
    if (scancode == 0x4F) return KEY_CODE_END;
    if (scancode == 0x53) return KEY_CODE_DELETE;
    if (scancode == 0x01) return KEY_CODE_ESC;

    if (is_ctrl_pressed) {
        if (scancode == 0x26) return KEY_CODE_CTRL_L;
        if (scancode == 0x2E) return KEY_CODE_CTRL_C;
        if (scancode == 0x1F) return KEY_CODE_CTRL_S;   // save in the editor
        if (scancode == 0x10) return KEY_CODE_CTRL_Q;   // quit without saving
    }

    if (!extended && scancode < 128) {
        return is_shift_pressed ? kbd_US_shift[scancode] : kbd_US[scancode];
    }
    return 0;
}

char Keyboard::get_char() {
    SerialConsole::poll();

    uint32_t flags = irq_save();
    char c = 0;
    if (q_count > 0) {
        c = queue[q_tail];
        q_tail = (q_tail + 1) % QUEUE_SIZE;
        q_count--;
    }
    irq_restore(flags);
    return c;
}

char Keyboard::wait_get_char() {
    while (true) {
        char c = get_char();
        if (c != 0) return c;
        asm volatile("hlt");
    }
}

void Keyboard::wait_for_key() {
    while (true) {
        if (get_char() != 0) return;
        asm volatile("hlt");
    }
}

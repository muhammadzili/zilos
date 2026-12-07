#include "drivers/input/keyboard.hpp"
#include "drivers/serial/serial.hpp"
#include "drivers/serial/serial_console.hpp"
#include "utils/ports.hpp"

// --- State Variables ---
bool Keyboard::is_shift_pressed = false;
bool Keyboard::is_ctrl_pressed = false;

char Keyboard::queue[Keyboard::QUEUE_SIZE];
uint32_t Keyboard::q_head = 0;
uint32_t Keyboard::q_tail = 0;
uint32_t Keyboard::q_count = 0;

// extended (0xE0) scancode prefix seen, next byte is a nav/edit key
static bool g_extended = false;

static inline uint32_t irq_save() {
    uint32_t flags;
    asm volatile("pushf; cli; pop %0" : "=r"(flags) :: "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags) {
    asm volatile("push %0; popf" :: "r"(flags) : "memory", "cc");
}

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

/**
 * @brief Interrupt Handler for Keyboard (IRQ 1)
 */
void Keyboard::handler(registers* r) {
    (void)r;

    // drain the 8042 output buffer: one IRQ can cover several bytes
    int guard = 0;
    while ((inb(0x64) & 0x01) && guard++ < 16) {
        uint8_t scancode = inb(0x60);
        char c = scancode_to_ascii(scancode);
        if (c != 0) {
            push_char(c);
        }
    }
}

// --- US QWERTY Keymaps ---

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

/**
 * @brief Initialize the 8042 PS/2 controller and register handler
 */
void Keyboard::initialize() {
    is_shift_pressed = false;
    is_ctrl_pressed = false;
    q_head = q_tail = q_count = 0;
    g_extended = false;

    while (inb(0x64) & 0x01) {
        inb(0x60);
    }

    register_interrupt_handler(33, Keyboard::handler);
}

/**
 * @brief Translate raw scancodes to ASCII characters (or KEY_CODE_*)
 */
char Keyboard::scancode_to_ascii(uint8_t scancode) {
    // 0xE0 prefix: navigation keys, delete, etc.
    if (scancode == 0xE0) {
        g_extended = true;
        return 0;
    }

    if (scancode & 0x80) {
        uint8_t release_code = scancode & 0x7F;
        if (release_code == 0x2A || release_code == 0x36) {
            is_shift_pressed = false;
        }
        if (release_code == 0x1D) {
            is_ctrl_pressed = false;
        }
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
    if (extended && scancode == 0x53) return '\b'; // delete acts as backspace

    // ctrl combos the shell understands
    if (is_ctrl_pressed) {
        if (scancode == 0x26) return KEY_CODE_CTRL_L; // l: redraw
        if (scancode == 0x2E) return KEY_CODE_CTRL_C; // c: cancel line
    }

    if (!extended && scancode < 128) {
        return is_shift_pressed ? kbd_US_shift[scancode] : kbd_US[scancode];
    }
    return 0;
}

/**
 * @brief Non-blocking character fetch (also drains the serial console)
 */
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

/**
 * @brief Blocking character fetch
 */
char Keyboard::wait_get_char() {
    while (true) {
        char c = get_char();
        if (c != 0) return c;
        asm volatile("hlt");
    }
}

/**
 * @brief Blocking wait for any key event
 */
void Keyboard::wait_for_key() {
    while (true) {
        if (get_char() != 0) return;
        asm volatile("hlt");
    }
}
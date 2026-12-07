#include "kernel/panic.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/serial/serial.hpp"

namespace Panic {

static PanicHandler custom_handler = 0;

void set_handler(PanicHandler handler) {
    custom_handler = handler;
}

static const char* exception_names[] = {
    "Divide Error", "Debug", "NMI", "Breakpoint",
    "Overflow", "BOUND Range", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment", "Invalid TSS", "Segment Not Present",
    "Stack Fault", "General Protection", "Page Fault", "Reserved",
    "x87 FPU", "Alignment Check", "Machine Check", "SIMD FP", "Virtualization"
};

const char* exception_name(uint32_t int_no) {
    if (int_no < sizeof(exception_names) / sizeof(exception_names[0])) {
        return exception_names[int_no];
    }
    return "Unknown";
}

void halt(const char* msg) {
    asm volatile ("cli");

    VGA::clear();
    VGA::set_color(12);
    VGA::println("=== KERNEL PANIC ===");
    VGA::println(msg);

    if (custom_handler) {
        custom_handler(msg, 0);
    }

    VGA::println("");
    VGA::println("System halted.");

    // make sure it lands in the serial log too for headless debugging
    Serial::println("");
    Serial::println("=== KERNEL PANIC ===");
    Serial::println(msg);
    Serial::println("System halted.");

    while (true) {
        asm volatile ("hlt");
    }
}

void debug(const char* msg) {
    VGA::set_color(14);
    VGA::print("[DEBUG] ");
    VGA::set_color(15);
    VGA::println(msg);
}

}

// called from the Rust panic handler (rust/src/lib.rs)
extern "C" void zilos_kernel_panic(const char* msg, size_t len) {
    asm volatile ("cli");

    VGA::set_color(12);
    VGA::println("");
    VGA::println("=== KERNEL PANIC (rust) ===");
    for (size_t i = 0; i < len && i < 256; i++) {
        VGA::putchar(msg[i]);
    }
    VGA::println("");
    VGA::println("System halted.");

    Serial::println("");
    Serial::println("=== KERNEL PANIC (rust) ===");
    for (size_t i = 0; i < len && i < 256; i++) {
        Serial::write_char(msg[i]);
    }
    Serial::println("System halted.");

    while (true) {
        asm volatile ("hlt");
    }
}

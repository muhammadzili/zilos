#include "arch/i386/interrupts.hpp"
#include "utils/ports.hpp"
#include "drivers/video/vga.hpp"
#include "kernel/panic.hpp"

static isr_t interrupt_handlers[256];

void register_interrupt_handler(uint8_t n, isr_t handler) {
    interrupt_handlers[n] = handler;
}

extern "C" void isr_handler(registers* r) {
    if (interrupt_handlers[r->int_no] != 0) {
        isr_t handler = interrupt_handlers[r->int_no];
        handler(r);
    } else {
        // an unhandled CPU exception used to just spin with interrupts off,
        // which looked like a silent hang. Print something useful instead.
        char buf[96];
        int p = 0;
        const char* prefix = "Unhandled exception: ";
        for (int i = 0; prefix[i]; i++) buf[p++] = prefix[i];
        VGA::itoa(r->int_no, buf + p, 10);
        while (buf[p]) p++;
        const char* mid = " (";
        for (int i = 0; mid[i]; i++) buf[p++] = mid[i];
        const char* name = Panic::exception_name(r->int_no);
        for (int i = 0; name[i] && p < 70; i++) buf[p++] = name[i];
        buf[p++] = ')';
        buf[p] = '\0';

        VGA::println(buf);

        char detail[64] = "  err=0x00000000 eip=0x00000000";
        VGA::print("  err_code=");
        VGA::print_hex(r->err_code);
        VGA::print(" eip=");
        VGA::println_hex(r->eip);

        (void)detail;
        Panic::halt(buf, r);
    }
}

extern "C" void irq_handler(registers* r) {
    // Send EOI to PIC
    if (r->int_no >= 40) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);

    if (interrupt_handlers[r->int_no] != 0) {
        isr_t handler = interrupt_handlers[r->int_no];
        handler(r);
    }
}

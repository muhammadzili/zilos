#include "arch/i386/timer.hpp"
#include "utils/ports.hpp"
#include "arch/i386/interrupts.hpp"

static uint32_t timer_ticks = 0;
static uint32_t timer_frequency = 100;
static void (*user_handler)(void) = 0;

extern "C" void timer_callback(registers* r) {
    (void)r;
    timer_ticks++;
    if (user_handler) {
        user_handler();
    }
}

void Timer::initialize(uint32_t frequency) {
    if (frequency == 0) frequency = 100;
    timer_frequency = frequency;

    uint32_t divisor = PIT_FREQ / frequency;

    outb(PIT_CMD_PORT, 0x36);
    outb(PIT_CHANNEL_0, divisor & 0xFF);
    outb(PIT_CHANNEL_0, (divisor >> 8) & 0xFF);

    timer_ticks = 0;
    register_interrupt_handler(32, timer_callback);
}

uint32_t Timer::get_ticks() {
    return timer_ticks;
}

uint32_t Timer::get_frequency() {
    return timer_frequency;
}

uint32_t Timer::ms_to_ticks(uint32_t ms) {
    // round up so sleep(1) never returns instantly
    return (uint32_t)(((uint64_t)ms * timer_frequency + 999) / 1000);
}

uint32_t Timer::ticks_to_ms(uint32_t ticks) {
    return (uint32_t)(((uint64_t)ticks * 1000) / timer_frequency);
}

uint32_t Timer::uptime_ms() {
    return ticks_to_ms(timer_ticks);
}

uint32_t Timer::uptime_seconds() {
    return ticks_to_ms(timer_ticks) / 1000;
}

void Timer::sleep_ms(uint32_t ms) {
    if (ms == 0) return;
    uint32_t ticks = ms_to_ticks(ms);
    uint32_t start = timer_ticks;
    while ((uint32_t)(timer_ticks - start) < ticks) {
        asm volatile ("hlt");
    }
}

void Timer::sleep(uint32_t ms) {
    sleep_ms(ms);
}

void Timer::set_handler(void (*handler)(void)) {
    user_handler = handler;
}

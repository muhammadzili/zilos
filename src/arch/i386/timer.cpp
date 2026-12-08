#include "arch/i386/timer.hpp"
#include "utils/ports.hpp"
#include "arch/i386/interrupts.hpp"

// volatile: the tick handler updates it from an irq, and micros() compares
// two reads to detect a tick happening mid-read. without this the compiler may
// reuse a stale value and the clock appears to run backwards.
static volatile uint32_t timer_ticks = 0;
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
    return (uint32_t)timer_ticks;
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
    return ticks_to_ms((uint32_t)timer_ticks);
}

uint32_t Timer::micros() {
    // Read the tick counter and the pit counter as a consistent pair: if a tick
    // elapsed between the two reads the value would jump backwards by up to
    // 10 ms, which made timed deltas underflow (a 64-op heap loop reported as
    // 32 seconds). Retry until both reads see the same tick.
    uint32_t per_tick = PIT_FREQ / timer_frequency;   // counts per tick

    for (int attempt = 0; attempt < 4; attempt++) {
        uint32_t t1 = timer_ticks;

        outb(PIT_CMD_PORT, 0x00);                     // latch channel 0
        uint8_t lo = inb(PIT_CHANNEL_0);
        uint8_t hi = inb(PIT_CHANNEL_0);
        uint16_t count = (uint16_t)(lo | (hi << 8));

        uint32_t t2 = timer_ticks;
        if (t1 != t2) continue;                        // raced with a tick

        uint32_t into = per_tick > count ? per_tick - count : 0;
        if (into > per_tick) into = 0;

        uint64_t total = (uint64_t)t1 * per_tick + into;
        return (uint32_t)((total * 1000000ULL) / PIT_FREQ);
    }

    // fall back to tick resolution
    return (uint32_t)(((uint64_t)(uint32_t)timer_ticks * 1000000ULL) / timer_frequency);
}

uint32_t Timer::uptime_seconds() {
    return ticks_to_ms((uint32_t)timer_ticks) / 1000;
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

#pragma once

#include "utils/types.hpp"

namespace Timer {

const uint32_t PIT_CHANNEL_0 = 0x40;
const uint32_t PIT_CMD_PORT = 0x43;
const uint32_t PIT_FREQ = 1193182;

void initialize(uint32_t frequency);
uint32_t get_ticks();

/// configured PIT frequency in Hz (100 by default)
uint32_t get_frequency();

/// convert between PIT ticks and milliseconds. The old code compared ticks
/// straight against ms, so every sleep was 10x longer than asked.
uint32_t ms_to_ticks(uint32_t ms);
uint32_t ticks_to_ms(uint32_t ticks);

uint32_t uptime_ms();

/// microseconds since boot, 1.19 MHz resolution (pit counter + tick count).
/// the 100 Hz tick alone is far too coarse to time a screen scroll.
uint32_t micros();
uint32_t uptime_seconds();

/// hlt-wait for `ms` milliseconds
void sleep_ms(uint32_t ms);

/// deprecated alias for sleep_ms, kept so old call sites keep working
void sleep(uint32_t ms);

void set_handler(void (*handler)(void));

}

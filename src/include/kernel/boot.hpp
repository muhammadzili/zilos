#pragma once

#include "utils/types.hpp"

/**
 * @file boot.hpp
 * @brief boot attempt counter + safe mode (failover)
 *
 * Kept in CMOS scratch RAM (0x38..0x3F) instead of the disk: it has to survive
 * a reset even when the disk, the VFS or the installer are what is broken.
 * Every value is stored twice (value + inverted copy) so a garbage CMOS read
 * can't put the machine into safe mode by accident.
 *
 * Rules:
 *   - kernel start  : attempt++ ; if attempt > 2 -> safe mode
 *   - reached shell : attempt = 0 (boot counted as good)
 *   - panic         : crash flag set, attempt++ (so a panic loop lands in safe)
 */

namespace Boot {

void initialize();

/// how many consecutive boots without reaching the shell
uint32_t attempts();

/// true when this boot should skip non-essential hardware/installer work
bool safe_mode();

/// called once the shell is up
void mark_ok();

/// called from the panic path, before halting/rebooting
void mark_panic();

/// last panic flag from the previous boot (cleared by mark_ok)
bool crashed_last_boot();

/// reason string for the previous crash, if any
const char* last_panic_reason();
void set_panic_reason(const char* reason);

/// reboot now (keyboard controller reset line)
[[noreturn]] void reboot();

}
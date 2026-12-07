#pragma once

#include "utils/types.hpp"

/**
 * @file log.hpp
 * @brief kernel boot log ring buffer (what `dmesg` prints)
 *
 * Previously `dmesg` printed a hardcoded string. Now boot steps actually log
 * into a ring buffer with a timestamp taken from the PIT, and dmesg dumps it.
 */

namespace Log {

const uint32_t MAX_LINES = 48;
const uint32_t MAX_LEN = 72;

struct Line {
    uint32_t ms;         // uptime in milliseconds when it was logged
    char text[MAX_LEN];
};

void initialize();

/// append a line (timestamped with the current PIT uptime)
void add(const char* msg);

/// number of lines currently stored
uint32_t count();

/// print every stored line to VGA (and therefore serial)
void dump();

}

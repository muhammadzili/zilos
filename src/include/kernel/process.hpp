#pragma once

#include "utils/types.hpp"

/**
 * @file process.hpp
 * @brief read/kill view of the task table
 *
 * Thin layer over the scheduler so programs (the task manager, scripts, future
 * packages) do not poke PCB fields directly. This is the "process library":
 * enumerate, look up, signal.
 */

namespace Process {

enum State {
    STATE_DEAD    = 4,
    STATE_BLOCKED = 3,
    STATE_READY   = 2,
    STATE_RUNNING = 1
};

struct Info {
    uint32_t pid;
    char name[32];
    uint32_t state;      // State
    uint32_t ticks;      // total ticks on CPU
    uint32_t slice;      // time slice
    uint32_t stack;      // stack base, 0 for kernel threads
    uint32_t mem_kb;
    bool kernel;
};

/// number of task slots in use (including IDLE and dead slots)
uint32_t count();

/// fill `out` with the task at table index `index`. false when out of range.
bool at(uint32_t index, Info* out);

/// find by pid
bool find(uint32_t pid, Info* out);

/// send SIGKILL, refuses pid 0/1 (IDLE)
bool kill(uint32_t pid);

const char* state_name(uint32_t state);

/// short single letter state for compact tables: R S B D
char state_char(uint32_t state);

}
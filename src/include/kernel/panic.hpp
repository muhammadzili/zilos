#pragma once

#include "utils/types.hpp"
#include "arch/i386/interrupts.hpp"

/**
 * @file panic.hpp
 * @brief kernel panic mode
 *
 * A panic has to answer three questions: what died, where, and how to get out.
 * The panic screen dumps the CPU state, mirrors it to COM1 and to
 * /var/log/panic.log, records the failure in CMOS (so the next boot can come up
 * in safe mode) and then waits for R (reboot) or H (halt).
 */

namespace Panic {

struct RegisterState {
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t gs, fs, es, ds;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
};

typedef void (*PanicHandler)(const char* msg, RegisterState* regs);

void set_handler(PanicHandler handler);
void debug(const char* msg);

/// stop with a message and no register context
[[noreturn]] void halt(const char* msg);

/// stop from an exception, with the CPU state
[[noreturn]] void halt(const char* msg, registers* regs);

/// give up from normal code (the `panic` command uses this)
[[noreturn]] void raise(const char* msg, const char* where);

const char* exception_name(uint32_t int_no);

}
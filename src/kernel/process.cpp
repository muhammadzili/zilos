#include "kernel/process.hpp"
#include "kernel/scheduler.hpp"

namespace Process {

static void copy_name(char* dst, const char* src) {
    int i = 0;
    while (src[i] && i < 31) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

uint32_t count() {
    return get_task_count();
}

bool at(uint32_t index, Info* out) {
    if (!out || index >= get_task_count()) return false;

    PCB* tasks = get_all_tasks();
    PCB* t = &tasks[index];

    out->pid = t->pid;
    copy_name(out->name, t->name);
    out->state = t->state;
    out->ticks = t->total_ticks;
    out->slice = t->time_slice;
    out->stack = t->stack_base;
    out->mem_kb = t->stack_base ? 4 : 0; // one page of stack per task
    out->kernel = t->kernel_mode;
    return true;
}

bool find(uint32_t pid, Info* out) {
    uint32_t n = count();
    Info tmp;
    for (uint32_t i = 0; i < n; i++) {
        if (at(i, &tmp) && tmp.pid == pid) {
            if (out) *out = tmp;
            return true;
        }
    }
    return false;
}

bool kill(uint32_t pid) {
    if (pid == 0 || pid == 1) return false; // IDLE never dies
    return kill_task(pid);
}

const char* state_name(uint32_t state) {
    switch (state) {
        case STATE_RUNNING: return "running";
        case STATE_READY:   return "ready";
        case STATE_BLOCKED: return "blocked";
        case STATE_DEAD:    return "dead";
        default:            return "?";
    }
}

char state_char(uint32_t state) {
    switch (state) {
        case STATE_RUNNING: return 'R';
        case STATE_READY:   return 'R';
        case STATE_BLOCKED: return 'S';
        case STATE_DEAD:    return 'D';
        default:            return '?';
    }
}

}
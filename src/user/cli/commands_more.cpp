/**
 * @file commands_more.cpp
 * @brief pkg, tasks, panic, hw, mouse, run + the script runner
 *
 * Split out of commands.cpp so the dispatcher stays readable. Everything here
 * is a Commands member, so it has access to the private helpers.
 */

#include "user/cli/commands.hpp"
#include "user/cli/pkg.hpp"
#include "user/cli/shell.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/storage/ata.hpp"
#include "drivers/net/rtl8139.hpp"
#include "drivers/rtc/rtc.hpp"
#include "kernel/process.hpp"
#include "kernel/boot.hpp"
#include "kernel/panic.hpp"
#include "kernel/scheduler.hpp"
#include "kernel/memory.hpp"
#include "arch/i386/timer.hpp"
#include "fs/vfs.hpp"
#include "fs/config.hpp"
#include "rust/zilos_rust.hpp"
#include "utils/version.hpp"

extern uint32_t system_ram_mb;

// --- tiny helpers ----------------------------------------------------------

static int m_len(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static bool m_eq(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

// first word of args, rest goes to `rest`
static void split_first(const char* args, char* first, int flen, const char** rest) {
    int i = 0;
    while (args[i] == ' ') i++;
    int p = 0;
    while (args[i] && args[i] != ' ' && p < flen - 1) first[p++] = args[i++];
    first[p] = '\0';
    while (args[i] == ' ') i++;
    *rest = args + i;
}

// --- pkg -------------------------------------------------------------------

void Commands::cmd_pkg(const char* args) {
    char sub[24];
    const char* rest = 0;
    split_first(args ? args : "", sub, sizeof(sub), &rest);

    if (!sub[0] || m_eq(sub, "help")) {
        VGA::print("usage: pkg <cmd>");
        VGA::println("");
        VGA::println("  update      fetch index");
        VGA::println("  list        installed");
        VGA::println("  avail       index (* installed)");
        VGA::println("  search <t>  search");
        VGA::println("  info <p>    details");
        VGA::println("  install <p> download+install");
        VGA::println("  remove <p>  uninstall");
        VGA::println("  repo        show repo url");
        VGA::println("  repo <url>  set it (/etc/pkg/repo.conf)");
        return;
    }

    if (m_eq(sub, "update")) { Pkg::update(); return; }
    if (m_eq(sub, "list")) { Pkg::list(); return; }
    if (m_eq(sub, "avail")) { Pkg::available(); return; }

    if (m_eq(sub, "search")) { Pkg::search(rest); return; }
    if (m_eq(sub, "info")) { Pkg::info(rest); return; }
    if (m_eq(sub, "install")) { Pkg::install(rest); return; }
    if (m_eq(sub, "remove") || m_eq(sub, "uninstall")) { Pkg::remove(rest); return; }

    if (m_eq(sub, "repo")) {
        if (rest && rest[0]) {
            Pkg::set_repo(rest);
        } else {
            VGA::print("repository: ");
            VGA::println(Pkg::repo_url());
        }
        return;
    }

    VGA::print("pkg: ? ");
    VGA::println(sub);
}

// --- tasks (task manager) --------------------------------------------------

void Commands::cmd_tasks() {
    int selected = 0;
    char status[64];
    status[0] = '\0';

    while (true) {
        uint32_t n = Process::count();
        if (n == 0) n = 1;
        if (selected >= (int)n) selected = (int)n - 1;
        if (selected < 0) selected = 0;

        VGA::clear();

        VGA::set_color(VGA::entry_color(0, 7));
        VGA::print(" tasks ");
        char buf[16];
        VGA::itoa(Process::count(), buf, 10);
        VGA::print(buf);
        VGA::print(" tasks");
        int pad = 34 - m_len(buf);
        for (int i = 0; i < pad; i++) VGA::print(" ");
        VGA::print("up/down  k kill  r refresh  q quit");
        VGA::println("");
        VGA::set_color(VGA::entry_color(7, 0));

        VGA::println("  PID  S  NAME             CPU ticks   MEM   FLAGS");
        VGA::println("  -------------------------------------------------");

        Process::Info info;
        for (uint32_t i = 0; i < Process::count(); i++) {
            if (!Process::at(i, &info)) continue;

            char pid[8];
            VGA::itoa(info.pid, pid, 10);

            char line[80];
            int p = 0;
            line[p++] = (int)i == selected ? '>' : ' ';
            line[p++] = ' ';
            for (int k = 0; pid[k]; k++) line[p++] = pid[k];
            while (p < 6) line[p++] = ' ';
            line[p++] = ' ';
            line[p++] = Process::state_char(info.state);
            line[p++] = ' ';
            line[p++] = ' ';
            for (int k = 0; info.name[k] && p < 33; k++) line[p++] = info.name[k];
            while (p < 33) line[p++] = ' ';
            char num[12];
            VGA::itoa(info.ticks, num, 10);
            for (int k = 0; num[k] && p < 44; k++) line[p++] = num[k];
            while (p < 44) line[p++] = ' ';
            VGA::itoa(info.mem_kb, num, 10);
            for (int k = 0; num[k] && p < 49; k++) line[p++] = num[k];
            while (p < 49) line[p++] = ' ';
            const char* flags = info.kernel ? "kernel" : "user";
            for (int k = 0; flags[k] && p < 78; k++) line[p++] = flags[k];
            line[p] = '\0';

            if ((int)i == selected) VGA::set_color(VGA::entry_color(0, 3));
            VGA::println(line);
            if ((int)i == selected) VGA::set_color(VGA::entry_color(7, 0));
        }

        VGA::println("");
        if (status[0]) {
            VGA::set_color(VGA::entry_color(14, 0));
            VGA::println(status);
            VGA::set_color(VGA::entry_color(7, 0));
        } else {
            VGA::println("note: no ctx switch yet, counters only");
        }

        char c = Keyboard::wait_get_char();

        if (c == 'q' || c == KEY_CODE_ESC) {
            VGA::clear();
            return;
        }
        if (c == KEY_CODE_UP) {
            selected = selected > 0 ? selected - 1 : (int)Process::count() - 1;
            continue;
        }
        if (c == KEY_CODE_DOWN) {
            selected = (selected + 1) % (int)(Process::count() ? Process::count() : 1);
            continue;
        }
        if (c == 'k') {
            Process::Info target;
            if (Process::at((uint32_t)selected, &target)) {
                char msg[64];
                int p = 0;
                const char* pre = "killing ";
                for (int i = 0; pre[i]; i++) msg[p++] = pre[i];
                for (int i = 0; target.name[i] && p < 50; i++) msg[p++] = target.name[i];
                msg[p] = '\0';

                if (Process::kill(target.pid)) {
                    char tail[] = ": done";
                    for (int i = 0; tail[i] && p < 62; i++) msg[p++] = tail[i];
                    msg[p] = '\0';
                } else {
                    char tail[] = ": refused (idle or invalid)";
                    for (int i = 0; tail[i] && p < 62; i++) msg[p++] = tail[i];
                    msg[p] = '\0';
                }
                int k = 0;
                while (msg[k] && k < 63) { status[k] = msg[k]; k++; }
                status[k] = '\0';
            }
            continue;
        }
        if (c == 'r') {
            status[0] = '\0';
            continue;
        }
    }
}

// --- panic / boot / hardware ----------------------------------------------

void Commands::cmd_panic(const char* args) {
    if (args && args[0] && m_eq(args, "log")) {
        char buf[1024];
        if (Pkg::read_text_file("/var/log/panic.log", buf, sizeof(buf)) && buf[0]) {
            VGA::println(buf);
        } else {
            VGA::println("no panic log");
        }
        return;
    }

    if (args && args[0] && m_eq(args, "trap")) {
        VGA::println("panic: ud2");
        asm volatile("ud2");
        return;
    }

    if (!args || !args[0]) {
        VGA::println("usage: panic <msg>   stop + show panic screen");
        VGA::println("       panic trap    fault on purpose, full dump");
        VGA::println("       panic log     last panic from disk");
        return;
    }

    Panic::raise(args, "shell");
}

void Commands::cmd_hw() {
    char buf[16];

    VGA::println("mem");
    VGA::print("  ram     ");
    VGA::itoa(system_ram_mb, buf, 10);
    VGA::print(buf);
    VGA::println(" mb");

    VGA::print("  frames  ");
    VGA::itoa(Memory::PMM::get_free_frames(), buf, 10);
    VGA::print(buf);
    VGA::print(" free / ");
    VGA::itoa(Memory::PMM::get_total_frames(), buf, 10);
    VGA::print(buf);
    VGA::println(" total");

    VGA::print("  heap    ");
    VGA::itoa(Memory::Heap::get_used(), buf, 10);
    VGA::print(buf);
    VGA::print(" used / ");
    VGA::itoa(Memory::Heap::get_size(), buf, 10);
    VGA::print(buf);
    VGA::println("");

    VGA::println("");
    VGA::println("video");
    VGA::print("  mode    ");
    VGA::println(VGA::video_kind());
    VGA::print("  base    0x");
    VGA::print_hex(VGA::video_base());
    VGA::println("");

    VGA::println("");
    VGA::println("input");
    VGA::print("  kbd     set ");
    VGA::itoa(Keyboard::set(), buf, 10);
    VGA::print(buf);
    VGA::println(" (ps/2)");
    VGA::print("  mouse   ");
    VGA::println(Mouse::present() ? (Mouse::wheel_seen() ? "ps/2 aux + wheel (irq12)" : "ps/2 aux (irq12)") : "none");

    VGA::println("");
    VGA::println("io");
    VGA::print("  ata     ");
    VGA::println(ATA::is_present() ? "pio lba28" : "none");
    VGA::print("  nic     ");
    VGA::println(RTL8139::is_available() ? "rtl8139" : "none");

    VGA::println("");
    VGA::println("boot");
    VGA::print("  tries   ");
    VGA::itoa(Boot::attempts(), buf, 10);
    VGA::print(buf);
    VGA::println(" (3 = safe mode)");
    VGA::print("  safe    ");
    VGA::println(Boot::safe_mode() ? "yes" : "no");
    VGA::print("  crashed ");
    VGA::println(Boot::crashed_last_boot() ? "yes" : "no");
    VGA::print("  log     ");
    VGA::println(VFS::get_file("/var/log/panic.log") ? "present" : "none");

    VGA::println("");
    VGA::print("rust    ");
    VGA::println(zilos_rust_available() ? zilos_rust_version() : "not linked");
}

// copy the first word of `in` into `out` and return the rest (skipping spaces)
static const char* m_first(const char* in, char* out, size_t max) {
    size_t n = 0;
    while (in && *in == ' ') in++;
    while (in && *in && *in != ' ' && n + 1 < max) out[n++] = *in++;
    out[n] = '\0';
    while (in && *in == ' ') in++;
    return in ? in : "";
}

void Commands::cmd_mouse(const char* args) {
    char sub[16];
    const char* rest = m_first(args, sub, sizeof(sub));

    if (sub[0] && m_eq(sub, "on")) {
        Mouse::set_pointer(true);
        VGA::println("mouse: pointer on");
        return;
    }
    if (sub[0] && m_eq(sub, "off")) {
        Mouse::set_pointer(false);
        VGA::println("mouse: pointer off");
        return;
    }
    if (sub[0] && m_eq(sub, "reset")) {
        // re-runs the 8042 + device bring-up: use it when the pointer stops
        // moving (a hypervisor can drop the device when it grabs the mouse)
        bool ok = Mouse::reset();
        VGA::println(ok ? "mouse: reset ok" : "mouse: reset failed");
        return;
    }
    if (sub[0] && m_eq(sub, "speed")) {
        int v = 0;
        const char* p = rest;
        while (*p && (*p < '0' || *p > '9')) p++;
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
        if (v < 1 || v > 10) {
            VGA::println("usage: mouse speed 1..10");
            return;
        }
        Mouse::set_speed((uint32_t)v);
        VGA::print("mouse: speed ");
        char b[8];
        VGA::itoa(Mouse::speed(), b, 10);
        VGA::println(b);
        return;
    }

    if (!Mouse::present()) {
        VGA::println("mouse: none");
        return;
    }

    char buf[16];
    VGA::print("mouse  x=");
    VGA::itoa(Mouse::x(), buf, 10);
    VGA::print(buf);
    VGA::print(" y=");
    VGA::itoa(Mouse::y(), buf, 10);
    VGA::print(buf);
    VGA::print("  btn=");
    VGA::print(Mouse::left() ? "L" : "-");
    VGA::println(Mouse::right() ? "R" : "-");

    VGA::print("device ");
    uint8_t id = Mouse::device_id();
    if (id == 0x03) VGA::print("ps/2 + wheel");
    else if (id == 0x04) VGA::print("ps/2 5 button");
    else VGA::print("ps/2 standard");
    VGA::println(Mouse::silent() ? "  (silent, run mouse reset)" : "");

    VGA::print("packets ");
    VGA::itoa(Mouse::packets(), buf, 10);
    VGA::print(buf);
    VGA::print("  resync ");
    VGA::itoa(Mouse::resyncs(), buf, 10);
    VGA::print(buf);
    VGA::print("  speed ");
    VGA::itoa(Mouse::speed(), buf, 10);
    VGA::println(buf);

    VGA::print("pointer ");
    if (Mouse::pointer_enabled()) VGA::println("on");
    else VGA::println("off  (mouse on | off | reset | speed 1..10)");
}

// --- script runner ---------------------------------------------------------

static int g_script_depth = 0;

// replace $0, $* and $1..$9 in a line
static void expand_args(const char* line, const char* name, const char* args, char* out, int max) {
    int o = 0;
    for (int i = 0; line[i] && o < max - 1; i++) {
        if (line[i] != '$') {
            out[o++] = line[i];
            continue;
        }

        char next = line[i + 1];
        if (next == '*') {
            for (int k = 0; args[k] && o < max - 1; k++) out[o++] = args[k];
            i++;
        } else if (next == '0') {
            for (int k = 0; name[k] && o < max - 1; k++) out[o++] = name[k];
            i++;
        } else if (next >= '1' && next <= '9') {
            int want = next - '0';
            const char* p = args;
            int idx = 1;
            while (*p) {
                while (*p == ' ') p++;
                if (!*p) break;
                const char* end = p;
                while (*end && *end != ' ') end++;
                if (idx == want) {
                    for (const char* c = p; c < end && o < max - 1; c++) out[o++] = *c;
                    break;
                }
                p = end;
                idx++;
            }
            i++;
        } else {
            out[o++] = line[i];
        }
    }
    out[o] = '\0';
}

// run /bin/<name> line by line. Returns false when there is no such script.
bool Commands::run_script(const char* name, const char* args) {
    char path[64];
    int p = 0;
    const char* prefix = "/bin/";
    for (int i = 0; prefix[i]; i++) path[p++] = prefix[i];
    for (int i = 0; name[i] && p < 62; i++) path[p++] = name[i];
    path[p] = '\0';

    VFile* f = VFS::get_file(path);
    if (!f || f->is_dir) return false;

    if (g_script_depth >= 3) {
        VGA::println("sh: too deep");
        return true;
    }
    g_script_depth++;

    const char* line = f->content;
    while (*line) {
        const char* eol = line;
        while (*eol && *eol != '\n') eol++;

        // trim
        const char* b = line;
        while (b < eol && (*b == ' ' || *b == '\t' || *b == '\r')) b++;
        const char* e = eol;
        while (e > b && (e[-1] == ' ' || e[-1] == '\r')) e--;

        if (e > b && *b != '#') {
            char raw[192];
            int rn = 0;
            for (const char* c = b; c < e && rn < (int)sizeof(raw) - 1; c++) raw[rn++] = *c;
            raw[rn] = '\0';

            char expanded[192];
            expand_args(raw, name, args ? args : "", expanded, sizeof(expanded));

            // split command / args
            char cmd[64];
            int c = 0;
            const char* q = expanded;
            while (*q && *q != ' ' && c < 63) cmd[c++] = *q++;
            cmd[c] = '\0';
            while (*q == ' ') q++;

            if (cmd[0]) {
                if (m_eq(cmd, "run")) {
                    VGA::println("sh: no nested run");
                } else {
                    Commands::execute(cmd, q);
                }
            }
        }

        line = (*eol == '\n') ? eol + 1 : eol;
    }

    g_script_depth--;
    return true;
}

// -------------------------------------------------------------------- pager
// less/more, the linux way: 23 lines a page, space/n for the next page, b/p
// back, g/G for the ends, q or esc to quit. Lines are counted, not wrapped, so
// a long line is cut like it would be on a terminal that does not wrap.
void Commands::cmd_less(const char* args) {
    char sub[64];
    const char* rest = m_first(args, sub, sizeof(sub));
    const char* name = sub[0] ? (rest && rest[0] ? rest : sub) : 0;
    if (!name || !name[0]) {
        VGA::println("usage: less <file>");
        return;
    }

    VFile* f = VFS::get_file(name);
    if (!f || f->is_dir) {
        VGA::println("less: not found");
        return;
    }

    // line starts, so paging backwards is cheap
    static const int MAX_L = 256;
    static uint32_t starts[MAX_L + 1];
    int lines = 0;
    starts[0] = 0;
    for (size_t i = 0; i < f->size && lines < MAX_L; i++) {
        if (f->content[i] == '\n') {
            lines++;
            starts[lines] = (uint32_t)(i + 1);
        }
    }
    if (lines == 0 || starts[lines] < f->size) {
        if (lines < MAX_L) {
            lines++;
            starts[lines] = (uint32_t)f->size;
        }
    }
    if (lines == 0) {
        VGA::println("less: empty file");
        return;
    }

    const int PAGE = 22;      // one row stays for the prompt
    int top = 0;

    while (true) {
        VGA::clear();

        int printed = 0;
        for (int l = top; l < lines && printed < PAGE; l++) {
            size_t a = starts[l];
            size_t b = (l + 1 <= lines) ? starts[l + 1] : f->size;
            if (b > f->size) b = f->size;
            size_t n = b > a ? b - a : 0;
            if (n > 0 && f->content[b - 1] == '\n') n--;
            for (size_t i = 0; i < n && i < 79; i++) VGA::putchar(f->content[a + i]);
            VGA::println("");
            printed++;
        }

        int last = top + printed;
        VGA::print(f->name);
        VGA::print(last >= lines ? "  end" : "  more");
        VGA::print("  (space next   b back   g top   q quit)");
        VGA::sync_cursor();

        char c = Keyboard::wait_get_char();
        if (c == 'q' || c == KEY_CODE_ESC || c == KEY_CODE_CTRL_C) break;
        if (c == ' ' || c == 'n' || c == '\n' || c == KEY_CODE_DOWN) {
            if (last < lines) top = last;
        } else if (c == 'b' || c == 'p' || c == KEY_CODE_UP) {
            top = top > PAGE ? top - PAGE : 0;
        } else if (c == 'g' || c == KEY_CODE_HOME) {
            top = 0;
        } else if (c == 'G' || c == KEY_CODE_END) {
            top = lines > PAGE ? lines - PAGE : 0;
        } else if (c == KEY_CODE_PAGE_DOWN) {
            int n = top + PAGE;
            top = (n < lines) ? n : (lines > PAGE ? lines - PAGE : 0);
        } else if (c == KEY_CODE_PAGE_UP) {
            top = top > PAGE ? top - PAGE : 0;
        }
    }

    VGA::clear();
}

// ------------------------------------------------------------------ kbench
// Times the kernel's hot paths with the 100 Hz tick (sub-millisecond work is
// repeated until it takes at least 20 ms, so the numbers are stable).
void Commands::cmd_kbench() {
    char buf[24];
    uint16_t* screen = (uint16_t*)VGA::video_base();
    const uint32_t W = 80;
    const uint32_t H = 25;
    const uint16_t blank = (uint16_t)(' ' | (0x07 << 8));

    // --- scroll: the old per-cell loop vs rep movsw, 200 lines each ---
    uint32_t t0 = Timer::uptime_ms();
    for (uint32_t n = 0; n < 200; n++) {
        for (uint32_t y = 1; y < H; y++) {
            for (uint32_t x = 0; x < W; x++) {
                screen[(y - 1) * W + x] = screen[y * W + x];
            }
        }
        for (uint32_t x = 0; x < W; x++) screen[(H - 1) * W + x] = blank;
    }
    uint32_t old_ms = Timer::uptime_ms() - t0;

    t0 = Timer::uptime_ms();
    for (uint32_t n = 0; n < 200; n++) {
        uint32_t dst = VGA::video_base();
        uint32_t src = dst + W * 2;
        uint32_t words = (H - 1) * W;
        asm volatile("cld; rep movsw" : "+D"(dst), "+S"(src), "+c"(words) : : "memory");
        dst = VGA::video_base() + (H - 1) * W * 2;
        words = W;
        asm volatile("cld; rep stosw" : "+D"(dst), "+c"(words) : "a"(blank) : "memory");
    }
    uint32_t new_ms = Timer::uptime_ms() - t0;

    VGA::print("scroll  old ");
    VGA::itoa(old_ms ? (200 * 1000u) / old_ms : 0, buf, 10);
    VGA::print(buf);
    VGA::print(" lines/s   new ");
    VGA::itoa(new_ms ? (200 * 1000u) / new_ms : 0, buf, 10);
    VGA::print(buf);
    VGA::print(" lines/s");
    if (new_ms > 0 && old_ms > 0) {
        VGA::print("  (");
        VGA::itoa(old_ms / new_ms, buf, 10);
        VGA::print(buf);
        VGA::print(".");
        VGA::itoa((old_ms * 10 / new_ms) % 10, buf, 10);
        VGA::print(buf);
        VGA::print("x)");
    }
    VGA::println("");

    // --- pmm: alloc+free pairs until 20 ms have passed ---
    t0 = Timer::uptime_ms();
    uint32_t pairs = 0;
    while (Timer::uptime_ms() - t0 < 20) {
        for (int i = 0; i < 200; i++) {
            void* f = Memory::PMM::allocate_frame();
            if (f) { Memory::PMM::free_frame(f); pairs++; }
        }
    }
    uint32_t pmm_ms = Timer::uptime_ms() - t0;
    VGA::print("pmm     ");
    VGA::itoa(pmm_ms ? (pairs * 1000u) / pmm_ms : 0, buf, 10);
    VGA::print(buf);
    VGA::print(" alloc+free/s (");
    VGA::itoa(pairs, buf, 10);
    VGA::print(buf);
    VGA::println(" pairs)");

    // --- heap: 64 byte blocks, 32 at a time, until 20 ms ---
    t0 = Timer::uptime_ms();
    void* blocks[32];
    uint32_t ops = 0;
    uint32_t best = 0;
    while (Timer::uptime_ms() - t0 < 20) {
        int got = 0;
        for (int i = 0; i < 32; i++) {
            blocks[i] = Memory::Heap::allocate(64);
            if (!blocks[i]) break;
            got++;
        }
        if ((uint32_t)got > best) best = (uint32_t)got;
        for (int i = 0; i < got; i++) Memory::Heap::free(blocks[i]);
        ops += (uint32_t)got * 2;
    }
    uint32_t heap_ms = Timer::uptime_ms() - t0;
    VGA::print("heap    ");
    VGA::itoa(heap_ms ? (ops * 1000u) / heap_ms : 0, buf, 10);
    VGA::print(buf);
    VGA::print(" ops/s (");
    VGA::itoa(best, buf, 10);
    VGA::print(buf);
    VGA::print("/32 blocks, ");
    VGA::itoa(Memory::Heap::get_free(), buf, 10);
    VGA::print(buf);
    VGA::println(" b free)");
}

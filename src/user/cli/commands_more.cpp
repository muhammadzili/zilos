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
        VGA::println("usage: pkg <command> [args]");
        VGA::println("  update            fetch the package index");
        VGA::println("  list              installed packages");
        VGA::println("  avail             everything in the index (* = installed)");
        VGA::println("  search <text>     search names and summaries");
        VGA::println("  info <pkg>        package details");
        VGA::println("  install <pkg>     download and install");
        VGA::println("  remove <pkg>      uninstall");
        VGA::println("  repo              show the repository url");
        VGA::println("  repo <url>        change it (also /etc/pkg/repo.conf)");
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

    VGA::print("pkg: unknown command: ");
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
            VGA::println("no scheduler context switch yet: tasks here are bookkeeping");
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
        VGA::println("panic: triggering an invalid opcode (#ud) on purpose");
        asm volatile("ud2");
        return;
    }

    if (!args || !args[0]) {
        VGA::println("usage: panic <message>   stop the kernel, show the panic screen");
        VGA::println("       panic trap        fault on purpose (#ud), full register dump");
        VGA::println("       panic log         last panic from /var/log/panic.log");
        return;
    }

    Panic::raise(args, "shell");
}

void Commands::cmd_hw() {
    char buf[16];

    VGA::println("cpu / memory");
    VGA::print("  ram        : ");
    VGA::itoa(system_ram_mb, buf, 10);
    VGA::print(buf);
    VGA::println(" mb");

    VGA::print("  frames     : ");
    VGA::itoa(Memory::PMM::get_free_frames(), buf, 10);
    VGA::print(buf);
    VGA::print(" free / ");
    VGA::itoa(Memory::PMM::get_total_frames(), buf, 10);
    VGA::print(buf);
    VGA::println(" total");

    VGA::print("  heap       : ");
    VGA::itoa(Memory::Heap::get_used(), buf, 10);
    VGA::print(buf);
    VGA::print(" used / ");
    VGA::itoa(Memory::Heap::get_size(), buf, 10);
    VGA::print(buf);
    VGA::println(" bytes");

    VGA::println("");
    VGA::println("video");
    VGA::print("  mode       : ");
    VGA::println(VGA::video_kind());
    VGA::print("  base       : 0x");
    VGA::print_hex(VGA::video_base());
    VGA::println("");

    VGA::println("");
    VGA::println("input");
    VGA::print("  keyboard   : set ");
    VGA::itoa(Keyboard::set(), buf, 10);
    VGA::print(buf);
    VGA::println(" (ps/2, irq1)");
    VGA::print("  mouse      : ");
    VGA::println(Mouse::present() ? "ps/2 aux present (irq12)" : "not detected");

    VGA::println("");
    VGA::println("storage / network");
    VGA::print("  ata        : ");
    VGA::println(ATA::is_present() ? "present (pio, lba28)" : "none");
    VGA::print("  nic        : ");
    VGA::println(RTL8139::is_available() ? "rtl8139" : "none");

    VGA::println("");
    VGA::println("boot");
    VGA::print("  attempts   : ");
    VGA::itoa(Boot::attempts(), buf, 10);
    VGA::print(buf);
    VGA::println(" (3 fails -> safe mode)");
    VGA::print("  safe mode  : ");
    VGA::println(Boot::safe_mode() ? "yes" : "no");
    VGA::print("  last crash : ");
    VGA::println(Boot::crashed_last_boot() ? "yes" : "no");
    VGA::print("  panic log  : ");
    VGA::println(VFS::get_file("/var/log/panic.log") ? "present" : "none");

    VGA::println("");
    VGA::print("rust core  : ");
    VGA::println(zilos_rust_available() ? zilos_rust_version() : "not linked");
}

void Commands::cmd_mouse(const char* args) {
    if (args && args[0] && m_eq(args, "on")) {
        Mouse::set_pointer(true);
        VGA::println("mouse: pointer on (text mode block)");
        return;
    }
    if (args && args[0] && m_eq(args, "off")) {
        Mouse::set_pointer(false);
        VGA::println("mouse: pointer off");
        return;
    }

    if (!Mouse::present()) {
        VGA::println("mouse: no ps/2 aux device");
        return;
    }

    char buf[16];
    VGA::print("mouse: x=");
    VGA::itoa(Mouse::x(), buf, 10);
    VGA::print(buf);
    VGA::print(" y=");
    VGA::itoa(Mouse::y(), buf, 10);
    VGA::print(buf);
    VGA::print(" buttons=");
    VGA::print(Mouse::left() ? "L" : "-");
    VGA::println(Mouse::right() ? "R" : "-");
    VGA::print("pointer: ");
    VGA::println(Mouse::pointer_enabled() ? "on" : "off (mouse on)");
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
        VGA::println("sh: script nesting too deep");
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
                    VGA::println("sh: nested run is not allowed");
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
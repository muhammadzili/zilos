#include "user/cli/shell.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "user/cli/commands.hpp"
#include "utils/version.hpp"
#include "fs/vfs.hpp"
#include "kernel/boot.hpp"
#include "arch/i386/timer.hpp"

char Shell::buffer[BUFFER_SIZE];
size_t Shell::buffer_pos = 0;
const char* Shell::prompt = "zilos> ";
bool Shell::gui_mode = false;
bool Shell::should_exit = false;
char Shell::prompt_buf[64];
char Shell::history[MAX_HISTORY][BUFFER_SIZE];
size_t Shell::history_count = 0;
size_t Shell::history_walk = 0;

static bool shell_strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

static void shell_strcpy(char* dst, const char* src) {
    while (*src) *dst++ = *src++;
    *dst = '\0';
}

void Shell::init() {
    gui_mode = false;
    should_exit = false;
    buffer_pos = 0;
    history_walk = 0;
    prompt = "zilos> ";

    VGA::clear();

    VGA::set_color(VGA::entry_color(11, 0));
    VGA::print("zilOS ");
    VGA::print(ZILOS_VERSION_FULL);
    VGA::println("");
    VGA::set_color(VGA::entry_color(7, 0));

    // /etc/motd is a package-installable file; keep the default short
    VFile* motd = VFS::get_file("/etc/motd");
    if (motd && !motd->is_dir && motd->size > 0) {
        VGA::println(motd->content);
    } else {
        VGA::println("help for commands, pkg update for packages");
    }
    VGA::println("");
    print_prompt();
}

void Shell::init_gui_mode(const char* username) {
    gui_mode = true;
    should_exit = false;
    buffer_pos = 0;
    history_walk = 0;

    // build prompt: "username@zilos> " idc if it overflows if name is long
    int i = 0;
    for (int j = 0; username && username[j] && i < 50; j++) {
        prompt_buf[i++] = username[j];
    }
    const char* suffix = "@zilos> ";
    for (int j = 0; suffix[j] && i < 62; j++) {
        prompt_buf[i++] = suffix[j];
    }
    prompt_buf[i] = '\0';
    prompt = prompt_buf;

    print_prompt();
}

void Shell::print_prompt() {
    VGA::print(prompt);
}

// --- command history -------------------------------------------------------

void Shell::remember_command() {
    if (buffer_pos == 0) return;

    // don't store the same command twice in a row
    if (history_count > 0) {
        size_t prev = (history_count - 1) % MAX_HISTORY;
        if (shell_strcmp(history[prev], buffer)) return;
    }

    shell_strcpy(history[history_count % MAX_HISTORY], buffer);
    history_count++;
    history_walk = 0;
}

// erase what the user typed and drop the cursor back to the prompt
void Shell::clear_line() {
    while (buffer_pos > 0) {
        VGA::putchar('\b');
        buffer_pos--;
    }
    buffer_pos = 0;
}

void Shell::recall_history(int steps_back) {
    size_t stored = history_count > MAX_HISTORY ? MAX_HISTORY : history_count;

    if (steps_back < 0) steps_back = 0;
    if ((size_t)steps_back > stored) steps_back = (int)stored;

    clear_line();

    if (steps_back == 0) {
        return; // back to an empty line
    }

    size_t idx = (history_count - (size_t)steps_back) % MAX_HISTORY;
    shell_strcpy(buffer, history[idx]);
    while (buffer[buffer_pos]) buffer_pos++;
    VGA::print(buffer);
}

// --- input handling --------------------------------------------------------

// execute_command: handle parsing and running the user input fr
void Shell::execute_command() {
    buffer[buffer_pos] = '\0';

    if (buffer_pos == 0) {
        print_prompt();
        return;
    }

    remember_command();

    // split command and args; ts is crude but works
    char cmd[BUFFER_SIZE];
    char args[BUFFER_SIZE];
    cmd[0] = '\0';
    args[0] = '\0';

    size_t i = 0;
    while (i < buffer_pos && buffer[i] != ' ') {
        cmd[i] = buffer[i];
        i++;
    }
    cmd[i] = '\0';

    if (i < buffer_pos && buffer[i] == ' ') {
        i++;
        size_t j = 0;
        while (i < buffer_pos && j < BUFFER_SIZE - 1) {
            args[j] = buffer[i];
            i++; j++;
        }
        args[j] = '\0';
    }

    // check exit cmd (gui mode only)
    if (shell_strcmp(cmd, "exit")) {
        if (gui_mode) {
            should_exit = true;
            buffer_pos = 0;
            return;
        } else {
            VGA::println("Exit is only available in GUI terminal mode.");
        }
    } else if (shell_strcmp(cmd, "clear") ) {
        Commands::execute(cmd, args);
    } else {
        Commands::execute(cmd, args);
    }

    buffer_pos = 0;
    print_prompt();
}

void Shell::handle_input(char c) {
    if (c == 0) return;

    if (c == KEY_CODE_PAGE_UP) {
        VGA::scroll_page_up();
        return;
    }
    if (c == KEY_CODE_PAGE_DOWN) {
        VGA::scroll_page_down();
        return;
    }
    if (c == KEY_CODE_UP) {
        if (Keyboard::is_shift_pressed) {
            VGA::scroll_up(); // shift+up keeps the old scrollback behaviour
        } else {
            history_walk++;
            recall_history(history_walk);
        }
        return;
    }
    if (c == KEY_CODE_DOWN) {
        if (Keyboard::is_shift_pressed) {
            VGA::scroll_down();
        } else {
            if (history_walk > 0) history_walk--;
            recall_history(history_walk);
        }
        return;
    }
    if (c == KEY_CODE_CTRL_L) {
        // keep the line the user was typing, just redraw the screen
        char saved[BUFFER_SIZE];
        shell_strcpy(saved, buffer);
        VGA::clear();
        buffer_pos = 0;
        shell_strcpy(buffer, saved);
        while (buffer[buffer_pos]) buffer_pos++;
        print_prompt();
        VGA::print(buffer);
        return;
    }
    if (c == KEY_CODE_CTRL_C) {
        VGA::println("^C");
        buffer_pos = 0;
        history_walk = 0;
        print_prompt();
        return;
    }

    if (c == '\b') {
        if (buffer_pos > 0) {
            buffer_pos--;
            VGA::putchar('\b');
        }
    } else if (c == '\n') {
        VGA::putchar('\n');
        execute_command();
        history_walk = 0;
    } else if (c == KEY_CODE_TAB) {
        // tab: complete a command name when there is exactly one match
        Commands::complete(buffer, &buffer_pos);
    } else {
        if (buffer_pos < BUFFER_SIZE - 1) {
            buffer[buffer_pos++] = c;
            VGA::putchar(c);
        }
    }
}

// run: infinite loop for keyboard input unless we exit idc
void Shell::run() {
    bool marked_ok = false;

    while (!should_exit) {
        // a boot only counts as healthy once the shell has survived a bit;
        // otherwise a panic loop would reset its own counter
        if (!marked_ok && Timer::uptime_seconds() > 15) {
            Boot::mark_ok();
            marked_ok = true;
        }

        char c = Keyboard::get_char();
        if (c != 0) {
            handle_input(c);
        } else {
            // sleep until the next interrupt instead of burning the CPU in a
            // polling loop (that is what made the VM feel unresponsive)
            asm volatile("hlt");
        }
    }
}

// --- history accessors (used by the `history` command) ---------------------

uint32_t Shell::history_entries() {
    return history_count > MAX_HISTORY ? MAX_HISTORY : (uint32_t)history_count;
}

const char* Shell::history_entry(uint32_t i) {
    uint32_t stored = history_entries();
    if (i >= stored) return "";

    // i == 0 is the oldest entry we still have
    size_t first = (history_count > MAX_HISTORY) ? (history_count - MAX_HISTORY) : 0;
    return history[(first + i) % MAX_HISTORY];
}

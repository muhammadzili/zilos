#include "user/cli/shell.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "user/cli/commands.hpp"
#include "utils/version.hpp"
#include "fs/vfs.hpp"
#include "kernel/boot.hpp"
#include "arch/i386/timer.hpp"
#include "drivers/serial/serial.hpp"
#include "drivers/input/mouse.hpp"

char Shell::buffer[BUFFER_SIZE];
size_t Shell::buffer_pos = 0;
const char* Shell::prompt = "zilos> ";
bool Shell::gui_mode = false;
bool Shell::should_exit = false;
char Shell::prompt_buf[64];
size_t Shell::prompt_len = 2;      // "zilos> " until print_prompt runs
size_t Shell::prompt_row = 0;
size_t Shell::rendered_len = 0;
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
    VGA::print(ZILOS_VERSION);
    VGA::println("");
    VGA::set_color(VGA::entry_color(7, 0));

    // /etc/motd is a package-installable file; keep the default short
    VFile* motd = VFS::get_file("/etc/motd");
    if (motd && !motd->is_dir && motd->size > 0) {
        VGA::println(motd->content);
    } else {
        VGA::println("help | pkg update");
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
    size_t len = 0;
    while (prompt[len]) len++;
    prompt_len = len;
    rendered_len = 0;
    prompt_row = VGA::get_row();
}

// put the hardware cursor where the edit position is. the input line can wrap,
// so the row is prompt_row plus however many screen rows the offset spans —
// using VGA::get_row() there is what left the blinking cursor behind on a long
// line (and why it stopped following afterwards).
void Shell::sync_line_cursor() {
    size_t abs = prompt_len + buffer_pos;
    VGA::set_cursor((int)(abs % VGA::VGA_WIDTH),
                    (int)(prompt_row + abs / VGA::VGA_WIDTH));
    VGA::sync_cursor();
}

// rewrite the input line in place: erase what was there, print the buffer,
// then put the cursor at the edit position. wrapped lines are handled by doing
// the math in screen offsets instead of assuming everything fits on one row.
void Shell::redraw_line() {
    size_t len = 0;
    while (buffer[len]) len++;
    if (buffer_pos > len) buffer_pos = len;

    size_t span = len > rendered_len ? len : rendered_len;

    // erase the previous content, keeping an eye on the screen scrolling under
    // us when the line is longer than the row
    VGA::set_cursor((int)prompt_len, (int)prompt_row);
    for (size_t i = 0; i < span; i++) VGA::putchar(' ');

    size_t expected_last = prompt_row + (prompt_len + span) / VGA::VGA_WIDTH;
    size_t actual_last = VGA::get_row();
    if (expected_last > actual_last) {
        size_t scrolled = expected_last - actual_last;
        prompt_row = prompt_row > scrolled ? prompt_row - scrolled : 0;
    }

    // the serial mirror is a stream: reprint the line so a terminal shows the
    // edit instead of a smear (only meaningful when it does not wrap)
    if (Serial::is_ready() && prompt_len + span < VGA::VGA_WIDTH) {
        Serial::print("\r");
        Serial::print(prompt);
        Serial::print(buffer);
        for (size_t i = len; i < rendered_len; i++) Serial::print(" ");
        Serial::print("\r");
        for (size_t i = 0; i < prompt_len + buffer_pos; i++) Serial::print(" ");
    }

    VGA::set_cursor((int)prompt_len, (int)prompt_row);
    for (size_t i = 0; i < len; i++) VGA::putchar(buffer[i]);

    sync_line_cursor();
    rendered_len = len;
}

// --- command history -------------------------------------------------------

void Shell::remember_command() {
    if (buffer[0] == '\0') return;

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
    if (buffer_pos == 0 && rendered_len == 0) {
        buffer[0] = '\0';
        buffer_pos = 0;
        return;
    }
    buffer[0] = '\0';
    buffer_pos = 0;
    redraw_line();
    buffer[0] = '\0';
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
    buffer_pos = 0;
    while (buffer[buffer_pos]) buffer_pos++;
    redraw_line();
}

// --- input handling --------------------------------------------------------

// execute_command: handle parsing and running the user input fr
void Shell::execute_command() {
    // the whole line runs, wherever the edit cursor happened to be (before,
    // buffer_pos was the terminator and enter mid-line truncated the command)
    size_t line_len = 0;
    while (buffer[line_len]) line_len++;
    buffer[line_len] = '\0';
    buffer_pos = line_len;

    if (line_len == 0) {
        buffer[0] = '\0';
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
    while (i < line_len && buffer[i] != ' ') {
        cmd[i] = buffer[i];
        i++;
    }
    cmd[i] = '\0';

    if (i < line_len && buffer[i] == ' ') {
        i++;
        size_t j = 0;
        while (i < line_len && j < BUFFER_SIZE - 1) {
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

    // the line is done: drop it, otherwise the stale tail is still in the
    // buffer and the line editor would reprint/insert into it
    buffer[0] = '\0';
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

    if (c == '\n') {
        VGA::putchar('\n');
        execute_command();
        history_walk = 0;
    } else if (c == KEY_CODE_TAB) {
        // tab: complete a command name when there is exactly one match
        Commands::complete(buffer, &buffer_pos);
    } else if (c == KEY_CODE_LEFT) {
        if (buffer_pos > 0) {
            buffer_pos--;
            sync_line_cursor();
        }
    } else if (c == KEY_CODE_RIGHT) {
        size_t len = 0;
        while (buffer[len]) len++;
        if (buffer_pos < len) {
            buffer_pos++;
            sync_line_cursor();
        }
    } else if (c == KEY_CODE_HOME) {
        buffer_pos = 0;
        sync_line_cursor();
    } else if (c == KEY_CODE_END) {
        buffer_pos = 0;
        while (buffer[buffer_pos]) buffer_pos++;
        sync_line_cursor();
    } else if (c == KEY_CODE_DELETE) {
        size_t len = 0;
        while (buffer[len]) len++;
        if (buffer_pos < len) {
            for (size_t i = buffer_pos; i < len; i++) buffer[i] = buffer[i + 1];
            redraw_line();
        }
    } else if (c == '\b') {
        // delete the character left of the cursor, not just the last one
        size_t len = 0;
        while (buffer[len]) len++;

        if (buffer_pos > 0) {
            if (buffer_pos == len) {
                // plain delete at the end of the line: no redraw needed
                buffer[--len] = '\0';
                buffer_pos--;
                if (rendered_len > 0) rendered_len--;
                VGA::putchar('\b');
                sync_line_cursor();
            } else {
                for (size_t i = buffer_pos - 1; i < len; i++) buffer[i] = buffer[i + 1];
                buffer_pos--;
                redraw_line();
            }
        }
    } else if (c == '\n') {
        VGA::putchar('\n');
        execute_command();
        history_walk = 0;
    } else if (c == KEY_CODE_TAB) {
        // tab: complete a command name when there is exactly one match
        Commands::complete(buffer, &buffer_pos);
        redraw_line();
    } else {
        if (buffer_pos < BUFFER_SIZE - 1) {
            size_t len = 0;
            while (buffer[len]) len++;
            if (buffer_pos == len) {
                // appending: just echo the character (cheap path, keeps the
                // serial mirror readable)
                buffer[len] = c;
                buffer[len + 1] = '\0';
                buffer_pos++;
                rendered_len++;
                VGA::putchar(c);
                sync_line_cursor();
            } else {
                for (size_t i = len + 1; i > buffer_pos; i--) buffer[i] = buffer[i - 1];
                buffer[buffer_pos] = c;
                buffer_pos++;
                redraw_line();
            }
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
            // keep the pointer's saved cell in sync and revive a device that
            // stopped reporting (hypervisors drop it when they take the mouse)
            Mouse::tick();
            if (Mouse::pointer_enabled()) Mouse::poll();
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

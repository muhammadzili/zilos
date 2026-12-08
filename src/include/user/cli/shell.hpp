#pragma once
#include "utils/types.hpp"

class Shell {
public:
    static void init();
    static void init_gui_mode(const char* username);
    static void run();

    /// command history, index 0 = oldest entry still stored
    static uint32_t history_entries();
    static const char* history_entry(uint32_t i);

private:
    static const size_t BUFFER_SIZE = 256;
    static const size_t MAX_HISTORY = 16;

    static char buffer[BUFFER_SIZE];
    static size_t buffer_pos;

    // command history (Up/Down arrows in the shell)
    static char history[MAX_HISTORY][BUFFER_SIZE];
    static size_t history_count;   // total commands ever entered
    static size_t history_walk;    // how many steps back we are

    static void print_prompt();
    static void redraw_line();
    static void handle_input(char c);
    static void execute_command();

    static void remember_command();
    static void recall_history(int steps_back);
    static void clear_line();

    static const char* prompt;
    static bool gui_mode;
    static bool should_exit;
    static char prompt_buf[64];
    static size_t prompt_len;      // visible length of the prompt
    static size_t rendered_len;    // characters of the buffer currently on screen
    static size_t prompt_row;      // screen row the input line starts on
    static void sync_line_cursor();
};
